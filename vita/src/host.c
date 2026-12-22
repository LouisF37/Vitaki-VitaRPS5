#include "context.h"
#include "config.h"
#include "controller.h"
#include "host.h"
#include "host_input.h"
#include "host_feedback.h"
#include "host_metrics.h"
#include "host_lifecycle.h"
#include "host_callbacks.h"
#include "host_quit.h"
#include "host_constants.h"
#include "latency_policy.h"
#include "config_internal.h"
#include "discovery.h"
#include "audio.h"
#include "psn_auth.h"
#include "psn_remote.h"
#include "video.h"
#include "mic.h"
#include "ui.h"
#include "ui/ui_state.h"
#include "string.h"
#include <stdio.h>
#include <psp2/kernel/processmgr.h>
#include <chiaki/base64.h>
#include <chiaki/session.h>
#include <time.h>

/* VitaPlay beta 2: copy the live test switches into the session (docs/design/streaming.md 12).
 * Called after chiaki_session_init() and whenever the stream menu flips one; the core reads them
 * live. Any thread: each is one aligned word. */
void host_apply_live_tests(void) {
  ChiakiSession *session = &context.stream.session;
  session->heartbeat_reply = context.config.heartbeat_reply;
  session->loss_reports = context.config.loss_reports;
  session->feedback_min_ms = context.config.faster_input ? 4u : 0u;
  /* VitaPlay 0.1.28 (docs/design/streaming.md 15, psn.md). */
  session->late_packet_wait = context.config.late_packet_wait;
  session->extend_damage_reports = context.config.extend_damage_reports;
  session->resend_inputs = context.config.resend_inputs;
  session->fast_connect = context.config.fast_connect;
}

static void request_stream_stop(const char *reason);

#define HINT_DURATION_LINK_WAIT_US (3 * 1000 * 1000ULL)
// Credential mismatch requires user action (re-pair), so keep the hint visible
// longer than transient link-wait messages.
#define HINT_DURATION_CREDENTIAL_US (7 * 1000 * 1000ULL)

static bool host_mac_is_zero(const uint8_t mac[6]) {
  if (!mac)
    return true;
  for (int i = 0; i < 6; i++) {
    if (mac[i] != 0)
      return false;
  }
  return true;
}

static bool host_psn_uid_is_zero(const uint8_t uid[32]) {
  if (!uid)
    return true;
  for (int i = 0; i < 32; i++) {
    if (uid[i] != 0)
      return false;
  }
  return true;
}

static bool host_try_hydrate_registered_state_from_config(VitaChiakiHost *host) {
  if (!host)
    return false;
  if (host->registered_state)
    return true;

  VitaChiakiHost *matched = NULL;
  bool host_has_mac = !host_mac_is_zero(host->server_mac);
  for (int i = 0; i < context.config.num_registered_hosts; i++) {
    VitaChiakiHost *candidate = context.config.registered_hosts[i];
    if (!candidate || !candidate->registered_state)
      continue;

    if (host_has_mac && mac_addrs_match(&candidate->server_mac, &host->server_mac)) {
      matched = candidate;
      break;
    }
  }

  if (!matched && host->hostname[0]) {
    for (int i = 0; i < context.config.num_registered_hosts; i++) {
      VitaChiakiHost *candidate = context.config.registered_hosts[i];
      if (!candidate || !candidate->registered_state || !candidate->hostname[0])
        continue;
      if (strcmp(candidate->hostname, host->hostname) == 0) {
        matched = candidate;
        break;
      }
    }
  }

  if (!matched || !matched->registered_state)
    return false;

  host->registered_state = calloc(1, sizeof(ChiakiRegisteredHost));
  if (!host->registered_state) {
    LOGE("Out of memory while hydrating host credentials");
    return false;
  }
  copy_host_registered_state(host->registered_state, matched->registered_state);
  if (host_mac_is_zero(host->server_mac))
    memcpy(host->server_mac, matched->server_mac, sizeof(host->server_mac));

  LOGD("Hydrated missing registered_state for host %s from persisted config",
       host->hostname[0] ? host->hostname : "<null>");
  return true;
}

