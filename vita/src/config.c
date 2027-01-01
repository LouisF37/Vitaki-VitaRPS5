#include <stdio.h>
#include <stdlib.h>
#include <sys/param.h>
#include <string.h>
#include <tomlc99/toml.h>

#include "config.h"
#include "config_internal.h"
#include "config_hosts.h"
#include "config_writer.h"
#include "context.h"
#include "host.h"
#include "latency_policy.h"
#include "room_icons.h"
#include "ui/ui_draw_stats.h"
#include "token_crypto.h"
#include "test_options.h"
#include "toml_write.h"
#include "util.h"
#include "vita_clocks.h"

typedef struct bool_setting_spec_t {
  const char *key;
  bool default_value;
  bool *out_value;
} BoolSettingSpec;

typedef struct bool_serialize_spec_t {
  const char *key;
  bool value;
} BoolSerializeSpec;

static void config_set_defaults(VitaChiakiConfig *cfg, bool circle_btn_confirm_default) {
  cfg->psn_account_id = NULL;
  cfg->psn_account_id_manual = NULL;
  cfg->psn_account_id_source = PSN_ACCOUNT_ID_SOURCE_VITA;
  cfg->psn_oauth_access_token = NULL;
  cfg->psn_oauth_refresh_token = NULL;
  cfg->psn_oauth_expires_at_unix = 0;
  cfg->psn_oauth_device_code_url = NULL;
  cfg->psn_oauth_authorize_url = NULL;
  cfg->psn_oauth_token_url = NULL;
  cfg->psn_oauth_client_id = NULL;
  cfg->psn_oauth_client_secret = NULL;
  cfg->psn_oauth_scope = NULL;
  cfg->psn_oauth_redirect_uri = NULL;
  cfg->psn_client_duid = NULL;
  cfg->psn_auth_provenance = 0;
  cfg->latency_mode_migration = 0;
  cfg->psn_remoteplay_enabled = false;
  cfg->auto_discovery = true;
  cfg->resolution = CHIAKI_VIDEO_RESOLUTION_PRESET_540p;
  cfg->fps = CHIAKI_VIDEO_FPS_PRESET_60;
  cfg->controller_map_id = VITAKI_CONTROLLER_MAP_CUSTOM_1;
  for (int i = 0; i < 3; i++) {
    controller_map_storage_set_defaults(&cfg->custom_maps[i]);
    cfg->custom_maps_valid[i] = false;
  }
  cfg->show_latency = false;
  cfg->stats_light = false;
  cfg->show_network_indicator = true;
  cfg->show_stream_exit_hint = true;
  /* VitaPlay 0.1.30: a fresh install starts on the profile Smooth: 8 Mbit/s and 60 fps. */
  cfg->latency_mode = VITA_LATENCY_MODE_MAX_PLUS;
  cfg->away_bitrate = VITA_AWAY_BITRATE_AUTO;
  cfg->stretch_video = false;
  cfg->send_actual_start_bitrate = true;
  cfg->clamp_soft_restart_bitrate = true;
  cfg->submit_on_missing_ref = true;  // Motion during loss, on since beta 2
  cfg->long_decode_queue = true;
  /* VitaPlay beta 2 defaults, from the beta 1 measurements (docs/design/streaming.md 12.7). */
  cfg->spaced_decoder_calls = false;
  cfg->display_mode = VITA_DISPLAY_MODE_SMOOTH;
  cfg->two_step_decoder = true;
  cfg->auto_relaunch = false;
  cfg->frame_records = true;
  /* VitaPlay beta 3 defaults (docs/design/streaming.md 14): chosen from the tests of 21 and
   * 22/12/2026. A config written before them is moved once by migrate_beta3_defaults(). */
  cfg->heartbeat_reply = true;
  cfg->smooth_catchup = true;
  cfg->faster_input = true;
  /* VitaPlay 0.1.28: off until the A-B-A tests (docs/design/streaming.md 15). */
  cfg->late_packet_wait = false;
  cfg->extend_damage_reports = false;
  cfg->smooth_late_draw = false;
  cfg->decoder_catchup = false;
  cfg->fast_connect = false;
  cfg->resend_inputs = false;
  /* VitaPlay 0.1.30 (streaming.md 16). */
  cfg->skip_repeats = false;
  cfg->console_keyboard = false;
  /* VitaPlay 0.1.31 (streaming.md 17). */
  cfg->plain_picture = false;
  cfg->speed = 0;
  cfg->auto_test = 0;
  /* VitaPlay 0.1.32 (streaming.md 18). */
  cfg->light_receive = false;
  cfg->fast_display = false;
  cfg->short_draw_margin = false;
  /* VitaPlay 0.1.33 (streaming.md 19). */
  cfg->auto_draw_margin = false;
  cfg->direct_display = false;
  cfg->picture_thread = false;
  cfg->low_delay_decoder = false;
  cfg->exact_loss_count = false;
  cfg->quiet_heartbeat = false;
  cfg->patient_key_request = false;
  cfg->early_damage_report = false;
  cfg->damage_report_only = false;
  cfg->fast_message_resend = false;
  /* VitaPlay 0.1.35 (streaming.md 20). */
  cfg->late_guard = false;
  cfg->keep_pieces = false;
  cfg->sound_reserve = false;
  cfg->known_network = false;
  cfg->bitrate_25 = false;
  /* VitaPlay 0.1.37 (streaming.md 22). */
  cfg->light_wait = false;
  cfg->foretold_decode = false;
  cfg->paced_input = false;
  cfg->console_trial = CHIAKI_CONSOLE_TRIAL_NONE;
  cfg->light_statistics = false;
  cfg->picture_watch = false;
  cfg->wifi_bitrates = false;
  memset(&cfg->wifi_bitrate_table, 0, sizeof(cfg->wifi_bitrate_table));
  cfg->stick_dead_zone = 0;
  cfg->sound_volume = 100;
  cfg->log_game[0] = '\0';
  cfg->connect_at_launch = false;
  memset(cfg->last_console_mac, 0, sizeof(cfg->last_console_mac));
  cfg->update_checked_day = 0;
  cfg->update_seen[0] = '\0';
  cfg->custom_profile_set = false;
  memset(&cfg->console_book, 0, sizeof(cfg->console_book));
  cfg->loss_reports = 0; /* CHIAKI_LOSS_REPORTS_ALL until the Sustained only test decides */
  cfg->auto_relaunch_pct = 50;
  cfg->defaults_rev = 0;
  cfg->last_session_date = 0;
  cfg->last_session_minutes = 0;
  cfg->last_session_delay_ms = 0;
  cfg->last_session_height = 0;
  cfg->last_session_fps = 0;
  cfg->background = VITA_BACKGROUND_LUMIERE;
  cfg->background_animation = true;
  cfg->ui_sounds = false;
  cfg->theme = VITA_THEME_OCEAN;
  cfg->show_button_hints = true;
  cfg->room_icons.count = 0;
  cfg->circle_btn_confirm = circle_btn_confirm_default;
  cfg->microphone = false;
  cfg->show_mic_button = true;
  cfg->motion_deadband = false;
  vita_logging_config_set_defaults(&cfg->logging);
}

static void load_custom_map_slot(toml_table_t *custom_map, ControllerMapStorage *map,
                                 bool *valid_out) {
  toml_datum_t datum = toml_bool_in(custom_map, "valid");
  bool valid = datum.ok ? datum.u.b : false;
  *valid_out = valid;
  if (!valid)
    return;

  for (int i = 0; i < VITAKI_CTRL_IN_COUNT; i++) {
    char key[24];
    snprintf(key, sizeof(key), "slot_%d", i);
    datum = toml_int_in(custom_map, key);
    map->in_out_btn[i] = datum.ok ? (int)datum.u.i : 0;
  }
  datum = toml_int_in(custom_map, "in_l2");
  map->in_l2 = datum.ok ? (int)datum.u.i : VITAKI_CTRL_IN_NONE;
  datum = toml_int_in(custom_map, "in_r2");
  map->in_r2 = datum.ok ? (int)datum.u.i : VITAKI_CTRL_IN_NONE;
}

