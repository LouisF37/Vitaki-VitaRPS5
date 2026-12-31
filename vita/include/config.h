#pragma once
#include <chiaki/common.h>
#include <chiaki/session.h>
#include <stdint.h>

#include "app_paths.h"
#include "console_book.h"
#include "display_mode.h"
#include "host.h"
#include "legacy_import.h"
#include "logging.h"
#include "controller.h"
#include "latency_mode.h"
#include "psn_account_id.h"
#include "room_icons.h"
#include "stream_profile.h"
#include "wifi_bitrate.h"

#ifndef CFG_VERSION
#define CFG_VERSION 1
#endif

#ifndef CFG_FILENAME
#define CFG_FILENAME VITAPLAY_DATA_DIR "/chiaki.toml"
#endif
/* VitaPlay 0.1.31: ends the name of the copy of a settings file that could not be read. */
#define CFG_UNREADABLE_SUFFIX ".unreadable"

/* 1 = tokens minted with 48-char upstream duid in authorize URL (GH #204).
 * Configs at a lower provenance value predate the duid fix and have their
 * PSN OAuth tokens invalidated by migrate_auth_provenance() in config.c. */
#define PSN_AUTH_PROVENANCE_CURRENT 1
/* VitaPlay beta 3: raise it to move existing configs to new defaults once (config.c). */
#define VITAPLAY_DEFAULTS_REV_CURRENT 1

/* VitaPlay 0.1.35: the longest name of a game in the session log, with its final zero. */
#define LOG_GAME_LEN 40
/** VitaPlay 0.1.37: the dead zone of the sticks, percent of their travel. */
#define STICK_DEAD_ZONE_MAX 15
#define STICK_DEAD_ZONE_STEP 5

/// Colour theme of the XMB UI (issue #348). The integer is what is saved under settings.theme, so
/// presets may only be appended before THEME_COUNT; reordering or inserting would recolour every
/// existing user's saved choice.
typedef enum vita_chiaki_theme_t {
  VITA_THEME_OCEAN = 0,
  VITA_THEME_EMBER,
  VITA_THEME_ORCHID,
  VITA_THEME_MOSS,
  VITA_THEME_GRAPHITE,
  VITA_THEME_COUNT
} VitaChiakiTheme;

/// Which picture is drawn behind menus (VitaPlay, SPEC C27). Saved as text under
/// settings.background_scene (config_values.c), so the order here is free. The old integer key
/// `background` (Waves or Glyphs) is never read and the next save drops it: everyone starts on
/// Light, the new default; Legacy VitaRPS5 is Mauricio's Waves. Beta 3 removed Halo, Swell and
/// Crest: their saved names are unknown now, so they load as Light.
typedef enum vita_chiaki_background_t {
  VITA_BACKGROUND_LUMIERE = 0, /* "Light" */
  VITA_BACKGROUND_LEGACY,
  VITA_BACKGROUND_COUNT
} VitaChiakiBackground;

