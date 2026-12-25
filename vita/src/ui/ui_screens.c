/**
 * @file ui_screens.c
 * @brief Screen rendering implementations for VitaRPS5
 *
 * All screen implementations extracted from ui.c (~2000 lines):
 * - Main menu with console cards
 * - Waking/connecting overlay
 * - Reconnecting overlay
 * - Registration dialog (PIN entry)
 *
 * This is Phase 7 of the UI refactoring - the largest extraction.
 */

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <vita2d.h>
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>

#include "context.h"
#include "host.h"
#include "host_feedback.h"
#include "host_input.h"
#include "host_quit.h"
#include "host_route.h"
#include "ui.h"
#include "util.h"
#include "video.h"
#include "ui/ui_screens.h"
#include "ui/ui_internal.h"
#include "ui/ui_components.h"
#include "ui/ui_connecting.h"
#include "ui/ui_reconnecting.h"
#include "ui/ui_input.h"
#include "ui/ui_state.h"
#include "ui/ui_graphics.h"
#include "ui/ui_text.h"
#include "ui/ui_home.h"
#include "ui/ui_passcode.h"
#include "ui/ui_pin.h"
#include "ui/ui_toast.h"

// ============================================================================
// Constants (use definitions from ui_constants.h via ui_internal.h)
// ============================================================================

#define WAKE_ERROR_HINT_DURATION_US (7 * 1000 * 1000ULL)

// Legacy colors not yet in ui_constants.h
#define COLOR_WHITE RGBA8(255, 255, 255, 255)
#define COLOR_GRAY50 RGBA8(129, 129, 129, 255)
#define COLOR_BLACK RGBA8(0, 0, 0, 255)

// ============================================================================
// Forward declarations for helper functions
// ============================================================================

static bool request_host_wakeup_with_feedback(VitaChiakiHost *host, const char *reason,
                                              bool continue_on_failure);
static void show_cooldown_hint(VitaChiakiHost *host);

static bool request_host_wakeup_with_feedback(VitaChiakiHost *host, const char *reason,
                                              bool continue_on_failure) {
  if (!host) {
    LOGE("Wake requested with null host (%s)", reason ? reason : "unknown");
    return false;
  }

  bool discovered = (host->type & DISCOVERED) && host->discovery_state;
  bool at_rest =
      discovered && host->discovery_state_snapshot == CHIAKI_DISCOVERY_HOST_STATE_STANDBY;
  bool registered = (host->type & REGISTERED) != 0;
  bool manual = (host->type & MANUALLY_ADDED) != 0;
  LOGD("Wake request (%s): host=%s flags(reg=%d disc=%d manual=%d rest=%d)",
       reason ? reason : "unknown", host->hostname[0] ? host->hostname : "<null>",
       registered ? 1 : 0, discovered ? 1 : 0, manual ? 1 : 0, at_rest ? 1 : 0);

  if (host_wakeup(host) != 0) {
    if (continue_on_failure) {
      host_set_hint(host, "Wake signal failed; attempting connection anyway.", false,
                    WAKE_ERROR_HINT_DURATION_US);
    } else {
      host_set_hint(host, "Wake signal failed. Check pairing and network.", true,
                    WAKE_ERROR_HINT_DURATION_US);
    }
    LOGE("Wake request failed (%s): host=%s", reason ? reason : "unknown",
         host->hostname[0] ? host->hostname : "<null>");
    return false;
  }

  return true;
}

/**
 * Show the "console releasing session" hint when a connect attempt is
 * blocked by the post-stop/error cooldown gate. Duration is computed from
 * context.stream.next_stream_allowed_us so the hint self-expires exactly
 * when the gate clears.
 */
static void show_cooldown_hint(VitaChiakiHost *host) {
  uint64_t now_us = sceKernelGetProcessTimeWide();
  uint64_t remaining_us = context.stream.next_stream_allowed_us > now_us
                              ? context.stream.next_stream_allowed_us - now_us
                              : 0;
  char hint_msg[64];
  snprintf(hint_msg, sizeof(hint_msg), "Console releasing session... ready in %llus",
           (unsigned long long)((remaining_us + 999999ULL) / 1000000ULL));
  host_set_hint(host, hint_msg, false, remaining_us);
}

// ============================================================================
// Console connect and re-pair (called by the Home screen, ui_home.c)
// ============================================================================

/* The wake-up signal is sent again while a console in rest mode does not come up, and the wait
 * ends: a signal can be lost, and a console can be unplugged. */
#define WAKE_AGAIN_US (8 * 1000 * 1000ULL)
#define WAKE_GIVE_UP_US (75 * 1000 * 1000ULL)
static uint64_t s_wake_start_us = 0;
static uint64_t s_wake_sent_us = 0;