static void parse_custom_map_slots(VitaChiakiConfig *cfg, toml_table_t *parsed) {
  for (int slot = 0; slot < 3; slot++) {
    char section_name[32];
    snprintf(section_name, sizeof(section_name), "controller_custom_map_%d", slot + 1);
    toml_table_t *custom_map = toml_table_in(parsed, section_name);
    if (!custom_map)
      continue;
    load_custom_map_slot(custom_map, &cfg->custom_maps[slot], &cfg->custom_maps_valid[slot]);
  }
}

static void migrate_legacy_custom_map_if_needed(VitaChiakiConfig *cfg, toml_table_t *parsed) {
  if (cfg->custom_maps_valid[0])
    return;

  toml_table_t *old_custom_map = toml_table_in(parsed, "controller_custom_map");
  if (!old_custom_map)
    return;

  bool old_valid = false;
  load_custom_map_slot(old_custom_map, &cfg->custom_maps[0], &old_valid);
  cfg->custom_maps_valid[0] = old_valid;
}

static void serialize_bool_settings(FILE *fp, const BoolSerializeSpec *specs, size_t count) {
  for (size_t i = 0; i < count; i++) {
    fprintf(fp, "%s = %s\n", specs[i].key, specs[i].value ? "true" : "false");
  }
}

static void parse_logging_settings(VitaChiakiConfig *cfg, toml_table_t *parsed) {
#if defined(VITARPS5_ALLOW_RUNTIME_LOGGING_CONFIG) && VITARPS5_ALLOW_RUNTIME_LOGGING_CONFIG
  toml_table_t *logging = toml_table_in(parsed, "logging");
  if (!logging)
    return;

  toml_datum_t datum = toml_bool_in(logging, "enabled");
  if (datum.ok)
    cfg->logging.enabled = datum.u.b;

  datum = toml_bool_in(logging, "force_error_logging");
  if (datum.ok)
    cfg->logging.force_error_logging = datum.u.b;

  datum = toml_string_in(logging, "profile");
  if (datum.ok) {
    cfg->logging.profile = vita_logging_profile_from_string(datum.u.s);
    free(datum.u.s);
  }

  // NOTE: this only bounds the TOML value to the absolute range [8,
  // VITA_LOG_QUEUE_DEPTH_MAX] -- it does NOT floor it against the build's
  // compiled default (VITARPS5_LOGGING_DEFAULT_QUEUE_DEPTH), so a TOML value
  // below that default is accepted here and silently lowers the effective
  // queue depth. That floor is enforced downstream, intentionally, in
  // vita_log_module_init() (logging.c) -- the last chokepoint before the
  // merged config fixes the actual ring size, and the only place that knows
  // both the compiled default and the final effective value. Keep the
  // floor policy there; don't duplicate or fragment it by adding one here.
  datum = toml_int_in(logging, "queue_depth");
  if (datum.ok) {
    if (datum.u.i < 8)
      cfg->logging.queue_depth = 8;
    else if (datum.u.i > VITA_LOG_QUEUE_DEPTH_MAX)
      cfg->logging.queue_depth = VITA_LOG_QUEUE_DEPTH_MAX;
    else
      cfg->logging.queue_depth = datum.u.i;
  }

  const toml_datum_t path_datum = toml_string_in(logging, "path");
  if (path_datum.ok) {
    strncpy(cfg->logging.path, path_datum.u.s, sizeof(cfg->logging.path) - 1);
    cfg->logging.path[sizeof(cfg->logging.path) - 1] = '\0';
    free(path_datum.u.s);
  }
#else
  // Production build: Ignore [logging] section in TOML entirely.
  (void)cfg;
  (void)toml_table_in(parsed, "logging");
#endif
}

static bool config_parse_file_with_queue_fix(toml_table_t **parsed_out) {
  char errbuf[200];
  bool attempted_queue_fix = false;

  config_writer_recover_backup(CFG_FILENAME);
  while (true) {
    FILE *fp = fopen(CFG_FILENAME, "r");
    if (!fp) {
      CHIAKI_LOGE(&(context.log), "Failed to open %s for reading", CFG_FILENAME);
      return false;
    }

    toml_table_t *parsed = toml_parse_file(fp, errbuf, sizeof(errbuf));
    fclose(fp);
    if (parsed) {
      *parsed_out = parsed;
      return true;
    }

    if (attempted_queue_fix || !config_fix_legacy_queue_depth()) {
      CHIAKI_LOGE(&(context.log), "Failed to parse config due to illegal TOML: %s", errbuf);
      return false;
    }

    attempted_queue_fix = true;
    CHIAKI_LOGW(&(context.log),
                "Recovered invalid logging.queue_depth entry, resetting to default (%u)",
                VITA_LOG_DEFAULT_QUEUE_DEPTH);
  }
}

/* VitaPlay 0.1.31: the next save replaces the file that could not be read. It is kept aside first,
 * so that the pairings in it are not lost, and the player is told. */
static void keep_unreadable_config(void) {
  FILE *in = fopen(CFG_FILENAME, "rb");
  FILE *out = in ? fopen(CFG_FILENAME CFG_UNREADABLE_SUFFIX, "wb") : NULL;
  char buf[1024];
  size_t n;
  while (out && (n = fread(buf, 1, sizeof(buf), in)) > 0)
    fwrite(buf, 1, n, out);
  if (out)
    fclose(out);
  if (in)
    fclose(in);
  LOGE("The settings file cannot be read; a copy is in %s", CFG_FILENAME CFG_UNREADABLE_SUFFIX);
  context.start_message = "Your settings could not be read. A copy was kept on the memory card.";
}

static bool config_validate_general_section(toml_table_t *parsed) {
  toml_table_t *general = toml_table_in(parsed, "general");
  if (!general) {
    CHIAKI_LOGE(&(context.log), "Failed to parse config due to missing [general] section");
    return false;
  }

  toml_datum_t datum = toml_int_in(general, "version");
  if (!datum.ok || datum.u.i != CFG_VERSION) {
    CHIAKI_LOGE(&(context.log), "Failed to parse config due to bad general.version, expected %d.",
                CFG_VERSION);
    return false;
  }

  return true;
}

/*
 * load_token_from_encrypted — Decrypt and store one token from a TOML key.
 *
 * @param settings   TOML table to read from.
 * @param toml_key   Key name for the encrypted blob (e.g. "psn_oauth_access_token_enc").
 * @param out_field  Pointer to the config field to populate; cleared on failure.
 * @param kind       Human-readable label used only for log messages (no token data).
 *
 * Returns TOKEN_LOAD_ABSENT  if the key is not present (benign).
 * Returns TOKEN_LOAD_OK      if the key was present and decryption succeeded.
 * Returns TOKEN_LOAD_FAILED  if the key was present but decryption failed;
 *   a warning has already been logged — caller must not fall back to plaintext.
 */
static TokenLoadResult load_token_from_encrypted(toml_table_t *settings, const char *toml_key,
                                                 char **out_field, const char *kind) {
  toml_datum_t datum = toml_string_in(settings, toml_key);
  if (!datum.ok)
    return TOKEN_LOAD_ABSENT;

  char *decrypted = token_crypto_decrypt(datum.u.s, kind);
  free(datum.u.s);

  if (!decrypted) {
    CHIAKI_LOGW(&(context.log), "PSN token blob decrypt failed; clearing (re-auth required)");
    free(*out_field);
    *out_field = NULL;
    return TOKEN_LOAD_FAILED;
  }

  free(*out_field);
  *out_field = decrypted;
  return TOKEN_LOAD_OK;
}

/*
 * parse_basic_settings — Load scalar settings and PSN OAuth tokens from TOML.
 *
 * @param migrated_plaintext_tokens  Set to true if at least one legacy
 *   plaintext token key was consumed (no _enc key was present), signalling that
 *   the caller should re-serialize the config to persist the encrypted form and
 *   drop the legacy plaintext keys from disk.
 */