/* True while a connect/stream is actively using this host's memory (connection worker alive,
 * session initialized, connect overlay up, or hard-fallback recovery in progress). Free-guards
 * must use this, not bare pointer identity against context.active_host: nothing clears
 * context.active_host once a host is selected (see assignments in ui_screens.c/ui_components.c),
 * so identity alone would make a guard permanent -- e.g. a once-selected host would survive every
 * subsequent refresh/dedup pass forever, even long after the connect/stream that justified
 * protecting it has ended.
 *
 * recovery_active closes a real gap that the other predicates miss (GH #272): after a transport
 * death the old session is finalized (session_init false, no overlay, no connection worker) and
 * the fallback connect only starts ~9 s later from the UI thread. Throughout that wait, and the
 * connect itself (including the window before host_stream() sets session_init again), the
 * fallback reads this host, so a UI-thread refresh/dedup pass must not free and memset it.
 * loss_retry_pending is kept as belt and braces for the scheduled step within that window. */
bool host_in_active_use(const VitaChiakiHost *host) {
  return host && host == context.active_host &&
         (ui_state_connection_thread_active() || context.stream.session_init ||
          context.stream.recovery_active || context.stream.loss_retry_pending ||
          ui_connection_overlay_active());
}

/* Frees the heap-owned members of a VitaChiakiHost but deliberately does NOT free the
 * VitaChiakiHost struct itself. Stale VitaChiakiHost* pointers (card->host, context.active_host,
 * config.registered_hosts[]/manual_hosts[] entries a caller hasn't yet nulled out) can outlive
 * this call, and freeing the struct would turn every one of those into a use-after-free. Freeing
 * only the members and clearing the struct keeps such stale pointers readable as an inert, empty
 * host. This is a known leak; proper VitaChiakiHost lifetime/refcounting is tracked as a
 * follow-up. */
void host_free(VitaChiakiHost *host) {
  LOGD("host_free: ptr=%p hostname=%s source=%d type=0x%x", (void *)host,
       (host && host->hostname[0]) ? host->hostname : "<null>", host ? host->source : -1,
       host ? host->type : 0);
  if (!host)
    return;
  if (host->discovery_state) {
    destroy_discovery_host(host->discovery_state);
  }
  if (host->registered_state) {
    free(host->registered_state);
  }
  /* Zero the whole struct (after freeing its only heap-owned members above) so the leaked husk
   * is fully inert: type/source no longer carry DISCOVERED/MANUALLY_ADDED/REGISTERED flags,
   * preventing any lingering pointer from matching a freed host by flag, discovery_state_
   * snapshot resets to CHIAKI_DISCOVERY_HOST_STATE_UNKNOWN (0), status_hint_expire_us/
   * status_hint_is_error can no longer keep a stale hint alive, and server_mac/psn_device_uid
   * are cleared so nothing can match a freed host by identity. Every field is either inline
   * storage or a pointer already freed/nulled above, so a full memset cannot dangle. */
  memset(host, 0, sizeof(*host));
}

static void request_stream_stop(const char *reason) {
  if (!context.stream.session_init)
    return;
  bool user_stop = false;
  if (reason && (strcmp(reason, "user cancel") == 0 || strcmp(reason, "L+R+Start") == 0)) {
    user_stop = true;
  }
  if (!context.stream.stop_requested) {
    LOGD("Stopping stream (%s)", reason ? reason : "user");
    context.stream.stop_requested = true;
    context.stream.stop_requested_by_user = user_stop;
    if (user_stop) {
      context.stream.reset_reconnect_gen = true;
    }
  }
  context.stream.teardown_in_progress = true;
  chiaki_session_stop(&context.stream.session);
}

void host_cancel_stream_request(void) {
  request_stream_stop("user cancel");
}

void host_request_stream_stop_from_input(const char *reason) {
  request_stream_stop(reason);
}

const char *host_start_cause_name(uint8_t cause) {
  switch (cause) {
    case HOST_START_AUTO_RELAUNCH:
      return "auto_relaunch";
    case HOST_START_RELAUNCH_NOW:
      return "relaunch_now";
    case HOST_START_RECONNECT:
      return "reconnect";
    case HOST_START_CONNECT:
    default:
      return "connect";
  }
}