/**
 * ui_screens_connect_host() - Run the Confirm flow for @host: pair, wake or connect.
 *
 * Applies the cooldown gate, resets the RP_IN_USE auto-retry, then routes to the PIN screen
 * (unregistered), the wake flow (in rest mode on this network) or the connection worker, which goes
 * through the plan of host_route.h. @route: the way the player asked for, HOST_ROUTE_AUTO for
 * Connect.
 *
 * @return the screen to show next (MAIN when nothing started)
 */
UIScreenType ui_screens_connect_host(VitaChiakiHost *host, HostRoute route) {
  if (!host)
    return UI_SCREEN_TYPE_MAIN;

  LOGD("ui_screens_connect_host: host_ptr=%p source=%d type=0x%x route=%s", (void *)host,
       host->source, host->type, route_name(route));
  if (ui_state_connection_thread_active()) {
    /* The connection the player just cancelled is still ending. */
    ui_toast_show("One moment: the last try is still closing", UI_TOAST_PLAIN);
    return UI_SCREEN_TYPE_MAIN;
  }
  context.active_host = host;
  if (takion_cooldown_gate_active()) {
    LOGD("Ignoring connect request: network recovery cooldown active");
    show_cooldown_hint(context.active_host);
    return UI_SCREEN_TYPE_MAIN;
  }
  // A manual connect attempt cancels any pending RP_IN_USE auto-retry
  // (Piece C) rather than racing with it, and earns a fresh one-shot
  // auto-retry budget of its own -- each explicit user press is naturally
  // bounded (it requires the user to act), so there's no risk of an
  // unbounded retry loop from resetting this here.
  context.stream.rp_in_use_retry_pending = false;
  context.stream.rp_in_use_retry_used = false;
  context.stream.route_retry_pending = false;
  context.stream.pending_start_cause = HOST_START_CONNECT;

  if (!(host->type & REGISTERED))
    return UI_SCREEN_TYPE_REGISTER_HOST;

  const HostRoute first = host_route_prepare(host, route);
  if (first == HOST_ROUTE_AUTO) {
    host_route_post_failure(host);
    return UI_SCREEN_TYPE_MAIN;
  }
  const bool at_rest = (host->type & DISCOVERED) && host->discovery_state &&
                       host->discovery_state_snapshot == CHIAKI_DISCOVERY_HOST_STATE_STANDBY;
  if (at_rest && first == HOST_ROUTE_LOCAL) {
    LOGD("Waking dormant console...");
    ui_connection_begin(UI_CONNECTION_STAGE_WAKING, first);
    s_wake_start_us = s_wake_sent_us = sceKernelGetProcessTimeWide();
    if (request_host_wakeup_with_feedback(host, "cross-standby", false))
      return UI_SCREEN_TYPE_WAKING;
    ui_connection_cancel();
    return UI_SCREEN_TYPE_MAIN;
  }

  ui_connection_begin(
      first == HOST_ROUTE_DIRECT ? UI_CONNECTION_STAGE_LOOKING : UI_CONNECTION_STAGE_CONNECTING,
      first);
  if (!start_connection_thread(context.active_host)) {
    ui_connection_cancel();
    return UI_SCREEN_TYPE_MAIN;
  }
  ui_state_set_waking_wait_for_stream_us(sceKernelGetProcessTimeWide());
  return UI_SCREEN_TYPE_WAKING;
}

/**
 * ui_screens_pair_host() - Send the user to the PIN screen to pair a discovered console.
 *
 * @return UI_SCREEN_TYPE_REGISTER_HOST, or MAIN when @host is NULL or already paired
 */
UIScreenType ui_screens_pair_host(VitaChiakiHost *host) {
  if (!host || (host->type & REGISTERED))
    return UI_SCREEN_TYPE_MAIN;

  LOGD("Pairing console: %s", host->hostname);
  context.active_host = host;
  return UI_SCREEN_TYPE_REGISTER_HOST;
}

/**
 * ui_screens_pair_probed_host() - Send the user to the PIN screen for a console found by the IP
 * probe. A console that is already paired (the host carries REGISTERED) is a re-pair: the same
 * screen, no confirm popup. The PIN screen takes ownership of @host.
 *
 * @return UI_SCREEN_TYPE_REGISTER_HOST, or MAIN when @host is NULL
 */
UIScreenType ui_screens_pair_probed_host(VitaChiakiHost *host) {
  if (!host)
    return UI_SCREEN_TYPE_MAIN;

  LOGD("Pairing probed console: %s (%s)", host->display_name, host->hostname);
  ui_pin_adopt_probed_host(host);
  context.active_host = host;
  return UI_SCREEN_TYPE_REGISTER_HOST;
}