static void parse_basic_settings(VitaChiakiConfig *cfg, toml_table_t *settings,
                                 bool *migrated_plaintext_tokens) {
  toml_datum_t datum;
  if (!settings)
    return;

  datum = toml_bool_in(settings, "auto_discovery");
  cfg->auto_discovery = datum.ok ? datum.u.b : true;

  datum = toml_string_in(settings, "psn_account_id");
  if (datum.ok)
    cfg->psn_account_id = datum.u.s;

  datum = toml_string_in(settings, "psn_account_id_manual");
  if (datum.ok)
    cfg->psn_account_id_manual = datum.u.s;

  datum = toml_string_in(settings, "psn_account_id_source");
  if (datum.ok) {
    if (strcmp(datum.u.s, PSN_ACCOUNT_ID_SOURCE_MANUAL_KEY) == 0)
      cfg->psn_account_id_source = PSN_ACCOUNT_ID_SOURCE_MANUAL;
    free(datum.u.s);
  }
  PsnAccountIdSource used;
  config_psn_account_id_in_use(cfg, &used);
  if (cfg->psn_account_id_source != used)
    CHIAKI_LOGI(&(context.log),
                "Manual PSN account ID is chosen but none is saved; using the Vita's ID until one "
                "is entered");

  /*
   * Token loading strategy (per design in #81):
   *  1. If encrypted keys (*_enc) are present, decrypt them and use the result.
   *     A failed decryption clears the field and forces re-authentication.
   *  2. If encrypted keys are absent but legacy plaintext keys exist, load the
   *     plaintext into memory.  The next config_serialize() will migrate these
   *     to encrypted form and omit the plaintext keys from disk.
   *  3. If neither is present, the fields remain NULL (user must authenticate).
   *
   * Both encrypted and plaintext may coexist during migration — encrypted wins.
   */
  TokenLoadResult access_enc_result = load_token_from_encrypted(
      settings, "psn_oauth_access_token_enc", &cfg->psn_oauth_access_token, "access");
  TokenLoadResult refresh_enc_result = load_token_from_encrypted(
      settings, "psn_oauth_refresh_token_enc", &cfg->psn_oauth_refresh_token, "refresh");

  if (access_enc_result == TOKEN_LOAD_ABSENT) {
    /* _enc key not present — fall back to legacy plaintext key for migration. */
    datum = toml_string_in(settings, "psn_oauth_access_token");
    if (datum.ok) {
      free(cfg->psn_oauth_access_token);
      cfg->psn_oauth_access_token = datum.u.s;
      *migrated_plaintext_tokens = true;
    }
  }
  /* TOKEN_LOAD_FAILED: _enc key was present but decrypt failed.
   * Do NOT fall back to plaintext — the field has been cleared and the user
   * must re-authenticate.  Falling back would silently contradict the warning
   * already logged by load_token_from_encrypted. */

  if (refresh_enc_result == TOKEN_LOAD_ABSENT) {
    /* _enc key not present — fall back to legacy plaintext key for migration. */
    datum = toml_string_in(settings, "psn_oauth_refresh_token");
    if (datum.ok) {
      free(cfg->psn_oauth_refresh_token);
      cfg->psn_oauth_refresh_token = datum.u.s;
      *migrated_plaintext_tokens = true;
    }
  }
  /* TOKEN_LOAD_FAILED: same reasoning as access token above — no plaintext fallback. */

  datum = toml_int_in(settings, "psn_oauth_expires_at_unix");
  if (datum.ok && datum.u.i > 0)
    cfg->psn_oauth_expires_at_unix = (uint64_t)datum.u.i;

  datum = toml_string_in(settings, "psn_oauth_device_code_url");
  if (datum.ok)
    cfg->psn_oauth_device_code_url = datum.u.s;

  datum = toml_string_in(settings, "psn_oauth_authorize_url");
  if (datum.ok)
    cfg->psn_oauth_authorize_url = datum.u.s;

  datum = toml_string_in(settings, "psn_oauth_token_url");
  if (datum.ok)
    cfg->psn_oauth_token_url = datum.u.s;

  datum = toml_string_in(settings, "psn_oauth_client_id");
  if (datum.ok)
    cfg->psn_oauth_client_id = datum.u.s;

  datum = toml_string_in(settings, "psn_oauth_client_secret");
  if (datum.ok)
    cfg->psn_oauth_client_secret = datum.u.s;

  datum = toml_string_in(settings, "psn_oauth_scope");
  if (datum.ok)
    cfg->psn_oauth_scope = datum.u.s;

  datum = toml_string_in(settings, "psn_oauth_redirect_uri");
  if (datum.ok)
    cfg->psn_oauth_redirect_uri = datum.u.s;

  datum = toml_string_in(settings, "psn_client_duid");
  if (datum.ok)
    cfg->psn_client_duid = datum.u.s;

  datum = toml_int_in(settings, "psn_auth_provenance");
  if (datum.ok)
    cfg->psn_auth_provenance = (int)datum.u.i;

  datum = toml_int_in(settings, "latency_mode_migration");
  if (datum.ok)
    cfg->latency_mode_migration = (int)datum.u.i;

  datum = toml_int_in(settings, "controller_map_id");
  if (datum.ok)
    cfg->controller_map_id = datum.u.i;

  /* VitaPlay beta 1: an unknown value keeps the default. */
  datum = toml_int_in(settings, "display_mode");
  if (datum.ok && datum.u.i >= 0 && datum.u.i < VITA_DISPLAY_MODE_COUNT)
    cfg->display_mode = (int)datum.u.i;

  /* VitaPlay beta 3: Loss reports, 0 All, 1 Sustained only, 2 None, 3 Under 1 % (0.1.38); anything
   * else keeps All. */
  datum = toml_int_in(settings, "loss_reports");
  if (datum.ok && datum.u.i >= 0 && datum.u.i < CHIAKI_LOSS_REPORTS_COUNT)
    cfg->loss_reports = (int)datum.u.i;

  datum = toml_int_in(settings, "defaults_rev");
  if (datum.ok && datum.u.i >= 0)
    cfg->defaults_rev = (int)datum.u.i;

  /* VitaPlay beta 2: only 50, 60 and 70 are offered; anything else keeps 50. */
  datum = toml_int_in(settings, "auto_relaunch_pct");
  if (datum.ok && (datum.u.i == 50 || datum.u.i == 60 || datum.u.i == 70))
    cfg->auto_relaunch_pct = (int)datum.u.i;

  /* VitaPlay beta 2: Home's "Last session"; a value out of its range drops the whole summary. */
  struct {
    const char *key;
    int *out;
    long long max;
  } last[] = {{"last_session_date", &cfg->last_session_date, 99991231},
              {"last_session_minutes", &cfg->last_session_minutes, 100000},
              {"last_session_delay_ms", &cfg->last_session_delay_ms, 10000},
              {"last_session_height", &cfg->last_session_height, 4320},
              {"last_session_fps", &cfg->last_session_fps, 240}};
  bool last_ok = true;
  for (size_t i = 0; i < sizeof(last) / sizeof(last[0]); i++) {
    datum = toml_int_in(settings, last[i].key);
    if (!datum.ok)
      continue;
    if (datum.u.i < 0 || datum.u.i > last[i].max)
      last_ok = false;
    else
      *last[i].out = (int)datum.u.i;
  }
  if (!last_ok)
    cfg->last_session_date = 0;
}

/*
 * parse_theme — Reads settings.theme. A missing key keeps the default; a value outside the
 * VitaChiakiTheme range is not trusted (it indexes the theme table) and resets to Ocean.
 */
static void parse_theme(VitaChiakiConfig *cfg, toml_table_t *settings) {
  if (!settings)
    return;
  toml_datum_t datum = toml_int_in(settings, "theme");
  if (!datum.ok)
    return;
  if (datum.u.i < 0 || datum.u.i >= VITA_THEME_COUNT) {
    CHIAKI_LOGW(&(context.log), "Ignoring out-of-range theme %lld; using %d", (long long)datum.u.i,
                VITA_THEME_OCEAN);
    cfg->theme = VITA_THEME_OCEAN;
    return;
  }
  cfg->theme = (VitaChiakiTheme)datum.u.i;
}