/// Settings for the app
typedef struct vita_chiaki_config_t {
  int cfg_version;
  // We use a global PSN Account ID so users only have to enter it once
  char *psn_account_id;
  // ID the user typed in (base64), or NULL. Never written by the registry refresh (#201).
  char *psn_account_id_manual;
  // Which of the two IDs pairing and internet connect use.
  PsnAccountIdSource psn_account_id_source;
  // PSN OAuth tokens used for internet remote play.
  char *psn_oauth_access_token;
  char *psn_oauth_refresh_token;
  uint64_t psn_oauth_expires_at_unix;
  char *psn_oauth_device_code_url;
  char *psn_oauth_authorize_url;
  char *psn_oauth_token_url;
  char *psn_oauth_client_id;
  char *psn_oauth_client_secret;
  char *psn_oauth_scope;
  char *psn_oauth_redirect_uri;
  char *psn_client_duid;
  int psn_auth_provenance;
  /// Marker of the one-time latency_mode -> Max migration (GH #420), see latency_policy.h
  int latency_mode_migration;
  bool psn_remoteplay_enabled;
  /// Whether discovery is enabled by default
  bool auto_discovery;
  ChiakiVideoResolutionPreset resolution;
  ChiakiVideoFPSPreset fps;
  size_t num_manual_hosts;
  VitaChiakiHost *manual_hosts[MAX_MANUAL_HOSTS];
  size_t num_registered_hosts;
  VitaChiakiHost *registered_hosts[MAX_REGISTERED_HOSTS];
  // TODO: Logfile path
  // TODO: Loglevel
  // controller map id - corresponds to custom slot index (0, 1, or 2)
  int controller_map_id;
  ControllerMapStorage custom_maps[3];  // 3 independent custom mapping slots
  bool custom_maps_valid[3];            // Validity flags for each custom slot
  bool circle_btn_confirm;
  bool microphone;  // Send the Vita microphone to the console, read when a stream starts (off by
                    // default, #474)
  bool show_mic_button;  // Draw the small mute button on the stream; the corner icon shows when
                         // off. Kept while microphone is off, ignored then (on by default, #474)
  bool motion_deadband;  // Vita motion sensor ignores small movements (off by default, #455)
  bool show_latency;     // Display live latency/FPS metrics in Profile + stream HUD
  /* VitaPlay 0.1.27: with show_latency on, the light stats panel (pictures shown, the delay on the
   * Vita and the bitrate) instead of the full one. Statistics: Off, Light or Full. */
  bool stats_light;
  bool show_network_indicator;  // Display "Network unstable" overlay in stream HUD
  bool show_stream_exit_hint;   // Display stream exit shortcut hint in stream HUD
  bool stretch_video;
  bool send_actual_start_bitrate;   // Guard for RP-StartBitrate payload
  bool clamp_soft_restart_bitrate;  // Keep soft restart bitrate <= ~1.5 Mbps
  bool submit_on_missing_ref;       // GH #251 A/B: feed missing-ref P-frames to the decoder (drift)
                                    // instead of freezing for the IDR
  /* VitaPlay beta 1 (docs/design/streaming.md, section 11). Every one is a toggle in Settings
   * and the A-B-A tests choose their defaults. */
  bool long_decode_queue;     // about 1 s of frames may wait for the decoder (on by default)
  bool spaced_decoder_calls;  // T9: 10 ms between decoder feeds unless 3 frames wait (on)
  int display_mode;           // VitaDisplayMode, read live by the UI thread (Current by default)
  bool two_step_decoder;      // T12: internal two-step decoder at 540p and 720p, falls back (off)
  bool auto_relaunch;         // patch 17: restart when the console's bitrate collapses (off)
  bool frame_records;         // R, D and V records in the session log (on)
  /* VitaPlay beta 2 tests (docs/design/streaming.md, section 12), in Settings > Advanced; they
   * apply live. Beta 3 (section 14) turned the first three on by default and replaced Fast key
   * frame and Report zero loss with Loss reports. */
  bool heartbeat_reply;  // answer each console heartbeat at once (12.1), on
  bool smooth_catchup;   // Smooth drops the oldest picture of a lasting backlog (12.3), on
  bool faster_input;     // 4 ms floor between two input packets instead of 8 (12.4), on
  int loss_reports;      // ChiakiLossReports: All (default), Sustained only, None (14.1)
  /* VitaPlay 0.1.28 (docs/design/streaming.md 15, psn.md), Settings > Advanced, all off until
   * the A-B-A tests. */
  bool late_packet_wait;       // 15.1: up to 16 ms for an incomplete picture's late packets
  bool extend_damage_reports;  // 15.3: repeat the damage report as it grows (Motion During Loss)
  bool smooth_late_draw;       // 15.4: Smooth claims each picture just before its vblank
  bool decoder_catchup;        // 15.5: the two-step decoder catches up when one picture behind
  bool fast_connect;           // psn.md: Faster Internet Connect
  bool resend_inputs;          // 15.8: resend presses and releases, numbered
  /* VitaPlay 0.1.30 (docs/design/streaming.md 16). */
  bool skip_repeats;      // 16.2: Smooth does not queue a picture identical to the one before (off)
  bool console_keyboard;  // the Vita's keyboard opens when the PS5 waits for text (off)
  /* VitaPlay 0.1.31 (streaming.md 17). */
  bool plain_picture;  // 17.1: the stream is drawn without the menus' smoothing (off)
  int speed;           // 17.2: VitaSpeed, processor and graphics chip (full)
  int auto_test;       // 17.3: AutoTestOption to test at the next stream (none)
  /* VitaPlay 0.1.32 (streaming.md 18), all off until the A-B-A tests. */
  bool light_receive;      // 18.1: less work on the receive thread, from the next stream
  bool fast_display;       // 18.2: decode without the display's lock, buttons sent at once
  bool short_draw_margin;  // 18.3: Smooth late draw keeps 5 ms before the vblank, not 7
  /* VitaPlay 0.1.33 (streaming.md 19), all off until the A-B-A tests. */
  bool auto_draw_margin;     // 19.1: the draw margin follows the time a drawing takes
  bool direct_display;       // 19.2: with Smooth late draw, no drawing: the decoder's own picture
  bool picture_thread;       // 19.3: a thread of its own waits for the decoder's pictures
  bool low_delay_decoder;    // 19.4: the decoder's low delay mode, from the next stream
  bool exact_loss_count;     // 19.5: late packets are not lost, repair packets are packets
  bool quiet_heartbeat;      // 19.6: with a PS5, answer its heartbeats and send none
  bool patient_key_request;  // 19.7: 1.3 s, not 1, before a full picture is asked for again
  bool early_damage_report;  // 19.8: Extend damage reports after 0.2 s instead of 0.5
  bool damage_report_only;   // 19.9: report the damage, do not ask for a full picture
  bool fast_message_resend;  // 19.10: each lost message on its own timer, repeats confirmed
  /* VitaPlay 0.1.35 (streaming.md 20), all off until the A-B-A tests. */
  bool late_guard;     // 20.1: reconnect at a lower bitrate when the picture is a second late
  bool keep_pieces;    // 20.2: decode the parts of a damaged picture that arrived
  bool sound_reserve;  // 20.3: VitaMoon's sound output, a reserve that follows the network
  bool known_network;  // 20.4: no network test for a console and a route already measured
  bool bitrate_25;     // 20.5: 25 Mbit/s is offered with the other bitrates
  /* VitaPlay 0.1.37 (streaming.md 22), all off until the A-B-A tests. */
  bool light_wait;        // 22.1: one wait for the network kept open, from the next stream
  bool foretold_decode;   // 22.2: the decoder is asked when its picture can be there
  bool paced_input;       // 22.3: the buttons are read when the system has read them
  int console_trial;      // 22.4: ChiakiConsoleTrial, what is asked of the PS5 (none)
  bool split_picture;     // 22.5: a minute of pictures given to the decoder in two parts
  bool light_statistics;  // 22.6: the copy engine puts the panels on the pictures of Direct
  bool picture_watch;     // 22.7: reconnect when no picture has come for some seconds
  bool wifi_bitrates;     // 22.8: the bitrates are kept for each Wi-Fi
  WifiBitrates wifi_bitrate_table;
  int stick_dead_zone;          // percent of a stick's travel, 0 (default), 5, 10 or 15
  int sound_volume;             // percent, 100 (default), 125 or 150
  char log_game[LOG_GAME_LEN];  // 20.6: the game played, written in the session log ("" for none)
  bool connect_at_launch;       // go straight to the console played last when VitaPlay opens (off)
  uint8_t last_console_mac[6];  // the console of the last stream, zero before the first one
  int update_checked_day;       // days since 1970 of the last look for a newer VitaPlay
  char update_seen[16];         // the newer version Home already announced, "" for none
  int auto_relaunch_pct;        // auto relaunch threshold, 50, 60 or 70 percent of the start target
  int defaults_rev;             // one-time migration marker of the beta 3 defaults (config.c)
  /* VitaPlay beta 2: the last stream of 30 s or more, for Home ("Last session"). 0 = none. */
  int last_session_date;      // YYYYMMDD, Vita local time
  int last_session_minutes;   // length, rounded
  int last_session_delay_ms;  // median of the per-second real delay
  int last_session_height;    // 360, 540, 720 or 1080
  int last_session_fps;       // 30 or 60
  VitaChiakiLatencyMode latency_mode;
  int away_bitrate;  // Away Bitrate: VITA_AWAY_BITRATE_AUTO or a VitaChiakiLatencyMode step
  /* VitaPlay 0.1.30: the player's own picture settings, brought back by the profile Custom. */
  bool custom_profile_set;
  StreamProfileValues custom_profile;
  VitaLoggingConfig logging;
  VitaChiakiBackground background;  // Picture behind menus, default Light
  bool background_animation;        // Animations On (default) or Off: Off holds the picture still
  bool ui_sounds;                   // VitaPlay: Navigation Sounds in the menus, default off
  VitaChiakiTheme theme;            // XMB colour theme, default Ocean
  bool show_button_hints;    // Draw the button hint row on menus (not the in-stream exit hint)
  RoomIconTable room_icons;  // Per-console room icon choices, keyed by console MAC
  ConsoleBook console_book;  // Names, Internet addresses and routes of the consoles, by MAC
} VitaChiakiConfig;