/**
 * ui_screens_repair_host() - Make @host the active host and send the user to the PIN screen.
 * The old pairing is kept untouched (credentials, REGISTERED flag, registered table, config
 * file) until a new pairing succeeds, so Cancel or a failure leaves the console paired.
 *
 * @return UI_SCREEN_TYPE_REGISTER_HOST, or MAIN when @host is NULL or not paired
 */
UIScreenType ui_screens_repair_host(VitaChiakiHost *host) {
  if (!host || !(host->type & REGISTERED))
    return UI_SCREEN_TYPE_MAIN;

  LOGD("Re-pairing console: %s", host->hostname);
  context.active_host = host;
  return UI_SCREEN_TYPE_REGISTER_HOST;
}

UIScreenType ui_screen_draw_main(void) {
  return ui_home_frame();
}

/// Run the connect for the Connecting / Waking screen and draw it
/// Waits indefinitely for console to wake, then auto-transitions to streaming
/// @return the next screen to show
UIScreenType ui_screen_draw_waking(void) {
  if (!ui_connection_overlay_active()) {
    ui_state_set_waking_wait_for_stream_us(0);
    return UI_SCREEN_TYPE_MAIN;
  }

  // If we're in the wake stage, poll discovery state until the console is ready
  if (ui_connection_stage() == UI_CONNECTION_STAGE_WAKING && context.active_host &&
      !ui_state_connection_thread_active()) {
    bool ready =
        (context.active_host->type & REGISTERED) &&
        !(context.active_host->discovery_state &&
          context.active_host->discovery_state_snapshot == CHIAKI_DISCOVERY_HOST_STATE_STANDBY);

    if (ready && !context.stream.session_init) {
      if (takion_cooldown_gate_active()) {
        LOGD("Deferring stream start — network recovery cooldown active");
        // Per-frame call is safe: host_set_hint() (host_feedback.c) only writes
        // fields and reads a timestamp -- no logging, so it can't spam -- and the
        // duration is recomputed from next_stream_allowed_us every call, so the
        // countdown stays accurate while this per-frame poll keeps re-entering.
        // The screen is still drawn below, so Cancel works during the deferral.
        show_cooldown_hint(context.active_host);
      } else {
        LOGD("Console awake, preparing stream startup");
        ui_connection_set_stage(UI_CONNECTION_STAGE_CONNECTING);
        if (!start_connection_thread(context.active_host)) {
          ui_connection_cancel();
          return UI_SCREEN_TYPE_MAIN;
        }
        ui_state_set_waking_wait_for_stream_us(sceKernelGetProcessTimeWide());
      }
    }
  }

  if (ui_connection_stage() == UI_CONNECTION_STAGE_WAKING && context.active_host &&
      s_wake_start_us != 0 && !ui_state_connection_thread_active()) {
    const uint64_t now = sceKernelGetProcessTimeWide();
    if (now - s_wake_start_us >= WAKE_GIVE_UP_US) {
      LOGD("The console did not wake up; giving up");
      s_wake_start_us = 0;
      host_route_note(HOST_ROUTE_LOCAL, ROUTE_ASLEEP);
      host_route_post_failure(context.active_host);
      ui_connection_cancel();
      return UI_SCREEN_TYPE_MAIN;
    }
    if (now - s_wake_sent_us >= WAKE_AGAIN_US) {
      s_wake_sent_us = now;
      request_host_wakeup_with_feedback(context.active_host, "still-standby", true);
    }
  }

  if (ui_connecting_frame()) {
    LOGD("Connection cancelled by user");
    host_cancel_stream_request();
    ui_connection_cancel();
    return UI_SCREEN_TYPE_MAIN;
  }

  return UI_SCREEN_TYPE_WAKING;  // Continue showing waking screen
}

/// Draw the Reconnecting screen ("Optimizing Stream")
/// Shows during packet loss recovery; it has no input and cannot be cancelled
/// @return the next screen type
UIScreenType ui_screen_draw_reconnecting(void) {
  // Check if we should still be showing this screen
  if (!context.stream.reconnect_overlay_active)
    return UI_SCREEN_TYPE_MAIN;

  ui_reconnecting_frame();
  /* The PS5 can ask for its passcode again; without an answer the session never starts. */
  if (ui_passcode_frame()) {
    LOGD("Reconnection cancelled at the passcode");
    host_cancel_stream_request();
    host_recovery_abort("passcode refused by the player");
    return UI_SCREEN_TYPE_MAIN;
  }
  return UI_SCREEN_TYPE_RECONNECTING;
}