/**
 * Load the Away Bitrate (config key away_bitrate): "auto" or a Latency Mode key such as "max".
 * Absent or unknown text keeps the default, Auto.
 */
static void parse_away_bitrate(VitaChiakiConfig *cfg, toml_table_t *settings) {
  if (!settings)
    return;
  toml_datum_t datum = toml_string_in(settings, "away_bitrate");
  if (!datum.ok)
    return;
  cfg->away_bitrate = parse_away_bitrate_value(datum.u.s);
  free(datum.u.s);
}

/*
 * parse_background — Reads settings.background_scene (text, config_values.c). A missing or unknown
 * value keeps the default, Light. The old integer `background` (Waves or Glyphs) and the old blur
 * keys are never read; the next save drops them.
 */
static void parse_background(VitaChiakiConfig *cfg, toml_table_t *settings) {
  if (!settings)
    return;
  toml_datum_t datum = toml_string_in(settings, "background_scene");
  if (!datum.ok)
    return;
  cfg->background = parse_background_scene(datum.u.s);
  free(datum.u.s);
}

/*
 * parse_custom_profile — Reads the player's own picture settings (VitaPlay 0.1.30,
 * stream_profile.h), written as one text "resolution,fps,home,away,display". A value outside its
 * range drops them all: Custom then keeps the settings as they are.
 */
static void parse_custom_profile(VitaChiakiConfig *cfg, toml_table_t *settings) {
  if (!settings)
    return;
  toml_datum_t datum = toml_string_in(settings, "custom_profile");
  if (datum.ok) {
    StreamProfileValues v;
    if (sscanf(datum.u.s, "%d,%d,%d,%d,%d", &v.resolution, &v.fps, &v.home_bitrate, &v.away_bitrate,
               &v.display_mode) == 5 &&
        v.resolution >= CHIAKI_VIDEO_RESOLUTION_PRESET_360p &&
        v.resolution <= CHIAKI_VIDEO_RESOLUTION_PRESET_1080p &&
        (v.fps == CHIAKI_VIDEO_FPS_PRESET_30 || v.fps == CHIAKI_VIDEO_FPS_PRESET_60) &&
        v.home_bitrate >= 0 && v.home_bitrate < VITA_LATENCY_MODE_COUNT &&
        v.away_bitrate >= VITA_AWAY_BITRATE_AUTO && v.away_bitrate < VITA_AWAY_BITRATE_COUNT &&
        v.display_mode >= 0 && v.display_mode < VITA_DISPLAY_MODE_COUNT) {
      cfg->custom_profile = v;
      cfg->custom_profile_set = true;
    }
    free(datum.u.s);
  }
  datum = toml_string_in(settings, "last_console");
  if (datum.ok) {
    unsigned b[6];
    if (sscanf(datum.u.s, "%2x%2x%2x%2x%2x%2x", &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) == 6)
      for (int i = 0; i < 6; i++)
        cfg->last_console_mac[i] = (uint8_t)b[i];
    free(datum.u.s);
  }
  datum = toml_int_in(settings, "speed");
  if (datum.ok && datum.u.i >= 0 && datum.u.i < VITA_SPEED_COUNT)
    cfg->speed = (int)datum.u.i;
  datum = toml_int_in(settings, "auto_test");
  if (datum.ok && datum.u.i >= 0 && datum.u.i < AUTO_TEST_OPTION_COUNT)
    cfg->auto_test = (int)datum.u.i;
  /* 0.1.38: another name, as the list lost its first choice: an old file's number is not read. */
  datum = toml_int_in(settings, "ps5_request");
  if (datum.ok && datum.u.i >= 0 && datum.u.i < CHIAKI_CONSOLE_TRIAL_COUNT)
    cfg->console_trial = (int)datum.u.i;
  datum = toml_int_in(settings, "stick_dead_zone");
  if (datum.ok && datum.u.i > 0 && datum.u.i <= STICK_DEAD_ZONE_MAX)
    cfg->stick_dead_zone = (int)(datum.u.i / STICK_DEAD_ZONE_STEP * STICK_DEAD_ZONE_STEP);
  datum = toml_int_in(settings, "sound_volume");
  if (datum.ok && (datum.u.i == 125 || datum.u.i == 150))
    cfg->sound_volume = (int)datum.u.i;
  datum = toml_string_in(settings, "wifi_bitrate_table");
  if (datum.ok) {
    wifi_bitrates_parse(&cfg->wifi_bitrate_table, datum.u.s);
    free(datum.u.s);
  }
  datum = toml_string_in(settings, "log_game");
  if (datum.ok) {
    config_set_log_game(cfg, datum.u.s);
    free(datum.u.s);
  }
  datum = toml_int_in(settings, "update_checked_day");
  if (datum.ok)
    cfg->update_checked_day = (int)datum.u.i;
  datum = toml_string_in(settings, "update_seen");
  if (datum.ok) {
    /* Written back to the file: only what a version is made of. */
    if (strspn(datum.u.s, "0123456789.") == strlen(datum.u.s))
      snprintf(cfg->update_seen, sizeof(cfg->update_seen), "%s", datum.u.s);
    free(datum.u.s);
  }
}

/* Letters, digits, spaces and a few signs only: the name is a field of a log record (no '|') and a
 * string of the settings file. Bytes of a longer character are kept as they are. */
void config_set_log_game(VitaChiakiConfig *cfg, const char *name) {
  size_t n = 0;
  for (const char *p = name; p && *p && n + 1 < sizeof(cfg->log_game); p++) {
    const unsigned char c = (unsigned char)*p;
    if (c < 0x20 || c == 0x7F || c == '|' || c == '=' || c == '"' || c == '\\')
      continue;
    if (c == ' ' && n == 0)
      continue;
    cfg->log_game[n++] = (char)c;
  }
  while (n > 0 && (cfg->log_game[n - 1] == ' ' || (cfg->log_game[n - 1] & 0xC0) == 0xC0))
    n--;
  cfg->log_game[n] = '\0';
}

/* VitaPlay 0.1.35: the bitrates are 3, 5, 8, 10, 15 and 20. A value of the older list becomes the
 * nearest one, except the 6 Mbit/s of the profile Lowest latency, which asks for 8 now: whoever had
 * chosen the profile keeps it. */
static void offered_bitrates(StreamProfileValues *v, bool with_25) {
  const StreamProfileValues lowest = stream_profile_values(STREAM_PROFILE_LOWEST);
  if (v->home_bitrate == VITA_LATENCY_MODE_MAX && v->away_bitrate == lowest.away_bitrate &&
      v->resolution == lowest.resolution && v->fps == lowest.fps &&
      v->display_mode == lowest.display_mode)
    v->home_bitrate = lowest.home_bitrate;
  v->home_bitrate = (int)latency_policy_offered((VitaChiakiLatencyMode)v->home_bitrate, with_25);
  if (v->away_bitrate != VITA_AWAY_BITRATE_AUTO)
    v->away_bitrate = (int)latency_policy_offered((VitaChiakiLatencyMode)v->away_bitrate, with_25);
}

void config_offered_bitrates(VitaChiakiConfig *cfg) {
  StreamProfileValues now = config_profile_values(cfg);
  offered_bitrates(&now, cfg->bitrate_25);
  config_apply_profile_values(cfg, &now);
  if (cfg->custom_profile_set)
    offered_bitrates(&cfg->custom_profile, cfg->bitrate_25);
}

StreamProfileValues config_profile_values(const VitaChiakiConfig *cfg) {
  return (StreamProfileValues){(int)cfg->resolution, (int)cfg->fps, (int)cfg->latency_mode,
                               cfg->away_bitrate, cfg->display_mode};
}

void config_apply_profile_values(VitaChiakiConfig *cfg, const StreamProfileValues *values) {
  cfg->resolution = (ChiakiVideoResolutionPreset)values->resolution;
  cfg->fps = (ChiakiVideoFPSPreset)values->fps;
  cfg->latency_mode = (VitaChiakiLatencyMode)values->home_bitrate;
  cfg->away_bitrate = values->away_bitrate;
  cfg->display_mode = values->display_mode;
}