/* VitaPlay 0.1.27: the Statistics choice, 0 Off, 1 Light, 2 Full, kept as show_latency and
 * stats_light so an older config (show_latency only) reads as Off or Full. */
#define VITA_STATS_VIEW_COUNT 3
static inline int vita_stats_view(const VitaChiakiConfig *cfg) {
  return !cfg->show_latency ? 0 : (cfg->stats_light ? 1 : 2);
}
static inline void vita_stats_view_set(VitaChiakiConfig *cfg, int view) {
  cfg->show_latency = view != 0;
  if (view != 0)
    cfg->stats_light = view == 1;
}

/** config_profile_values() / config_apply_profile_values() - The five settings a profile holds
 * (stream_profile.h), read from and written to the config. */
StreamProfileValues config_profile_values(const VitaChiakiConfig *cfg);
void config_apply_profile_values(VitaChiakiConfig *cfg, const StreamProfileValues *values);

/** config_offered_bitrates() - Turn each saved bitrate that is no longer offered into the nearest
 * one (latency_policy_offered()): after loading, and when 25 Mbit/s is switched off. */
void config_offered_bitrates(VitaChiakiConfig *cfg);

/** config_set_log_game() - Keep @name as the game of the session log, without what a record or the
 * settings file cannot hold; "" for none. */