bool host_request_stream_resync_for(uint8_t cause) {
  if (!context.stream.session_init || context.stream.stop_requested)
    return false;
  // Marker first: the quit handler must see it by the time the stop it triggers is handled.
  context.stream.resync_cause = cause;
  context.stream.resync_requested = true;
  request_stream_stop("resync");
  if (!context.stream.stop_requested) {
    context.stream.resync_requested = false;
    return false;
  }
  return true;
}

bool host_request_stream_resync(void) {
  return host_request_stream_resync_for(HOST_START_RECONNECT);
}

bool host_resolution_forces_30fps(ChiakiVideoResolutionPreset resolution) {
  return resolution == CHIAKI_VIDEO_RESOLUTION_PRESET_1080p;
}

uint32_t host_default_video_profile(ChiakiConnectVideoProfile *profile, bool psn_remote) {
  ChiakiVideoResolutionPreset resolution = context.config.resolution;
  ChiakiVideoFPSPreset fps = context.config.fps;
  /* 1080p always asks for 30 fps (#473, hardware finding of #456): the Vita decoder tops out at
   * about 42 fps at 1080p, so a 60 fps request builds an ever-growing backlog. The stored FPS
   * Target setting is not touched; it applies again at the other resolutions. */
  if (host_resolution_forces_30fps(resolution))
    fps = CHIAKI_VIDEO_FPS_PRESET_30;
  chiaki_connect_video_profile_preset(profile, resolution, fps);
  /* The start bitrate is the user's Latency Mode (GH #420), not the preset's. On the PSN/internet
   * path it is the Away Bitrate (VitaPlay): Auto is three quarters of the Latency Mode bitrate, as
   * in VitaMoon, or the step the user chose. It replaced Mauricio's fixed 3.5 Mbps cap. PS5 does
   * not support mid-session bitrate renegotiation, so the start value is final. */
  uint32_t home = 0;
  profile->bitrate = latency_policy_start_kbps(context.config.latency_mode, psn_remote,
                                               context.config.away_bitrate, &home);
  return home;
}