static void normalize_controller_map_id(VitaChiakiConfig *cfg) {
  if (cfg->controller_map_id == VITAKI_CONTROLLER_MAP_CUSTOM_1 ||
      cfg->controller_map_id == VITAKI_CONTROLLER_MAP_CUSTOM_2 ||
      cfg->controller_map_id == VITAKI_CONTROLLER_MAP_CUSTOM_3) {
    return;
  }
  cfg->controller_map_id = VITAKI_CONTROLLER_MAP_CUSTOM_1;
}

static void parse_bool_settings_with_migration(VitaChiakiConfig *cfg, toml_table_t *settings,
                                               toml_table_t *parsed,
                                               bool circle_btn_confirm_default,
                                               bool *migrated_legacy_settings,
                                               bool *migrated_root_settings) {
  BoolSettingSpec bool_settings[] = {
      {"circle_btn_confirm", circle_btn_confirm_default, &cfg->circle_btn_confirm},
      {"microphone", false, &cfg->microphone},
      {"show_mic_button", true, &cfg->show_mic_button},
      {"motion_deadband", false, &cfg->motion_deadband},
      {"show_latency", false, &cfg->show_latency},
      {"stats_light", false, &cfg->stats_light},
      {"show_network_indicator", true, &cfg->show_network_indicator},
      {"show_stream_exit_hint", true, &cfg->show_stream_exit_hint},
      {"stretch_video", false, &cfg->stretch_video},
      {"send_actual_start_bitrate", true, &cfg->send_actual_start_bitrate},
      {"clamp_soft_restart_bitrate", true, &cfg->clamp_soft_restart_bitrate},
      {"submit_on_missing_ref", true, &cfg->submit_on_missing_ref},
      {"long_decode_queue", true, &cfg->long_decode_queue},
      {"spaced_decoder_calls", false, &cfg->spaced_decoder_calls},
      {"two_step_decoder", true, &cfg->two_step_decoder},
      {"auto_relaunch", false, &cfg->auto_relaunch},
      {"frame_records", true, &cfg->frame_records},
      {"heartbeat_reply", true, &cfg->heartbeat_reply},
      {"smooth_catchup", true, &cfg->smooth_catchup},
      {"faster_input", true, &cfg->faster_input},
      {"late_packet_wait", false, &cfg->late_packet_wait},
      {"extend_damage_reports", false, &cfg->extend_damage_reports},
      {"smooth_late_draw", false, &cfg->smooth_late_draw},
      {"decoder_catchup", false, &cfg->decoder_catchup},
      {"fast_connect", false, &cfg->fast_connect},
      {"resend_inputs", false, &cfg->resend_inputs},
      {"skip_repeats", false, &cfg->skip_repeats},
      {"console_keyboard", false, &cfg->console_keyboard},
      {"plain_picture", false, &cfg->plain_picture},
      {"light_receive", false, &cfg->light_receive},
      {"fast_display", false, &cfg->fast_display},
      {"short_draw_margin", false, &cfg->short_draw_margin},
      {"auto_draw_margin", false, &cfg->auto_draw_margin},
      {"direct_display", false, &cfg->direct_display},
      {"picture_thread", false, &cfg->picture_thread},
      {"low_delay_decoder", false, &cfg->low_delay_decoder},
      {"exact_loss_count", false, &cfg->exact_loss_count},
      {"quiet_heartbeat", false, &cfg->quiet_heartbeat},
      {"patient_key_request", false, &cfg->patient_key_request},
      {"early_damage_report", false, &cfg->early_damage_report},
      {"damage_report_only", false, &cfg->damage_report_only},
      {"fast_message_resend", false, &cfg->fast_message_resend},
      {"late_guard", false, &cfg->late_guard},
      {"keep_pieces", false, &cfg->keep_pieces},
      {"sound_reserve", false, &cfg->sound_reserve},
      {"known_network", false, &cfg->known_network},
      {"bitrate_25", false, &cfg->bitrate_25},
      {"foretold_decode", false, &cfg->foretold_decode},
      {"light_wait", false, &cfg->light_wait},
      {"paced_input", false, &cfg->paced_input},
      {"light_statistics", false, &cfg->light_statistics},
      {"picture_watch", false, &cfg->picture_watch},
      {"wifi_bitrates", false, &cfg->wifi_bitrates},
      {"connect_at_launch", false, &cfg->connect_at_launch},
      {"show_button_hints", true, &cfg->show_button_hints},
      {"background_animation", true, &cfg->background_animation},
      {"ui_sounds", false, &cfg->ui_sounds},
      {"psn_remoteplay_enabled", false, &cfg->psn_remoteplay_enabled},
      {"enable_logging", false, &cfg->logging.enabled},
  };

  size_t bool_settings_count = sizeof(bool_settings) / sizeof(bool_settings[0]);
  for (size_t i = 0; i < bool_settings_count; i++) {
    MigrationSource source = MIGRATION_SOURCE_NONE;
    parse_bool_setting_with_migration(settings, parsed, bool_settings[i].key,
                                      bool_settings[i].default_value, bool_settings[i].out_value,
                                      &source);
    apply_migration_source(source, migrated_legacy_settings, migrated_root_settings);
  }
}

/*
 * migrate_auth_provenance — One-time migration for GH #204.
 *
 * Commit 57391ae dropped the `duid` param from the OAuth authorize URL, so
 * any PSN tokens minted before the fix lack device provenance and are
 * rejected with 403 at the /np/pushNotification WebSocket. Configs below
 * PSN_AUTH_PROVENANCE_CURRENT have those tokens invalidated (forcing
 * re-authentication through the corrected authorize URL).
 *
 * The client DUID itself is intentionally left untouched here: ensure_client_
 * duid() (vita/src/psn_auth.c) is the sole consumer/producer of
 * psn_client_duid and already validates it against is_valid_client_duid() on
 * every use, regenerating on demand. This migration's own format check used
 * to duplicate that validation with a weaker (length + prefix only) test
 * that could disagree with is_valid_client_duid() and clear an otherwise-
 * valid DUID; deferring entirely to ensure_client_duid() removes that risk.
 *
 * `*migrated` is set unconditionally once the provenance check has run so
 * the PSN_AUTH_PROVENANCE_CURRENT marker is written to disk even for a
 * config with no PSN tokens yet — otherwise a fresh install would re-run
 * this migration (a harmless but wasteful no-op) on every boot.
 */
static void migrate_auth_provenance(VitaChiakiConfig *cfg, bool *migrated) {
  if (cfg->psn_auth_provenance >= PSN_AUTH_PROVENANCE_CURRENT)
    return;

  if (cfg->psn_oauth_access_token || cfg->psn_oauth_refresh_token) {
    free(cfg->psn_oauth_access_token);
    cfg->psn_oauth_access_token = NULL;
    free(cfg->psn_oauth_refresh_token);
    cfg->psn_oauth_refresh_token = NULL;
    cfg->psn_oauth_expires_at_unix = 0;
    LOGD("PSN provenance migration: invalidating pre-duid tokens (GH #204)");
  }

  cfg->psn_auth_provenance = PSN_AUTH_PROVENANCE_CURRENT;
  *migrated = true;
}

/*
 * migrate_latency_mode — One-time migration for GH #420.
 *
 * Latency Mode never changed the start bitrate before #420 (every session asked for 6 Mbps), so
 * the value a user saved carries no intent. Move every such config to the default once (Max, 6
 * Mbps, until VitaPlay 0.1.35 stopped offering it); the marker then stops it from overriding a
 * later choice. Must run after parse_latency_mode_with_migration() so it overrides the loaded
 * value.
 */
static void migrate_latency_mode(VitaChiakiConfig *cfg, bool *migrated) {
  if (!latency_policy_migrate(&cfg->latency_mode, &cfg->latency_mode_migration))
    return;
  LOGD("Latency mode migration: set to the default, start bitrate follows the setting (GH #420)");
  *migrated = true;
}

/*
 * migrate_beta3_defaults — One-time move of a config written before VitaPlay beta 3
 * (docs/design/streaming.md 14). The beta 2 tests chose Heartbeat reply, Smooth catch-up and
 * Faster input as defaults; Loss reports starts at All (the old Report zero loss diagnostic is not
 * carried over); a scene removed since (Halo, Swell, Crest) was already read as Light by
 * parse_background_scene(). The marker stops it from overriding a later choice.
 */