void config_set_log_game(VitaChiakiConfig *cfg, const char *name);

void config_parse(VitaChiakiConfig *cfg);
/* What the first-launch import of the VitaRPS5 settings file did during config_parse()
 * (legacy_import.h); bytes_out (may be NULL) receives the size copied. Logged once logging is up.
 */
LegacyImportResult config_legacy_import_result(size_t *bytes_out);

/**
 * config_psn_account_id_in_use() - The account ID pairing and internet connect must use.
 * @cfg:  The config; may be NULL.
 * @used: Out, may be NULL: whether the Vita's or the manual ID is returned.
 *
 * Returns a borrowed base64 string, or NULL when there is none. See psn_account_id_in_use().
 */
const char *config_psn_account_id_in_use(const VitaChiakiConfig *cfg, PsnAccountIdSource *used);

/**
 * Saves the config and waits for the write: true only when the file was really written. For
 * callers that act on the result (pairing, host edits). Waits behind any save already queued, so
 * order with config_serialize_async() is kept. Costs ~100 ms on the caller.
 */
bool config_serialize(VitaChiakiConfig *cfg);

/**
 * Saves the config without waiting for the memory card: formats it now (on the caller's thread,
 * which owns @p cfg) and queues the write. For UI-thread callers that only log a failure; the
 * writer logs a failed write. A later save replaces one still waiting (see config_writer.h).
 */
void config_serialize_async(VitaChiakiConfig *cfg);