int host_stream(VitaChiakiHost *host) {
  LOGD("Preparing to start host_stream");
  /* Check both the host's own source field and the one-shot flag set by the UI
   * when the user explicitly chose "Internet" in the connect popup.  The flag
   * is cleared immediately so it cannot bleed into a subsequent call. */
  bool psn_remote =
      (host && host->source == VITA_HOST_SOURCE_PSN_REMOTE) || context.stream.force_psn_holepunch;
  // Durable copy for a later RP_IN_USE auto-retry (host_quit.c) to snapshot from --
  // force_psn_holepunch itself is cleared on the very next line, so by the time
  // host_quit.c runs after this attempt's quit event, only this copy still reflects
  // whether the user's most recent connect choice targeted PSN/Internet.
  context.stream.last_connect_used_psn_holepunch = psn_remote;
  context.stream.force_psn_holepunch = false;
  /* VitaPlay beta 3: why this stream starts, for the session log and the Sessions page. The next
   * one is a plain Connect unless the quit handler schedules a relaunch or a reconnect. */
  context.stream.stream_start_cause = context.stream.pending_start_cause;
  context.stream.pending_start_cause = HOST_START_CONNECT;
  context.stream.psn_selected_addr[0] = '\0';
  LOGD("host_stream target: host_ptr=%p source=%d type=0x%x hostname=%s psn_remote=%d uid_zero=%d",
       (void *)host, host ? host->source : -1, host ? host->type : 0,
       (host && host->hostname[0]) ? host->hostname : "<null>", psn_remote,
       (host && psn_remote) ? host_psn_uid_is_zero(host->psn_device_uid) : 0);
  if (!host || (!psn_remote && !host->hostname[0])) {
    return 1;
  }
  if (!host_try_hydrate_registered_state_from_config(host)) {
    LOGE("Missing credentials for host %s; cannot start stream",
         host->hostname[0] ? host->hostname : "<null>");
    host_set_hint(host, "Missing console credentials. Re-pair may be required.", true,
                  HINT_DURATION_CREDENTIAL_US);
    return 1;
  }
  if (!host->registered_state) {
    LOGE("host_stream: registered_state unexpectedly NULL after successful hydrate for host %s",
         host->hostname[0] ? host->hostname : "<null>");
    host_set_hint(host, "Missing console credentials. Re-pair may be required.", true,
                  HINT_DURATION_CREDENTIAL_US);
    return 1;
  }
  /* Local copies of the registration credentials: host->registered_state is discovery/PSN-
   * refresh owned and can be freed and replaced (host_free(), copy_host()) by other code
   * while this function is blocked in the PSN auth/holepunch path below, which can run for
   * a while. Snapshotting here -- right after the hydrate that guarantees the pointer is
   * valid -- keeps the memcpys near the end of this function safe. Same pattern as the
   * existing connect_addr local below. */
  char registered_rp_regist_key[CHIAKI_SESSION_AUTH_SIZE];
  uint8_t registered_rp_key[0x10];
  memcpy(registered_rp_regist_key, host->registered_state->rp_regist_key,
         sizeof(registered_rp_regist_key));
  memcpy(registered_rp_key, host->registered_state->rp_key, sizeof(registered_rp_key));
  // Drain any pending deferred finalization before starting a new session.
  // Without this, a rapid reconnect could overwrite the session struct while
  // the old session thread is still running (race between event_cb clearing
  // session_init and the UI thread running host_finalize_deferred_session).
  if (context.stream.session_finalize_pending) {
    LOGD("Deferred finalization pending; draining before new session");
    host_finalize_deferred_session();
    LOGD("Deferred finalization drain completed");
  }
  if (context.stream.session_init) {
    LOGD("Stream already initialized; ignoring duplicate start request");
    return 1;
  }
  bool discovery_was_running = context.discovery_enabled;
  context.discovery_resume_after_stream = false;
  host_set_hint(host, NULL, false, 0);

  int result = 1;
  bool resume_inputs = context.stream.inputs_resume_pending;
  // GH #272: a hard-fallback connect. Cancelling it clears recovery_active (see below).
  bool recovery_connect = context.stream.recovery_active;
  // GH #474: snapshot the microphone setting; a recovery reconnect keeps the player's mute.
  vitamic_on_stream_start(recovery_connect);
  context.stream.stop_requested = false;
  context.stream.stop_requested_by_user = false;
#if VITARPS5_DEBUG_TOOLS
  context.stream.resync_requested = false;
#endif
  context.stream.teardown_in_progress = false;
  context.stream.inputs_ready = false;
  context.stream.is_streaming = false;
  context.stream.media_initialized = false;

  uint64_t now_us = sceKernelGetProcessTimeWide();
  if (context.stream.retry_holdoff_active && now_us >= context.stream.retry_holdoff_until_us) {
    LOGD("Retry holdoff expired (duration=%u ms)", context.stream.retry_holdoff_ms);
    context.stream.retry_holdoff_active = false;
    context.stream.retry_holdoff_ms = 0;
    context.stream.retry_holdoff_until_us = 0;
  }
  if (context.stream.next_stream_allowed_us && now_us < context.stream.next_stream_allowed_us) {
    uint64_t remaining_ms = (context.stream.next_stream_allowed_us - now_us + 999) / 1000;
    if (context.stream.retry_holdoff_active && now_us < context.stream.retry_holdoff_until_us) {
      uint64_t holdoff_remaining_ms = (context.stream.retry_holdoff_until_us - now_us + 999) / 1000;
      LOGD("Stream start blocked by adaptive holdoff for %llu ms (total cooldown %llu ms)",
           holdoff_remaining_ms, remaining_ms);
    } else {
      LOGD("Stream start blocked for %llu ms to let console recover", remaining_ms);
    }
    goto cleanup;
  }

  ChiakiConnectVideoProfile profile = {};
  uint32_t home_kbps = host_default_video_profile(&profile, psn_remote);
  LOGD("Bitrate policy: latency_mode=%s (%u kbps @ %ux%u)",
       serialize_latency_mode(context.config.latency_mode), home_kbps ? home_kbps : profile.bitrate,
       profile.width, profile.height);
  if (context.config.resolution == CHIAKI_VIDEO_RESOLUTION_PRESET_1080p)
    LOGD("1080p fps override: resolution=1080p fps_setting=%u requested_fps=%u",
         (unsigned)context.config.fps, profile.max_fps);
  if (home_kbps)
    LOGD("PSN path: away_bitrate=%s, %u kbps (home %u kbps)",
         serialize_away_bitrate(context.config.away_bitrate), profile.bitrate, home_kbps);
  if (context.stream.recovery_active) {
    LOGD("Recovery reconnect attempt %u/%u (cause: %s): latency-mode bitrate, no recovery override",
         context.stream.loss_retry_attempts, LOSS_RETRY_MAX_ATTEMPTS,
         context.stream.recovery_cause ? context.stream.recovery_cause : "unknown");
  }
#if CHIAKI_CAN_USE_HOLEPUNCH
  ChiakiHolepunchSession holepunch_session = NULL;
#endif
  if (psn_remote) {
    ui_connection_set_stage(UI_CONNECTION_STAGE_PSN_AUTH);
    if (!psn_auth_enabled()) {
      LOGE("PSN internet remote play is disabled in settings");
      host_set_hint(host, "Enable PSN internet mode in settings.", true,
                    HINT_DURATION_CREDENTIAL_US);
      goto cleanup;
    }
    if (!psn_auth_has_tokens()) {
      LOGE("Missing PSN OAuth tokens for internet remote play");
      host_set_hint(host, "PSN login required for internet remote play.", true,
                    HINT_DURATION_CREDENTIAL_US);
      goto cleanup;
    }
    uint64_t now_unix = (uint64_t)time(NULL);
    if (!psn_auth_token_is_valid(now_unix) && !psn_auth_refresh_token_if_needed(now_unix, false)) {
      LOGE("PSN OAuth token expired and refresh failed for internet remote play");
      host_set_hint(host, "PSN session expired. Re-authenticate in Profile.", true,
                    HINT_DURATION_CREDENTIAL_US);
      goto cleanup;
    }
    ui_connection_set_stage(UI_CONNECTION_STAGE_PSN_CREATE_SESSION);
#if CHIAKI_CAN_USE_HOLEPUNCH
    if (psn_remote_prepare_connect_host(host, &holepunch_session) != 0) {
      host_set_hint(host, psn_remote_last_error(), true, HINT_DURATION_CREDENTIAL_US);
      goto cleanup;
    }
#else
    host_set_hint(host, "PSN internet remote play stack is unavailable in this build.", true,
                  HINT_DURATION_CREDENTIAL_US);
    goto cleanup;
#endif
    ui_connection_set_stage(UI_CONNECTION_STAGE_PSN_PUNCH_CTRL);
  } else {
    ui_connection_set_stage(UI_CONNECTION_STAGE_CONNECTING);
  }

  /* Local copy of the connect address: host->hostname is a snapshot the discovery thread may
   * snprintf-overwrite in place at any time, and chiaki_connect_info.host must stay stable
   * for chiaki_session_init()'s synchronous getaddrinfo() call below (it copies the address
   * into its own session-owned buffer before returning, so connect_addr only needs to survive
   * that one call -- this local's scope covers it). */
  char connect_addr[VITA_HOST_HOSTNAME_LEN];
#if CHIAKI_CAN_USE_HOLEPUNCH
  snprintf(connect_addr, sizeof(connect_addr), "%s",
           (psn_remote && context.stream.psn_selected_addr[0]) ? context.stream.psn_selected_addr
                                                               : host->hostname);
#else
  snprintf(connect_addr, sizeof(connect_addr), "%s", host->hostname);
#endif
  ChiakiConnectInfo chiaki_connect_info = {};
  chiaki_connect_info.host = connect_addr;
  if (!chiaki_connect_info.host[0]) {
    LOGE("host_stream: resolved host address is empty (psn_remote=%d)", psn_remote);
    host_set_hint(host, "Could not determine host address.", true, HINT_DURATION_CREDENTIAL_US);
#if CHIAKI_CAN_USE_HOLEPUNCH
    if (holepunch_session)
      chiaki_holepunch_session_fini(holepunch_session);
#endif
    goto cleanup;
  }
  chiaki_connect_info.video_profile = profile;
  chiaki_connect_info.video_profile_auto_downgrade = true;
  chiaki_connect_info.send_actual_start_bitrate = context.config.send_actual_start_bitrate;
  chiaki_connect_info.submit_on_missing_ref = context.config.submit_on_missing_ref;
  chiaki_connect_info.ps5 = chiaki_target_is_ps5(host->target);
#if CHIAKI_CAN_USE_HOLEPUNCH
  if (psn_remote) {
    const char *account_id_b64 = config_psn_account_id_in_use(&context.config, NULL);
    if (!account_id_b64 || !account_id_b64[0]) {
      LOGE("Missing PSN account id for internet remote play");
      if (holepunch_session)
        chiaki_holepunch_session_fini(holepunch_session);
      goto cleanup;
    }

    size_t account_id_size = CHIAKI_PSN_ACCOUNT_ID_SIZE;
    ChiakiErrorCode decode_err =
        chiaki_base64_decode(account_id_b64, strlen(account_id_b64),
                             chiaki_connect_info.psn_account_id, &account_id_size);
    if (decode_err != CHIAKI_ERR_SUCCESS || account_id_size != CHIAKI_PSN_ACCOUNT_ID_SIZE) {
      LOGE("Failed to decode PSN account id for internet remote play: %s",
           chiaki_error_string(decode_err));
      if (holepunch_session)
        chiaki_holepunch_session_fini(holepunch_session);
      goto cleanup;
    }

    chiaki_connect_info.holepunch_session = holepunch_session;
  }
#endif
  memcpy(chiaki_connect_info.regist_key, registered_rp_regist_key,
         sizeof(chiaki_connect_info.regist_key));
  memcpy(chiaki_connect_info.morning, registered_rp_key, sizeof(chiaki_connect_info.morning));
  if (context.stream.cached_controller_valid) {
    chiaki_connect_info.cached_controller_state = context.stream.cached_controller_state;
    chiaki_connect_info.cached_controller_state_valid = true;
  } else {
    chiaki_controller_state_set_idle(&chiaki_connect_info.cached_controller_state);
    chiaki_connect_info.cached_controller_state_valid = false;
  }

  LOGD("Initializing Chiaki session (host=%s, bitrate=%u kbps, fps=%u)",
       host->hostname[0] ? host->hostname : "<null>", profile.bitrate, profile.max_fps);
  LOGD("Recovery profile: stable_default");

  ChiakiErrorCode err =
      chiaki_session_init(&context.stream.session, &chiaki_connect_info, &context.log);
  if (err != CHIAKI_ERR_SUCCESS) {
    if (err == CHIAKI_ERR_PARSE_ADDR) {
      LOGE("Error during stream setup: console address unresolved; keeping discovery active");
      host_set_hint(host, "Waiting for console network link...", false, HINT_DURATION_LINK_WAIT_US);
    } else {
      LOGE("Error during stream setup: %s", chiaki_error_string(err));
    }
    goto cleanup;
  }
  host_apply_live_tests();
  if (resume_inputs && err == CHIAKI_ERR_SUCCESS) {
    context.stream.inputs_ready = true;
    context.stream.inputs_resume_pending = false;
  }

  uint32_t new_generation = context.stream.session_generation + 1;
  if (context.stream.reset_reconnect_gen) {
    context.stream.reconnect_generation = 0;
    // Don't clear flag here — clear it when streaming actually starts.
    // This ensures the flag survives RP_IN_USE retry cycles so all
    // subsequent auto-retries also get reconnect_gen=0.
  } else {
    context.stream.reconnect_generation =
        context.stream.session_generation > 0 ? context.stream.session_generation : 0;
  }
  context.stream.session_generation = new_generation;
  LOGD("PIPE/SESSION start gen=%u reconnect_gen=%u host=%s", context.stream.session_generation,
       context.stream.reconnect_generation, host->hostname[0] ? host->hostname : "<null>");

  if (discovery_was_running) {
    LOGD("Suspending discovery during stream");
    stop_discovery();
    context.discovery_resume_after_stream = true;
  }
  init_controller_map(&(context.stream.vcmi), context.config.controller_map_id);
  // Mark session as initialized - MUST use mutex
  chiaki_mutex_lock(&context.stream.finalization_mutex);
  context.stream.session_init = true;
  chiaki_mutex_unlock(&context.stream.finalization_mutex);
  host_metrics_reset_stream(false);
  uint32_t negotiated = profile.max_fps;
  if (negotiated == 0)
    negotiated = 60;
  context.stream.negotiated_fps = negotiated;
  context.stream.target_fps = negotiated;
  context.stream.measured_incoming_fps = 0;
  context.stream.fps_window_start_us = 0;
  context.stream.fps_window_frame_count = 0;
  LOGD("Chiaki session initialized successfully, starting media pipeline");
  ChiakiAudioSink audio_sink;
  chiaki_opus_decoder_init(&context.stream.opus_decoder, &context.log);
  chiaki_opus_decoder_set_cb(&context.stream.opus_decoder, vita_audio_init, vita_audio_cb, NULL);
  chiaki_opus_decoder_get_sink(&context.stream.opus_decoder, &audio_sink);
  chiaki_session_set_audio_sink(&context.stream.session, &audio_sink);
  context.stream.media_initialized = true;
  chiaki_session_set_video_sample_cb(&context.stream.session, host_video_cb, NULL);
  chiaki_session_set_event_cb(&context.stream.session, host_event_cb, NULL);
  chiaki_controller_state_set_idle(&context.stream.controller_state);

  err = vita_h264_setup(profile.width, profile.height);
  if (err != 0) {
    LOGE("Error during video start: %d (0x%08x), profile=%ux%u@%u", err, (unsigned int)err,
         profile.width, profile.height, profile.max_fps);
    goto cleanup;
  }
  vita_h264_start();

  context.stream.session_start_us = sceKernelGetProcessTimeWide();
  context.stream.first_decode_frame_count = 0;
  context.stream.video_first_frame_logged = false;
  LOGD("PIPE/STREAM_START path=%s bitrate_kbps=%u res=%ux%u fps=%u", psn_remote ? "psn" : "lan",
       profile.bitrate, profile.width, profile.height, profile.max_fps);
  {
    /* VitaPlay H record: the facts of this stream, for the session log. */
    char rec[768];
    int n = sceClibSnprintf(
        rec, sizeof(rec),
        "H|%ju|kind=stream_start|gen=%u|path=%s|console=%s|res=%ux%u|fps=%u|bitrate_kbps=%u|"
        "latency_mode=%s|away_bitrate=%s|send_actual_start_bitrate=%d|submit_on_missing_ref=%d|"
        "show_latency=%d|stats_light=%d|ui_msaa=%d|"
        "long_queue=%d|spaced_calls=%d|display_mode=%d|two_step=%d|auto_relaunch=%d|"
        "frame_records=%d|clamp_soft_restart=%d|heartbeat_reply=%d|"
        "smooth_catchup=%d|faster_input=%d|loss_reports=%d|relaunch_pct=%d|start_cause=%s|"
        "late_wait=%d|extend_reports=%d|late_draw=%d|decoder_catchup=%d|fast_connect=%d|"
        "resend_inputs=%d\n",
        (uintmax_t)context.stream.session_start_us, context.stream.session_generation,
        psn_remote ? "psn" : "lan", chiaki_connect_info.ps5 ? "ps5" : "ps4", profile.width,
        profile.height, profile.max_fps, profile.bitrate,
        serialize_latency_mode(context.config.latency_mode),
        serialize_away_bitrate(context.config.away_bitrate),
        context.config.send_actual_start_bitrate ? 1 : 0,
        context.config.submit_on_missing_ref ? 1 : 0, context.config.show_latency ? 1 : 0,
        context.config.stats_light ? 1 : 0, context.ui_msaa ? 1 : 0,
        context.config.long_decode_queue ? 1 : 0, context.config.spaced_decoder_calls ? 1 : 0,
        context.config.display_mode, context.config.two_step_decoder ? 1 : 0,
        context.config.auto_relaunch ? 1 : 0, context.config.frame_records ? 1 : 0,
        context.config.clamp_soft_restart_bitrate ? 1 : 0, context.config.heartbeat_reply ? 1 : 0,
        context.config.smooth_catchup ? 1 : 0, context.config.faster_input ? 1 : 0,
        context.config.loss_reports, context.config.auto_relaunch_pct,
        host_start_cause_name(context.stream.stream_start_cause),
        context.config.late_packet_wait ? 1 : 0, context.config.extend_damage_reports ? 1 : 0,
        context.config.smooth_late_draw ? 1 : 0, context.config.decoder_catchup ? 1 : 0,
        context.config.fast_connect ? 1 : 0, context.config.resend_inputs ? 1 : 0);
    if (n > 0)
      vita_log_record(rec, (size_t)n < sizeof(rec) ? (size_t)n : sizeof(rec) - 1);
  }
  // Mirror the lib/-owned thread priority constants for this one log line: lib/
  // must not be included by vita/-app code (see the layering comment on
  // FEEDBACK_SENDER_INPUT_LATENCY_SAMPLE_CAP in lib/include/chiaki/feedbacksender.h),
  // so these two values are hand-kept in sync with TAKION_RECV_THREAD_PRIORITY
  // (lib/src/takion.c) and FEEDBACK_SENDER_THREAD_PRIORITY (lib/src/feedbacksender.c,
  // now 65 -- see that file's rationale comment for why it's deliberately NOT
  // tied with decode/audio/recv's 64).
#define HOST_LOG_TAKION_RECV_THREAD_PRIORITY 64
#define HOST_LOG_FEEDBACK_SENDER_THREAD_PRIORITY 65
  LOGD("PIPE/PRIORITY decode=%d audio=%d recv=%d feedback=%d input=%d", VITA_DECODE_THREAD_PRIORITY,
       VITA_AUDIO_THREAD_PRIORITY, HOST_LOG_TAKION_RECV_THREAD_PRIORITY,
       HOST_LOG_FEEDBACK_SENDER_THREAD_PRIORITY, VITA_INPUT_THREAD_PRIORITY);

  // GH #272: Circle during a fallback connect cannot stop it through the session until
  // session_init is set (request_stream_stop() ignores it, and this function reset
  // stop_requested above), so the cancel is seen here instead. Each side writes then reads
  // (cancel: clear recovery_active, then read session_init; here: set session_init, then read
  // recovery_active) with a full barrier between, so at least one of them sees the other.
  __sync_synchronize();
  if (recovery_connect && !context.stream.recovery_active) {
    LOGD("Fallback connect cancelled by user before session start");
    goto cleanup;
  }

  err = chiaki_session_start(&context.stream.session);
  if (err != CHIAKI_ERR_SUCCESS) {
    LOGE("Error during stream start: %s", chiaki_error_string(err));
    goto cleanup;
  }

  context.stream.input_thread_should_exit = false;
  err = chiaki_thread_create(&context.stream.input_thread, host_input_thread_func, &context.stream);
  if (err != CHIAKI_ERR_SUCCESS) {
    LOGE("Failed to create input thread");
  }

  result = 0;

cleanup:
  if (result != 0) {
    if (context.stream.recovery_active)
      host_recovery_abort("fallback connect failed to start");
    context.stream.inputs_resume_pending = false;
    host_shutdown_media_pipeline();
    // Finalize if session was partially initialized
    if (context.stream.session_init) {
      host_finalize_session_resources();
    }
    // No else needed - flag is already false or will be cleared by finalize
    context.stream.fast_restart_active = false;
    context.stream.reconnect_overlay_active = false;
    context.stream.loss_retry_pending = false;
    context.stream.is_streaming = false;
    context.stream.inputs_ready = false;
    context.stream.teardown_in_progress = false;
    context.stream.session_finalize_pending = false;
    host_resume_discovery_if_needed();
    ui_connection_cancel();
  } else if (resume_inputs) {
    context.stream.inputs_ready = true;
    context.stream.inputs_resume_pending = false;
  }
  return result;
}