static void migrate_beta3_defaults(VitaChiakiConfig *cfg, bool *migrated) {
  if (cfg->defaults_rev >= VITAPLAY_DEFAULTS_REV_CURRENT)
    return;
  cfg->heartbeat_reply = true;
  cfg->smooth_catchup = true;
  cfg->faster_input = true;
  cfg->loss_reports = 0;
  cfg->defaults_rev = VITAPLAY_DEFAULTS_REV_CURRENT;
  LOGD("Defaults migration: beta 3 (heartbeat_reply, smooth_catchup, faster_input on)");
  *migrated = true;
}

static void persist_migrated_config_if_needed(VitaChiakiConfig *cfg, bool migrated_legacy_settings,
                                              bool migrated_root_settings,
                                              bool migrated_plaintext_tokens,
                                              bool migrated_plaintext_host_keys,
                                              bool migrated_auth_provenance,
                                              bool migrated_latency_mode, bool migrated_defaults) {
  if (!(migrated_legacy_settings || migrated_root_settings || migrated_plaintext_tokens ||
        migrated_plaintext_host_keys || migrated_auth_provenance || migrated_latency_mode ||
        migrated_defaults))
    return;

  if (migrated_defaults) {
    LOGD("Migrating to the beta 3 defaults; rewriting %s", CFG_FILENAME);
  } else if (migrated_latency_mode) {
    LOGD("Migrating latency mode (GH #420); rewriting %s", CFG_FILENAME);
  } else if (migrated_auth_provenance) {
    LOGD("Migrating PSN auth provenance (GH #204); rewriting %s", CFG_FILENAME);
  } else if (migrated_plaintext_tokens) {
    LOGD("Migrating legacy plaintext PSN tokens to encrypted storage; rewriting %s", CFG_FILENAME);
  } else if (migrated_plaintext_host_keys) {
    LOGD("Migrating plain-text console pairing keys to encrypted storage; rewriting %s",
         CFG_FILENAME);
  } else if (migrated_root_settings) {
    LOGD("Recovered settings via root-level fallback and rewriting %s", CFG_FILENAME);
  } else {
    LOGD("Recovered misplaced settings from legacy config layout; rewriting %s", CFG_FILENAME);
  }

  if (!config_serialize(cfg)) {
    LOGE("Failed to persist migrated config to %s; using in-memory settings for this session",
         CFG_FILENAME);
  }
}

static LegacyImportResult legacy_import_result = LEGACY_IMPORT_NOT_RUN;
static size_t legacy_import_bytes = 0;

LegacyImportResult config_legacy_import_result(size_t *bytes_out) {
  if (bytes_out)
    *bytes_out = legacy_import_bytes;
  return legacy_import_result;
}

void config_parse(VitaChiakiConfig *cfg) {
  config_writer_init(CFG_FILENAME);
  /* VitaPlay: on the first launch, copy the official VitaRPS5's settings file (read only) so the
   * consoles, pairing and PSN sign-in carry over. Runs before anything reads CFG_FILENAME and
   * before config_writer_recover_backup(): the import skips itself when a backup exists. */
  legacy_import_result = legacy_import_config(CFG_FILENAME, VITAPLAY_LEGACY_CFG_FILENAME,
                                              config_writer_replace_file, &legacy_import_bytes);
  bool circle_btn_confirm_default = get_circle_btn_confirm_default();
  config_set_defaults(cfg, circle_btn_confirm_default);

  if (access(CFG_FILENAME, F_OK) != 0) {
    /* Fresh install: no legacy tokens exist to migrate, so the provenance
     * marker is current by definition. Set it now so any config_serialize()
     * that later persists this in-memory config (e.g. after first login)
     * writes PSN_AUTH_PROVENANCE_CURRENT instead of the config_set_defaults()
     * placeholder of 0 -- otherwise the next boot's migrate_auth_provenance()
     * would see 0 and wipe the freshly-minted GOOD tokens (GH #204). */
    cfg->psn_auth_provenance = PSN_AUTH_PROVENANCE_CURRENT;
    cfg->latency_mode_migration = LATENCY_MODE_MIGRATION_CURRENT;
    cfg->defaults_rev = VITAPLAY_DEFAULTS_REV_CURRENT;
    goto config_done;
  }

  toml_table_t *parsed = NULL;
  if (!config_parse_file_with_queue_fix(&parsed)) {
    keep_unreadable_config();
    /* Parse failure: cfg still holds only config_set_defaults() values (no
     * tokens were read), so there is nothing pre-fix to migrate. Mark as
     * current for the same reason as the fresh-install branch above. */
    cfg->psn_auth_provenance = PSN_AUTH_PROVENANCE_CURRENT;
    cfg->latency_mode_migration = LATENCY_MODE_MIGRATION_CURRENT;
    cfg->defaults_rev = VITAPLAY_DEFAULTS_REV_CURRENT;
    return;
  }

  if (!config_validate_general_section(parsed)) {
    keep_unreadable_config();
    /* Invalid [general] table: bail before any PSN token fields are parsed.
     * Same rationale as the two early-outs above. */
    cfg->psn_auth_provenance = PSN_AUTH_PROVENANCE_CURRENT;
    cfg->latency_mode_migration = LATENCY_MODE_MIGRATION_CURRENT;
    cfg->defaults_rev = VITAPLAY_DEFAULTS_REV_CURRENT;
    toml_free(parsed);
    return;
  }

  bool migrated_legacy_settings = false;
  bool migrated_root_settings = false;
  bool migrated_plaintext_tokens = false;
  bool migrated_plaintext_host_keys = false;
  bool migrated_auth_provenance = false;
  bool migrated_latency_mode = false;
  bool migrated_defaults = false;
  toml_table_t *settings = toml_table_in(parsed, "settings");

  parse_basic_settings(cfg, settings, &migrated_plaintext_tokens);
  migrate_auth_provenance(cfg, &migrated_auth_provenance);
  parse_resolution_with_migration(cfg, settings, parsed, &migrated_legacy_settings,
                                  &migrated_root_settings);
  parse_fps_with_migration(cfg, settings, parsed, &migrated_legacy_settings,
                           &migrated_root_settings);

  parse_custom_map_slots(cfg, parsed);
  migrate_legacy_custom_map_if_needed(cfg, parsed);
  normalize_controller_map_id(cfg);

  parse_bool_settings_with_migration(cfg, settings, parsed, circle_btn_confirm_default,
                                     &migrated_legacy_settings, &migrated_root_settings);
  parse_latency_mode_with_migration(cfg, settings, parsed, &migrated_legacy_settings,
                                    &migrated_root_settings);
  migrate_latency_mode(cfg, &migrated_latency_mode);
  migrate_beta3_defaults(cfg, &migrated_defaults);
  parse_away_bitrate(cfg, settings);
  parse_background(cfg, settings);
  parse_custom_profile(cfg, settings);
  config_offered_bitrates(cfg);
  parse_theme(cfg, settings);

  // Security: runtime logging overrides are compile-time gated.
  parse_logging_settings(cfg, parsed);

#if defined(VITARPS5_FORCE_LOGGING) && VITARPS5_FORCE_LOGGING
  /* Beta builds: a saved enable_logging = false (written by every build) must not turn logging
   * off, or beta logs would lack the measurement lines. The in-session toggle in ui_settings.c
   * still works for the current session; the next launch forces logging back on. */
  cfg->logging.enabled = true;
#endif

  config_parse_registered_hosts(cfg, parsed, &migrated_plaintext_host_keys);
  config_parse_manual_hosts(cfg, parsed);
  room_icons_parse(&cfg->room_icons, parsed);
  console_book_parse(&cfg->console_book, parsed);
  toml_free(parsed);
  persist_migrated_config_if_needed(cfg, migrated_legacy_settings, migrated_root_settings,
                                    migrated_plaintext_tokens, migrated_plaintext_host_keys,
                                    migrated_auth_provenance, migrated_latency_mode,
                                    migrated_defaults);

config_done:
  LOGD(
      "Config loaded: latency_mode=%s send_actual_start_bitrate=%s "
      "clamp_soft_restart_bitrate=%s submit_on_missing_ref=%s",
      serialize_latency_mode(cfg->latency_mode), cfg->send_actual_start_bitrate ? "true" : "false",
      cfg->clamp_soft_restart_bitrate ? "true" : "false",
      cfg->submit_on_missing_ref ? "true" : "false");
}

const char *config_psn_account_id_in_use(const VitaChiakiConfig *cfg, PsnAccountIdSource *used) {
  if (!cfg) {
    if (used)
      *used = PSN_ACCOUNT_ID_SOURCE_VITA;
    return NULL;
  }
  return psn_account_id_in_use(cfg->psn_account_id_source, cfg->psn_account_id,
                               cfg->psn_account_id_manual, used);
}

/**
 * Formats the whole config file into a malloc'ed buffer; the caller hands it to the config writer.
 * Reads @p cfg, so it runs on the thread that owns the config. On success @p out_data / @p out_len
 * hold the file contents (not NUL-terminated by contract) and the caller owns the buffer.
 */
static bool config_format_file(VitaChiakiConfig *cfg, char **out_data, size_t *out_len) {
  char *data = NULL;
  size_t len = 0;
  FILE *fp = open_memstream(&data, &len);
  if (!fp) {
    LOGE("Failed to format %s in memory", CFG_FILENAME);
    return false;
  }
  fprintf(fp, "[general]\nversion = 1\n");

  // Settings
  fprintf(fp, "[settings]\n");
  fprintf(fp, "auto_discovery = %s\n", cfg->auto_discovery ? "true" : "false");
  fprintf(fp, "resolution = \"%s\"\n", serialize_resolution_preset(cfg->resolution));
  fprintf(fp, "fps = %d\n", cfg->fps);
  if (cfg->psn_account_id) {
    toml_write_string(fp, "psn_account_id", cfg->psn_account_id);
  }
  if (cfg->psn_account_id_manual) {
    toml_write_string(fp, "psn_account_id_manual", cfg->psn_account_id_manual);
  }
  fprintf(fp, "psn_account_id_source = \"%s\"\n",
          cfg->psn_account_id_source == PSN_ACCOUNT_ID_SOURCE_MANUAL
              ? PSN_ACCOUNT_ID_SOURCE_MANUAL_KEY
              : PSN_ACCOUNT_ID_SOURCE_VITA_KEY);

  /*
   * Persist tokens encrypted-at-rest (every build).
   *
   * Only write encrypted keys when a non-empty token is present.  If a field
   * is NULL or empty (e.g. after logout), the corresponding *_enc key is
   * omitted entirely so no stale ciphertext remains on disk.
   *
   * Expiry is non-sensitive and stored in plaintext alongside the tokens so
   * the auth state can be evaluated without decryption.
   */
  /* Partial-persistence note: if access encrypts but refresh fails to encrypt,
   * tokens_persisted is still true and the expiry is written. On next boot the
   * user retains a valid access token but no refresh, so they will re-auth at
   * expiry. This is safe (no broken state, no token leak) but documented here
   * because it is a non-obvious consequence of the per-token encrypt loop. */
  bool tokens_persisted = false;

  if (cfg->psn_oauth_access_token && cfg->psn_oauth_access_token[0] != '\0') {
    char *enc = token_crypto_encrypt(cfg->psn_oauth_access_token, "access");
    if (enc) {
      fprintf(fp, "psn_oauth_access_token_enc = \"%s\"\n", enc);
      free(enc);
      tokens_persisted = true;
    } else {
      CHIAKI_LOGW(&(context.log),
                  "PSN access token encryption failed; token not persisted this session");
    }
  }

  if (cfg->psn_oauth_refresh_token && cfg->psn_oauth_refresh_token[0] != '\0') {
    char *enc = token_crypto_encrypt(cfg->psn_oauth_refresh_token, "refresh");
    if (enc) {
      fprintf(fp, "psn_oauth_refresh_token_enc = \"%s\"\n", enc);
      free(enc);
      tokens_persisted = true;
    } else {
      CHIAKI_LOGW(&(context.log),
                  "PSN refresh token encryption failed; token not persisted this session");
    }
  }

  /* Expiry is persisted only when at least one token was successfully written.
   * A stale expiry with no ciphertext would produce a broken auth state. */
  if (tokens_persisted && cfg->psn_oauth_expires_at_unix > 0) {
    fprintf(fp, "psn_oauth_expires_at_unix = %llu\n",
            (unsigned long long)cfg->psn_oauth_expires_at_unix);
  }
  if (cfg->psn_oauth_device_code_url) {
    toml_write_string(fp, "psn_oauth_device_code_url", cfg->psn_oauth_device_code_url);
  }
  if (cfg->psn_oauth_authorize_url) {
    toml_write_string(fp, "psn_oauth_authorize_url", cfg->psn_oauth_authorize_url);
  }
  if (cfg->psn_oauth_token_url) {
    toml_write_string(fp, "psn_oauth_token_url", cfg->psn_oauth_token_url);
  }
  if (cfg->psn_oauth_client_id) {
    toml_write_string(fp, "psn_oauth_client_id", cfg->psn_oauth_client_id);
  }
  if (cfg->psn_oauth_client_secret) {
    toml_write_string(fp, "psn_oauth_client_secret", cfg->psn_oauth_client_secret);
  }
  if (cfg->psn_oauth_scope) {
    toml_write_string(fp, "psn_oauth_scope", cfg->psn_oauth_scope);
  }
  if (cfg->psn_oauth_redirect_uri) {
    toml_write_string(fp, "psn_oauth_redirect_uri", cfg->psn_oauth_redirect_uri);
  }
  if (cfg->psn_client_duid) {
    toml_write_string(fp, "psn_client_duid", cfg->psn_client_duid);
  }
  /* Unconditional: the migration marker must land on disk even for configs
   * with no PSN tokens/DUID yet, so a fresh install never re-runs the
   * pre-duid token invalidation on a later boot (GH #204). */
  fprintf(fp, "psn_auth_provenance = %d\n", cfg->psn_auth_provenance);
  /* Unconditional for the same reason: without the marker the latency-mode migration (GH #420)
   * would reset the user's choice to Max on every boot. */
  fprintf(fp, "latency_mode_migration = %d\n", cfg->latency_mode_migration);
  fprintf(fp, "controller_map_id = %d\n", cfg->controller_map_id);
  fprintf(fp, "display_mode = %d\n", cfg->display_mode);
  fprintf(fp, "auto_relaunch_pct = %d\n", cfg->auto_relaunch_pct);
  fprintf(fp, "loss_reports = %d\n", cfg->loss_reports);
  /* Unconditional, as the other markers: without it the beta 3 migration would run every boot. */
  fprintf(fp, "defaults_rev = %d\n", cfg->defaults_rev);
  if (cfg->last_session_date > 0) {
    fprintf(fp, "last_session_date = %d\n", cfg->last_session_date);
    fprintf(fp, "last_session_minutes = %d\n", cfg->last_session_minutes);
    fprintf(fp, "last_session_delay_ms = %d\n", cfg->last_session_delay_ms);
    fprintf(fp, "last_session_height = %d\n", cfg->last_session_height);
    fprintf(fp, "last_session_fps = %d\n", cfg->last_session_fps);
  }
  BoolSerializeSpec bool_settings[] = {
      {"circle_btn_confirm", cfg->circle_btn_confirm},
      {"microphone", cfg->microphone},
      {"show_mic_button", cfg->show_mic_button},
      {"motion_deadband", cfg->motion_deadband},
      {"show_latency", cfg->show_latency},
      {"stats_light", cfg->stats_light},
      {"show_network_indicator", cfg->show_network_indicator},
      {"show_stream_exit_hint", cfg->show_stream_exit_hint},
      {"stretch_video", cfg->stretch_video},
      {"send_actual_start_bitrate", cfg->send_actual_start_bitrate},
      {"clamp_soft_restart_bitrate", cfg->clamp_soft_restart_bitrate},
      {"submit_on_missing_ref", cfg->submit_on_missing_ref},
      {"long_decode_queue", cfg->long_decode_queue},
      {"spaced_decoder_calls", cfg->spaced_decoder_calls},
      {"two_step_decoder", cfg->two_step_decoder},
      {"auto_relaunch", cfg->auto_relaunch},
      {"frame_records", cfg->frame_records},
      {"heartbeat_reply", cfg->heartbeat_reply},
      {"smooth_catchup", cfg->smooth_catchup},
      {"faster_input", cfg->faster_input},
      {"late_packet_wait", cfg->late_packet_wait},
      {"extend_damage_reports", cfg->extend_damage_reports},
      {"smooth_late_draw", cfg->smooth_late_draw},
      {"decoder_catchup", cfg->decoder_catchup},
      {"fast_connect", cfg->fast_connect},
      {"resend_inputs", cfg->resend_inputs},
      {"skip_repeats", cfg->skip_repeats},
      {"console_keyboard", cfg->console_keyboard},
      {"plain_picture", cfg->plain_picture},
      {"light_receive", cfg->light_receive},
      {"fast_display", cfg->fast_display},
      {"short_draw_margin", cfg->short_draw_margin},
      {"auto_draw_margin", cfg->auto_draw_margin},
      {"direct_display", cfg->direct_display},
      {"picture_thread", cfg->picture_thread},
      {"low_delay_decoder", cfg->low_delay_decoder},
      {"exact_loss_count", cfg->exact_loss_count},
      {"quiet_heartbeat", cfg->quiet_heartbeat},
      {"patient_key_request", cfg->patient_key_request},
      {"early_damage_report", cfg->early_damage_report},
      {"damage_report_only", cfg->damage_report_only},
      {"fast_message_resend", cfg->fast_message_resend},
      {"late_guard", cfg->late_guard},
      {"keep_pieces", cfg->keep_pieces},
      {"sound_reserve", cfg->sound_reserve},
      {"known_network", cfg->known_network},
      {"bitrate_25", cfg->bitrate_25},
      {"foretold_decode", cfg->foretold_decode},
      {"light_wait", cfg->light_wait},
      {"paced_input", cfg->paced_input},
      {"light_statistics", cfg->light_statistics},
      {"picture_watch", cfg->picture_watch},
      {"wifi_bitrates", cfg->wifi_bitrates},
      {"connect_at_launch", cfg->connect_at_launch},
      {"show_button_hints", cfg->show_button_hints},
      {"background_animation", cfg->background_animation},
      {"ui_sounds", cfg->ui_sounds},
      {"psn_remoteplay_enabled", cfg->psn_remoteplay_enabled},
      {"enable_logging", cfg->logging.enabled},
  };
  serialize_bool_settings(fp, bool_settings, sizeof(bool_settings) / sizeof(bool_settings[0]));
  fprintf(fp, "latency_mode = \"%s\"\n", serialize_latency_mode(cfg->latency_mode));
  fprintf(fp, "away_bitrate = \"%s\"\n", serialize_away_bitrate(cfg->away_bitrate));
  {
    const StreamProfileValues *v = &cfg->custom_profile;
    if (cfg->custom_profile_set)
      fprintf(fp, "custom_profile = \"%d,%d,%d,%d,%d\"\n", v->resolution, v->fps, v->home_bitrate,
              v->away_bitrate, v->display_mode);
    const uint8_t *m = cfg->last_console_mac;
    if (m[0] | m[1] | m[2] | m[3] | m[4] | m[5])
      fprintf(fp, "last_console = \"%02x%02x%02x%02x%02x%02x\"\n", m[0], m[1], m[2], m[3], m[4],
              m[5]);
    if (cfg->speed)
      fprintf(fp, "speed = %d\n", cfg->speed);
    if (cfg->auto_test)
      fprintf(fp, "auto_test = %d\n", cfg->auto_test);
    if (cfg->console_trial)
      fprintf(fp, "ps5_request = %d\n", cfg->console_trial);
    if (cfg->stick_dead_zone)
      fprintf(fp, "stick_dead_zone = %d\n", cfg->stick_dead_zone);
    if (cfg->sound_volume != 100)
      fprintf(fp, "sound_volume = %d\n", cfg->sound_volume);
    char table[WIFI_BITRATES_TEXT];
    if (wifi_bitrates_format(&cfg->wifi_bitrate_table, table, sizeof(table)))
      fprintf(fp, "wifi_bitrate_table = \"%s\"\n", table);
    if (cfg->log_game[0])
      toml_write_string(fp, "log_game", cfg->log_game);
    if (cfg->update_checked_day > 0)
      fprintf(fp, "update_checked_day = %d\n", cfg->update_checked_day);
    if (cfg->update_seen[0])
      toml_write_string(fp, "update_seen", cfg->update_seen);
  }
  fprintf(fp, "background_scene = \"%s\"\n", serialize_background_scene(cfg->background));
  fprintf(fp, "theme = %d\n", (int)cfg->theme);

  // Save 3 custom map slots
  for (int slot = 0; slot < 3; slot++) {
    fprintf(fp, "\n[controller_custom_map_%d]\n", slot + 1);
    fprintf(fp, "valid = %s\n", cfg->custom_maps_valid[slot] ? "true" : "false");
    fprintf(fp, "in_l2 = %d\n", cfg->custom_maps[slot].in_l2);
    fprintf(fp, "in_r2 = %d\n", cfg->custom_maps[slot].in_r2);
    for (int i = 0; i < VITAKI_CTRL_IN_COUNT; i++) {
      fprintf(fp, "slot_%d = %d\n", i, cfg->custom_maps[slot].in_out_btn[i]);
    }
  }
  // Only serialize [logging] section in testing/debug builds where runtime config is allowed
#if defined(VITARPS5_ALLOW_RUNTIME_LOGGING_CONFIG) && VITARPS5_ALLOW_RUNTIME_LOGGING_CONFIG
  fprintf(fp, "\n[logging]\n");
  fprintf(fp, "enabled = %s\n", cfg->logging.enabled ? "true" : "false");
  fprintf(fp, "force_error_logging = %s\n", cfg->logging.force_error_logging ? "true" : "false");
  fprintf(fp, "profile = \"%s\"\n", vita_logging_profile_to_string(cfg->logging.profile));
  toml_write_string(fp, "path", cfg->logging.path);
  // SCE libc used on Vita ignores %zu, so cast explicitly for portability.
  fprintf(fp, "queue_depth = %lu\n", (unsigned long)cfg->logging.queue_depth);
#endif

  config_serialize_manual_hosts(fp, cfg);
  const bool hosts_ok = config_serialize_registered_hosts(fp, cfg);
  room_icons_serialize(fp, &cfg->room_icons);
  console_book_serialize(fp, &cfg->console_book);
  const bool format_ok = hosts_ok && (ferror(fp) == 0);
  /* fclose() finalizes data/len for a memory stream, so it is needed even after an error. */
  if (fclose(fp) != 0 || !format_ok) {
    LOGE("Failed to format %s in memory", CFG_FILENAME);
    free(data);
    return false;
  }
  *out_data = data;
  *out_len = len;
  return true;
}

/** Formats and hands the file to the config writer; @p wait is documented in config_writer.h. */
static bool config_save(VitaChiakiConfig *cfg, bool wait) {
  const uint64_t start_us = UI_WORK_START();
  char *data = NULL;
  size_t len = 0;
  bool ok = config_format_file(cfg, &data, &len);
  if (ok) {
#if VITARPS5_DEBUG_TOOLS
    const uint64_t format_us = ui_draw_stats_now_us() - start_us;
#else
    const uint64_t format_us = 0;
#endif
    ok = config_writer_submit(data, len, format_us, wait);
  }
  UI_WORK_NOTE("config_save", start_us);
  return ok;
}

bool config_serialize(VitaChiakiConfig *cfg) {
  return config_save(cfg, true);
}

void config_serialize_async(VitaChiakiConfig *cfg) {
  (void)config_save(cfg, false);
}
