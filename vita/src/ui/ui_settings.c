/**
 * @file ui_settings.c
 * @brief VitaPlay Settings (beta 3 redesign, see ui_settings.h)
 *
 * Rows are data: SettingDef says what a row is called, what kind it is, what it does, how to read
 * its value and how to change it. A tab is a table of rows. Adding a setting means adding a row
 * to its tab's table (and, if it has a side effect, the function that applies it). The page draws
 * in Home's content (tabs, a list of 48 px rows, the focused row's card); a choice opens the value
 * picker, a sheet on the right; the quick settings sheet reuses five rows of these tables.
 */

#include "ui/ui_settings.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include <psp2/net/netctl.h>

#include "context.h"
#include "console_trial.h"
#include "test_options.h"
#include "vita_clocks.h"
#include "host.h"
#include "host_route.h"
#include "latency_policy.h"
#include "logging.h"
#include "psn_auth.h"
#include "psn_background_refresh.h"
#include "psn_remote.h"
#include "video.h"
#include "ui/ui_chrome_layout.h"
#include "ui/ui_console_cards.h"
#include "ui/ui_constants.h"
#include "ui/ui_controller_diagram.h"
#include "ui/ui_controller_page.h"
#include "ui/ui_kit.h"
#include "ui/ui_log_share.h"
#include "ui/ui_profile_account.h"
#include "ui/ui_profile_login.h"
#include "ui/ui_qr_panel.h"
#include "ui/ui_hint_row.h"
#include "ui/ui_home.h"
#include "ui/ui_input.h"
#include "ui/ui_keyboard.h"
#include "ui/ui_internal.h"
#include "ui/ui_graphics.h"
#include "ui/ui_shapes.h"
#include "ui/ui_sound.h"
#include "ui/ui_scroll_indicator.h"
#include "ui/ui_settings_actions.h"
#include "ui/ui_text.h"
#include "ui/ui_text_wrap.h"
#include "ui/ui_toast.h"
#include "ui/ui_theme.h"
#include "ui/ui_top_bar.h"
#include "ui/ui_update.h"
#include "ui/ui_value_labels.h"

/* ============================================================================
 * Row definitions
 * ============================================================================ */

/**
 * One setting. A toggle fills @is_on, a choice fills @value_text. @change applies one step
 * (+1 forward, -1 back; a toggle ignores the way), saves the config and runs the side effect.
 * A choice may be locked by a rule: while @is_locked says so, the row shows @lock_tag and
 * @lock_description, nothing changes it, and @value_text gives the value that is in force.
 * A row with @is_disabled that returns true is drawn dimmed, keeps its value and cannot be
 * changed; its description is then @disabled_description.
 */
/** What a row is (beta 3: was ui_setting_list.h's, the old XMB pane). */
typedef enum ui_setting_kind_t {
  UI_SETTING_TOGGLE = 0,
  UI_SETTING_CHOICE,
  UI_SETTING_INFO,   /* a value; takes the focus and does nothing else */
  UI_SETTING_ACTION, /* runs something, or opens a screen */
} UiSettingKind;

/* VitaPlay redesign: a choice row opens a picker of all its values (SPEC "Settings pages"). The
 * picker reads the current value, each value's label, an optional line of detail and an optional
 * tag, and sets value i by calling the row's change() with the step from the current value. */
typedef enum { TAG_NONE = 0, TAG_RECOMMENDED, TAG_NOT_RECOMMENDED } PickerTag;

typedef struct setting_picker_t {
  int count;
  int (*current)(void);
  const char *(*label)(int i);
  const char *const *details; /* count entries or NULL */
  const PickerTag *tags;      /* count entries or NULL */
  const char *note;           /* when it applies, under the picker's title */
  int (*count_now)(void);     /* when the number of values changes, instead of count */
} SettingPicker;

/** What the row's card shows besides its title and description (beta 3). */
typedef enum {
  SIDE_TEXT = 0,   /* the title, the description and the tip */
  SIDE_BITRATE,    /* also the bitrate now and at home */
  SIDE_PSN,        /* the phone sign-in while it runs, else the account's state */
  SIDE_CONTROLLER, /* the controller drawing and the layout's main buttons */
} SideKind;

typedef struct setting_def_t {
  const char *label;
  UiSettingKind kind;
  const char *description;
  bool (*is_on)(void);
  const char *(*value_text)(void);
  void (*change)(int step);
  bool (*is_locked)(void);
  const char *lock_tag;
  const char *lock_description;
  bool (*is_disabled)(void);
  const char *disabled_description;
  const SettingPicker *picker;
  /* Beta 3 */
  const char *(*description_text)(void); /* NULL: @description */
  bool (*visible)(void);                 /* NULL: always shown */
  void (*run)(void);                     /* an action row */
  UIScreenType (*open)(void);            /* an action row that opens a screen */
  const char *hint;                      /* an action's Confirm hint */
  const char *tip;                       /* the card's last lines, or NULL */
  bool confirm_twice;                    /* an action that runs on a second press */
  SideKind side;
} SettingDef;

typedef struct setting_group_t {
  const SettingDef *rows;
  int count;
} SettingGroup;

static int picker_count(const SettingPicker *picker) {
  return picker->count_now ? picker->count_now() : picker->count;
}

/** Index @current moved by @step inside 0..@count-1, wrapping both ways. */
static int wrap_index(int current, int step, int count) {
  return (current + step + count) % count;
}

/* Stream (VitaPlay 0.1.30: the picture settings, under one profile) */

/* The player changed one of the five settings a profile holds: these values become Custom's. */
static void keep_custom_profile(void) {
  const StreamProfileValues now = config_profile_values(&context.config);
  if (stream_profile_of(&now) == STREAM_PROFILE_CUSTOM) {
    context.config.custom_profile = now;
    context.config.custom_profile_set = true;
  }
  ui_settings_persist_config();
}

static int profile_current(void) {
  const StreamProfileValues now = config_profile_values(&context.config);
  return (int)stream_profile_of(&now);
}

static const char *profile_label(int i) {
  return stream_profile_label((StreamProfile)i);
}

static const char *profile_text(void) {
  return profile_label(profile_current());
}

/* A profile sets its five values; Custom brings the player's own back (as they are now when there
 * are none yet). */
static void profile_change(int step) {
  const int next = (profile_current() + step + STREAM_PROFILE_COUNT) % STREAM_PROFILE_COUNT;
  if (next == STREAM_PROFILE_CUSTOM) {
    if (context.config.custom_profile_set)
      config_apply_profile_values(&context.config, &context.config.custom_profile);
  } else {
    const StreamProfileValues values = stream_profile_values((StreamProfile)next);
    config_apply_profile_values(&context.config, &values);
  }
  LOGD("SETTINGS/PROFILE %s", profile_text());
  ui_settings_persist_config();
}

static const char FPS_LOCK_TAG[] = "1080p limit";
static const char TOAST_FPS_LIMITED[] = "Frame rate set to 30 fps (1080p limit)";

/* VitaPlay 0.1.35: at 333 MHz with graphics at 111 the decoder takes 16 to 17.5 ms for a 720p
 * picture, more than a refresh: each one comes a refresh late (29/12/2026). */
static void warn_720p_speed(void) {
  if (context.config.speed == VITA_SPEED_LOW &&
      context.config.resolution == CHIAKI_VIDEO_RESOLUTION_PRESET_720p)
    ui_toast_show("720p is too slow at 333 MHz: raise Speed in Test options", UI_TOAST_PLAIN);
}

static const char *quality_text(void) {
  return ui_label_resolution(context.config.resolution);
}

static void quality_change(int step) {
  context.config.resolution = ui_settings_next_resolution(context.config.resolution, step);
  keep_custom_profile();
  /* The stored FPS Target is left alone (it applies again below 1080p); say that the stream will
   * not use it, once, when the user lands on the preset that overrides it. */
  if (host_resolution_forces_30fps(context.config.resolution) &&
      context.config.fps == CHIAKI_VIDEO_FPS_PRESET_60) {
    ui_toast_show(TOAST_FPS_LIMITED, UI_TOAST_LOCK);
  }
  warn_720p_speed();
}

static const char *latency_text(void) {
  return ui_label_latency_mode(context.config.latency_mode);
}

/* The bitrates offered, lowest first: 25 Mbit/s has its switch in Test options. */
static VitaChiakiLatencyMode rate_step(int i) {
  VitaChiakiLatencyMode steps[LATENCY_POLICY_STEPS_MAX];
  const int count = latency_policy_steps(context.config.bitrate_25, steps);
  return steps[i >= 0 && i < count ? i : 0];
}

static int rate_count(void) {
  VitaChiakiLatencyMode steps[LATENCY_POLICY_STEPS_MAX];
  return latency_policy_steps(context.config.bitrate_25, steps);
}

static int latency_current(void) {
  return latency_policy_index(context.config.latency_mode, context.config.bitrate_25);
}

static void latency_change(int step) {
  context.config.latency_mode = rate_step(wrap_index(latency_current(), step, rate_count()));
  keep_custom_profile();
}

static const char *away_text(void) {
  return ui_label_away_bitrate(context.config.away_bitrate, context.config.latency_mode);
}

/* Auto, then every step from the lowest: index 0 is Auto (VITA_AWAY_BITRATE_AUTO). */
static int away_count(void) {
  return rate_count() + 1;
}

static int away_step(int i) {
  return i <= 0 ? VITA_AWAY_BITRATE_AUTO : (int)rate_step(i - 1);
}

static int away_current(void) {
  if (context.config.away_bitrate == VITA_AWAY_BITRATE_AUTO)
    return 0;
  return 1 + latency_policy_index((VitaChiakiLatencyMode)context.config.away_bitrate,
                                  context.config.bitrate_25);
}

static void away_change(int step) {
  context.config.away_bitrate = away_step(wrap_index(away_current(), step, away_count()));
  keep_custom_profile();
}

/** FPS Target is locked while the chosen resolution streams at 30 fps whatever it says. */
static bool fps_is_locked(void) {
  return host_resolution_forces_30fps(context.config.resolution);
}

static const char *fps_text(void) {
  return ui_label_fps(fps_is_locked() ? CHIAKI_VIDEO_FPS_PRESET_30 : context.config.fps);
}

static void fps_change(int step) {
  (void)step; /* two values: one step either way leads to the other */
  context.config.fps = context.config.fps == CHIAKI_VIDEO_FPS_PRESET_30
                           ? CHIAKI_VIDEO_FPS_PRESET_60
                           : CHIAKI_VIDEO_FPS_PRESET_30;
  keep_custom_profile();
}

static bool fill_screen_is_on(void) {
  return context.config.stretch_video;
}

static void fill_screen_change(int step) {
  (void)step;
  context.config.stretch_video = !context.config.stretch_video;
  ui_settings_persist_config();
}

/* Pickers of the Stream rows */
static const char NOTE_NEXT_STREAM[] = "Applies to the next stream";
static const char NOTE_AT_ONCE[] = "Applies at once";

static const char *const PROFILE_DETAILS[STREAM_PROFILE_COUNT] = {
    "Every picture, one per refresh", "The newest picture at once", "Lower bitrate, fewer freezes",
    "Your own settings"};
static const PickerTag PROFILE_TAGS[STREAM_PROFILE_COUNT] = {TAG_RECOMMENDED};
static const SettingPicker PROFILE_PICKER = {STREAM_PROFILE_COUNT, profile_current,
                                             profile_label,        PROFILE_DETAILS,
                                             PROFILE_TAGS,         NOTE_NEXT_STREAM};

static const ChiakiVideoResolutionPreset QUALITY_STEPS[] = {
    CHIAKI_VIDEO_RESOLUTION_PRESET_360p, CHIAKI_VIDEO_RESOLUTION_PRESET_540p,
    CHIAKI_VIDEO_RESOLUTION_PRESET_720p, CHIAKI_VIDEO_RESOLUTION_PRESET_1080p};
static int quality_current(void) {
  for (int i = 0; i < 4; i++)
    if (QUALITY_STEPS[i] == context.config.resolution)
      return i;
  return 1;
}
static const char *quality_label(int i) {
  return ui_label_resolution(QUALITY_STEPS[i]);
}
static const char *const QUALITY_DETAILS[] = {"Lowest bandwidth", "The Vita's own resolution",
                                              "Shrunk to fit, slower", "30 fps only"};
static const PickerTag QUALITY_TAGS[] = {TAG_NONE, TAG_RECOMMENDED, TAG_NOT_RECOMMENDED,
                                         TAG_NOT_RECOMMENDED};
static const SettingPicker QUALITY_PICKER = {
    4, quality_current, quality_label, QUALITY_DETAILS, QUALITY_TAGS, NOTE_NEXT_STREAM};

static const char *latency_label(int i) {
  return ui_label_latency_mode(rate_step(i));
}
/* In the order of latency_policy_steps(). */
static const char *const LATENCY_DETAILS[LATENCY_POLICY_STEPS_MAX] = {
    "Very weak Wi-Fi, far from the box",
    "A phone's connection, a weak Wi-Fi",
    "The usual choice",
    "Good Wi-Fi",
    "Very good Wi-Fi",
    "Fast 60 fps games, beside the box",
    "On trial: the PS5 may not accept it"};
static const SettingPicker LATENCY_PICKER = {
    LATENCY_POLICY_STEPS_MAX, latency_current,        latency_label, LATENCY_DETAILS, NULL,
    NOTE_NEXT_STREAM,         .count_now = rate_count};

static const char *away_label(int i) {
  return ui_label_away_bitrate(away_step(i), context.config.latency_mode);
}
static const char *const AWAY_DETAILS[LATENCY_POLICY_STEPS_MAX + 1] = {
    "Three quarters of Bitrate at home",
    "Very weak connection",
    "A phone's connection, a weak Wi-Fi",
    "The usual choice",
    "Good connection",
    "Very good connection",
    "Fast 60 fps games",
    "On trial: the PS5 may not accept it"};
static const PickerTag AWAY_TAGS[LATENCY_POLICY_STEPS_MAX + 1] = {TAG_RECOMMENDED};
static const SettingPicker AWAY_PICKER = {
    LATENCY_POLICY_STEPS_MAX + 1,     away_current,           away_label, AWAY_DETAILS, AWAY_TAGS,
    "When playing over the Internet", .count_now = away_count};

static int fps_current(void) {
  return context.config.fps == CHIAKI_VIDEO_FPS_PRESET_30 ? 0 : 1;
}
static const char *fps_label(int i) {
  return ui_label_fps(i == 0 ? CHIAKI_VIDEO_FPS_PRESET_30 : CHIAKI_VIDEO_FPS_PRESET_60);
}
static const char *const FPS_DETAILS[] = {"Half the pictures", "Smooth, as the console sends it"};
static const SettingPicker FPS_PICKER = {2,           fps_current, fps_label,
                                         FPS_DETAILS, NULL,        NOTE_NEXT_STREAM};

/* Network */

static bool auto_discovery_is_on(void) {
  return context.config.auto_discovery;
}

/* Read at startup only (SPEC 3.6): saving is all there is to do. */
static void auto_discovery_change(int step) {
  (void)step;
  context.config.auto_discovery = !context.config.auto_discovery;
  ui_settings_persist_config();
}

static bool psn_internet_is_on(void) {
  return context.config.psn_remoteplay_enabled;
}

static void psn_internet_change(int step) {
  (void)step;
  context.config.psn_remoteplay_enabled = !context.config.psn_remoteplay_enabled;
  ui_settings_persist_config();
}

/* Display */

/* 0.1.27: Statistics is Off, Light (pictures shown, the delay on the Vita, the bitrate) or Full. */
static int stats_current(void) {
  return vita_stats_view(&context.config);
}

static const char *stats_text(void) {
  return ui_label_stats(stats_current());
}

static void stats_change(int step) {
  vita_stats_view_set(&context.config, wrap_index(stats_current(), step, VITA_STATS_VIEW_COUNT));
  ui_settings_persist_config();
}

static bool network_alerts_is_on(void) {
  return context.config.show_network_indicator;
}

static void network_alerts_change(int step) {
  (void)step;
  context.config.show_network_indicator = !context.config.show_network_indicator;
  ui_settings_persist_config();
}

static bool exit_hint_is_on(void) {
  return context.config.show_stream_exit_hint;
}

static void exit_hint_change(int step) {
  (void)step;
  context.config.show_stream_exit_hint = !context.config.show_stream_exit_hint;
  ui_settings_persist_config();
}

static bool button_hints_is_on(void) {
  return context.config.show_button_hints;
}

static void button_hints_change(int step) {
  (void)step;
  context.config.show_button_hints = !context.config.show_button_hints;
  ui_settings_persist_config();
}

static const char *theme_text(void) {
  return ui_label_theme(context.config.theme);
}

/* The background and the zone grid read the theme every frame, so storing it applies it. */
static void theme_change(int step) {
  context.config.theme =
      (VitaChiakiTheme)wrap_index((int)context.config.theme, step, VITA_THEME_COUNT);
  ui_settings_persist_config();
}

static const char *background_text(void) {
  return ui_label_background(context.config.background);
}

/* The renderer reads the choice every frame, so storing it applies it. */
static void background_change(int step) {
  context.config.background =
      (VitaChiakiBackground)wrap_index((int)context.config.background, step, VITA_BACKGROUND_COUNT);
  ui_settings_persist_config();
}

static const char *display_mode_text(void) {
  return ui_label_display_mode(context.config.display_mode);
}

/* VitaPlay beta 1: the UI thread reads the mode on every stream pass, so storing it applies it. */
static void display_mode_change(int step) {
  context.config.display_mode =
      wrap_index(context.config.display_mode, step, VITA_DISPLAY_MODE_COUNT);
  keep_custom_profile();
}

static int display_mode_current(void) {
  return context.config.display_mode;
}
static const char *display_mode_label(int i) {
  return ui_label_display_mode(i);
}
static const char *const DISPLAY_MODE_DETAILS[VITA_DISPLAY_MODE_COUNT] = {
    [VITA_DISPLAY_MODE_CURRENT] = "As the original app did",
    [VITA_DISPLAY_MODE_SMOOTH] = "Every picture, one per refresh",
    [VITA_DISPLAY_MODE_LOWEST] = "The newest picture at once",
};
static const PickerTag DISPLAY_MODE_TAGS[VITA_DISPLAY_MODE_COUNT] = {[VITA_DISPLAY_MODE_SMOOTH] =
                                                                         TAG_RECOMMENDED};
static const SettingPicker DISPLAY_MODE_PICKER = {VITA_DISPLAY_MODE_COUNT, display_mode_current,
                                                  display_mode_label,      DISPLAY_MODE_DETAILS,
                                                  DISPLAY_MODE_TAGS,       NOTE_AT_ONCE};

/* Appearance */

static bool animation_is_on(void) {
  return context.config.background_animation;
}

static void animation_change(int step) {
  (void)step;
  context.config.background_animation = !context.config.background_animation;
  ui_settings_persist_config();
}

static int background_current(void) {
  return (int)context.config.background;
}
static const char *background_label(int i) {
  return ui_label_background((VitaChiakiBackground)i);
}
static const char *const BACKGROUND_DETAILS[VITA_BACKGROUND_COUNT] = {
    [VITA_BACKGROUND_LUMIERE] = "A thread of light on near-black",
    [VITA_BACKGROUND_LEGACY] = "The waves of VitaRPS5",
};
static const SettingPicker BACKGROUND_PICKER = {
    VITA_BACKGROUND_COUNT, background_current, background_label, BACKGROUND_DETAILS, NULL,
    NOTE_AT_ONCE};

static int theme_current(void) {
  return (int)context.config.theme;
}
static const char *theme_label(int i) {
  return ui_label_theme((VitaChiakiTheme)i);
}
static const SettingPicker THEME_PICKER = {VITA_THEME_COUNT, theme_current, theme_label, NULL, NULL,
                                           NOTE_AT_ONCE};

static bool ui_sounds_is_on(void) {
  return context.config.ui_sounds;
}

static void ui_sounds_change(int step) {
  (void)step;
  context.config.ui_sounds = !context.config.ui_sounds;
  ui_settings_persist_config();
  ui_sound_play(UI_SOUND_OPEN); /* the first one tells it is on */
}

/* Controls */

static bool circle_confirm_is_on(void) {
  return context.config.circle_btn_confirm;
}

static void circle_confirm_change(int step) {
  (void)step;
  context.config.circle_btn_confirm = !context.config.circle_btn_confirm;
  ui_settings_persist_config();
  ui_settings_apply_circle_confirm();
}

/* VitaPlay 0.1.37 */
static const char *const DEAD_ZONE_LABELS[] = {"Off", "5 %", "10 %", "15 %"};
static const char *const DEAD_ZONE_DETAILS[] = {"Every movement is sent", "A stick a little loose",
                                                "A stick that drifts", "A stick that drifts a lot"};
#define DEAD_ZONE_COUNT (STICK_DEAD_ZONE_MAX / STICK_DEAD_ZONE_STEP + 1)
static int dead_zone_current(void) {
  return context.config.stick_dead_zone / STICK_DEAD_ZONE_STEP;
}
static const char *dead_zone_label(int i) {
  return DEAD_ZONE_LABELS[i];
}
static const char *dead_zone_text(void) {
  return DEAD_ZONE_LABELS[dead_zone_current()];
}
static void dead_zone_change(int step) {
  context.config.stick_dead_zone =
      wrap_index(dead_zone_current(), step, DEAD_ZONE_COUNT) * STICK_DEAD_ZONE_STEP;
  ui_settings_persist_config();
}
static const SettingPicker DEAD_ZONE_PICKER = {
    DEAD_ZONE_COUNT, dead_zone_current, dead_zone_label, DEAD_ZONE_DETAILS, NULL, NOTE_AT_ONCE};

static const char *const VOLUME_LABELS[] = {"100 %", "125 %", "150 %"};
static const char *const VOLUME_DETAILS[] = {"The console's own", "A little louder", "Louder"};
static int volume_current(void) {
  return (context.config.sound_volume - 100) / 25;
}
static const char *volume_label(int i) {
  return VOLUME_LABELS[i];
}
static const char *volume_text(void) {
  return VOLUME_LABELS[volume_current()];
}
static void volume_change(int step) {
  context.config.sound_volume = 100 + 25 * wrap_index(volume_current(), step, 3);
  ui_settings_persist_config();
}
static const SettingPicker VOLUME_PICKER = {3,    volume_current, volume_label, VOLUME_DETAILS,
                                            NULL, NOTE_AT_ONCE};

static bool wifi_bitrates_is_on(void) {
  return context.config.wifi_bitrates;
}
static void wifi_bitrates_change(int step) {
  (void)step;
  VitaChiakiConfig *cfg = &context.config;
  cfg->wifi_bitrates = !cfg->wifi_bitrates;
  if (cfg->wifi_bitrates)
    wifi_bitrates_begin(&cfg->wifi_bitrate_table, host_route_network(), (int)cfg->latency_mode,
                        cfg->away_bitrate);
  ui_settings_persist_config();
}

void ui_settings_wifi_bitrates_tick(void) {
  VitaChiakiConfig *cfg = &context.config;
  if (!cfg->wifi_bitrates)
    return;
  int home = (int)cfg->latency_mode, away = cfg->away_bitrate;
  switch (wifi_bitrates_step(&cfg->wifi_bitrate_table, host_route_network(), &home, &away)) {
    case WIFI_BITRATE_KEPT:
      ui_settings_persist_config();
      break;
    case WIFI_BITRATE_BROUGHT: {
      cfg->latency_mode = (VitaChiakiLatencyMode)home;
      cfg->away_bitrate = away;
      config_offered_bitrates(cfg);
      keep_custom_profile();
      char text[64];
      snprintf(text, sizeof(text), "Bitrates of this Wi-Fi: %s at home",
               ui_label_latency_mode(cfg->latency_mode));
      ui_toast_show(text, UI_TOAST_PLAIN);
      break;
    }
    case WIFI_BITRATE_SAME:
    default:
      break;
  }
}

static bool motion_deadband_is_on(void) {
  return context.config.motion_deadband;
}

static void motion_deadband_change(int step) {
  (void)step;
  context.config.motion_deadband = !context.config.motion_deadband;
  ui_settings_persist_config();
}

static bool microphone_is_on(void) {
  return context.config.microphone;
}

static void microphone_change(int step) {
  (void)step;
  context.config.microphone = !context.config.microphone;
  ui_settings_persist_config();
}

static bool mic_button_is_on(void) {
  return context.config.show_mic_button;
}

static void mic_button_change(int step) {
  (void)step;
  context.config.show_mic_button = !context.config.show_mic_button;
  ui_settings_persist_config();
}

/** The button row has no effect while the microphone is off, so it is locked then. */
static bool mic_button_is_disabled(void) {
  return !context.config.microphone;
}

/* Advanced */

static bool clamp_restart_is_on(void) {
  return context.config.clamp_soft_restart_bitrate;
}

static void clamp_restart_change(int step) {
  (void)step;
  context.config.clamp_soft_restart_bitrate = !context.config.clamp_soft_restart_bitrate;
  ui_settings_persist_config();
}

static bool motion_during_loss_is_on(void) {
  return context.config.submit_on_missing_ref;
}

static void motion_during_loss_change(int step) {
  (void)step;
  context.config.submit_on_missing_ref = !context.config.submit_on_missing_ref;
  ui_settings_persist_config();
}

static bool logging_is_on(void) {
  return context.config.logging.enabled;
}

static void logging_change(int step) {
  (void)step;
  context.config.logging.enabled = !context.config.logging.enabled;
  ui_settings_persist_config();
  vita_log_update_enabled(context.config.logging.enabled);
  context.log.level_mask = vita_logging_profile_mask(
      context.config.logging.enabled ? VITA_LOG_PROFILE_FULL : VITA_LOG_PROFILE_ERRORS);
}

/* VitaPlay beta 1 */

static bool long_queue_is_on(void) {
  return context.config.long_decode_queue;
}

static void long_queue_change(int step) {
  (void)step;
  context.config.long_decode_queue = !context.config.long_decode_queue;
  ui_settings_persist_config();
}

static bool spaced_calls_is_on(void) {
  return context.config.spaced_decoder_calls;
}

static void spaced_calls_change(int step) {
  (void)step;
  context.config.spaced_decoder_calls = !context.config.spaced_decoder_calls;
  ui_settings_persist_config();
}

static bool two_step_is_on(void) {
  return context.config.two_step_decoder;
}

static void two_step_change(int step) {
  (void)step;
  context.config.two_step_decoder = !context.config.two_step_decoder;
  ui_settings_persist_config();
}

static bool auto_relaunch_is_on(void) {
  return context.config.auto_relaunch;
}

static void auto_relaunch_change(int step) {
  (void)step;
  context.config.auto_relaunch = !context.config.auto_relaunch;
  ui_settings_persist_config();
}

/* VitaPlay beta 2 (docs/design/streaming.md, section 12). The live ones go to the running
 * session at once; outside a stream the next stream start copies them. */

static bool heartbeat_reply_is_on(void) {
  return context.config.heartbeat_reply;
}

static void heartbeat_reply_change(int step) {
  (void)step;
  context.config.heartbeat_reply = !context.config.heartbeat_reply;
  host_apply_live_tests();
  ui_settings_persist_config();
}

static bool smooth_catchup_is_on(void) {
  return context.config.smooth_catchup;
}

static void smooth_catchup_change(int step) {
  (void)step;
  context.config.smooth_catchup = !context.config.smooth_catchup;
  ui_settings_persist_config();
}

static bool faster_input_is_on(void) {
  return context.config.faster_input;
}

static void faster_input_change(int step) {
  (void)step;
  context.config.faster_input = !context.config.faster_input;
  host_apply_live_tests();
  ui_settings_persist_config();
}

/* VitaPlay 0.1.28 (docs/design/streaming.md 15, psn.md): the six new switches, off by default.
 * The live ones go to the running session; the others are read by the UI and decode threads. */
static bool late_packet_wait_is_on(void) {
  return context.config.late_packet_wait;
}

static void late_packet_wait_change(int step) {
  (void)step;
  context.config.late_packet_wait = !context.config.late_packet_wait;
  host_apply_live_tests();
  ui_settings_persist_config();
}

/* Off, after 0.5 s, and after 0.2 s (VitaPlay 0.1.33, 19.8). */
static const char *const DAMAGE_LABELS[] = {"Off", "After 0.5 s", "After 0.2 s"};
static const char *const DAMAGE_DETAILS[] = {"Told once", "Told again half a second later",
                                             "Told again sooner"};
static int damage_reports_current(void) {
  if (!context.config.extend_damage_reports)
    return 0;
  return context.config.early_damage_report ? 2 : 1;
}
static const char *damage_reports_label(int i) {
  return DAMAGE_LABELS[i];
}
static const char *damage_reports_text(void) {
  return DAMAGE_LABELS[damage_reports_current()];
}
static void damage_reports_change(int step) {
  const int next = wrap_index(damage_reports_current(), step, 3);
  context.config.extend_damage_reports = next > 0;
  context.config.early_damage_report = next == 2;
  host_apply_live_tests();
  ui_settings_persist_config();
}
static const SettingPicker DAMAGE_REPORTS_PICKER = {
    3, damage_reports_current, damage_reports_label, DAMAGE_DETAILS, NULL, NOTE_AT_ONCE};

/* VitaPlay 0.1.33: two options in one row, since the direct display is a way to draw late
 * (docs/design/streaming.md 19.2). */
static const char *const LATE_DRAW_DETAILS[] = {
    "As until now", "Each picture just before the refresh", "The same, without the graphics chip"};
static int late_draw_current(void) {
  return ui_late_draw_choice(&context.config);
}
static const char *late_draw_text(void) {
  return ui_label_late_draw(late_draw_current());
}
static void late_draw_change(int step) {
  const int next = wrap_index(late_draw_current(), step, 3);
  context.config.smooth_late_draw = next > 0;
  context.config.direct_display = next == 2;
  ui_settings_persist_config();
}
static const SettingPicker LATE_DRAW_PICKER = {
    3, late_draw_current, ui_label_late_draw, LATE_DRAW_DETAILS, NULL, NOTE_AT_ONCE};

static bool decoder_catchup_is_on(void) {
  return context.config.decoder_catchup;
}

static void decoder_catchup_change(int step) {
  (void)step;
  context.config.decoder_catchup = !context.config.decoder_catchup;
  ui_settings_persist_config();
}

static bool fast_connect_is_on(void) {
  return context.config.fast_connect;
}

static void fast_connect_change(int step) {
  (void)step;
  context.config.fast_connect = !context.config.fast_connect;
  host_apply_live_tests();
  ui_settings_persist_config();
}

static bool resend_inputs_is_on(void) {
  return context.config.resend_inputs;
}

static void resend_inputs_change(int step) {
  (void)step;
  context.config.resend_inputs = !context.config.resend_inputs;
  host_apply_live_tests();
  ui_settings_persist_config();
}

/* VitaPlay 0.1.30 */
static bool skip_repeats_is_on(void) {
  return context.config.skip_repeats;
}

static void skip_repeats_change(int step) {
  (void)step;
  context.config.skip_repeats = !context.config.skip_repeats;
  ui_settings_persist_config();
}

static bool connect_at_launch_is_on(void) {
  return context.config.connect_at_launch;
}

static void connect_at_launch_change(int step) {
  (void)step;
  context.config.connect_at_launch = !context.config.connect_at_launch;
  ui_settings_persist_config();
}

static bool console_keyboard_is_on(void) {
  return context.config.console_keyboard;
}

static void console_keyboard_change(int step) {
  (void)step;
  context.config.console_keyboard = !context.config.console_keyboard;
  ui_settings_persist_config();
}

/* VitaPlay 0.1.31 */
static bool plain_picture_is_on(void) {
  return context.config.plain_picture;
}

static void plain_picture_change(int step) {
  (void)step;
  context.config.plain_picture = !context.config.plain_picture;
  ui_settings_persist_config();
}

static const char *const SPEED_LABELS[VITA_SPEED_COUNT] = {"444 / 222 MHz", "444 / 111 MHz",
                                                           "333 / 111 MHz"};
static const char *const SPEED_DETAILS[VITA_SPEED_COUNT] = {
    "As until now", "Cooler, brighter screen", "The Vita's own, longest battery"};
static int speed_current(void) {
  return context.config.speed;
}
static const char *speed_option_label(int i) {
  return SPEED_LABELS[i];
}
static const char *speed_text(void) {
  return SPEED_LABELS[context.config.speed];
}
static void speed_change(int step) {
  context.config.speed = wrap_index(context.config.speed, step, VITA_SPEED_COUNT);
  vita_clocks_apply(context.config.speed);
  ui_settings_persist_config();
  warn_720p_speed();
}
static const SettingPicker SPEED_PICKER = {VITA_SPEED_COUNT, speed_current, speed_option_label,
                                           SPEED_DETAILS,    NULL,          NOTE_AT_ONCE};

/* VitaPlay 0.1.32 */
static const char *const DRAW_MARGIN_LABELS[] = {"7 ms", "5 ms", "Automatic"};
static const char *const DRAW_MARGIN_DETAILS[] = {
    "As until now", "Fresher picture, less time to draw", "Follows the time a drawing takes"};
static int draw_margin_current(void) {
  if (context.config.auto_draw_margin)
    return 2;
  return context.config.short_draw_margin ? 1 : 0;
}
static const char *draw_margin_option_label(int i) {
  return DRAW_MARGIN_LABELS[i];
}
static const char *draw_margin_text(void) {
  return DRAW_MARGIN_LABELS[draw_margin_current()];
}
static void draw_margin_change(int step) {
  const int next = wrap_index(draw_margin_current(), step, 3);
  context.config.short_draw_margin = next == 1;
  context.config.auto_draw_margin = next == 2;
  ui_settings_persist_config();
}
static const SettingPicker DRAW_MARGIN_PICKER = {
    3, draw_margin_current, draw_margin_option_label, DRAW_MARGIN_DETAILS, NULL, NOTE_AT_ONCE};

static bool fast_display_is_on(void) {
  return context.config.fast_display;
}

static void fast_display_change(int step) {
  (void)step;
  context.config.fast_display = !context.config.fast_display;
  host_apply_live_tests();
  ui_settings_persist_config();
}

static bool light_receive_is_on(void) {
  return context.config.light_receive;
}

static void light_receive_change(int step) {
  (void)step;
  context.config.light_receive = !context.config.light_receive;
  ui_settings_persist_config();
}

/* VitaPlay 0.1.33 (docs/design/streaming.md 19): plain switches, off by default. */
#define TEST_SWITCH(field)                        \
  static bool field##_is_on(void) {               \
    return context.config.field;                  \
  }                                               \
  static void field##_change(int step) {          \
    (void)step;                                   \
    context.config.field = !context.config.field; \
    host_apply_live_tests();                      \
    ui_settings_persist_config();                 \
  }
TEST_SWITCH(picture_thread)
TEST_SWITCH(low_delay_decoder)
TEST_SWITCH(damage_report_only)
TEST_SWITCH(patient_key_request)
TEST_SWITCH(exact_loss_count)
TEST_SWITCH(quiet_heartbeat)
TEST_SWITCH(fast_message_resend)

/* VitaPlay 0.1.35 (streaming.md 20). */
TEST_SWITCH(late_guard)
TEST_SWITCH(keep_pieces)
TEST_SWITCH(sound_reserve)
TEST_SWITCH(known_network)

/* VitaPlay 0.1.37 (streaming.md 22). */
TEST_SWITCH(light_wait)
TEST_SWITCH(foretold_decode)
TEST_SWITCH(paced_input)
TEST_SWITCH(light_statistics)
TEST_SWITCH(split_picture)
TEST_SWITCH(picture_watch)

static const char *const CONSOLE_TRIAL_DETAILS[CHIAKI_CONSOLE_TRIAL_COUNT] = {
    "What VitaPlay has always asked", "Each picture sent twice as fast, at 60 fps",
    "The bitrate also said in the answer", "The rate control of Sony's app",
    "The Vita says it is a DualSense"};
static int console_trial_current(void) {
  return context.config.console_trial;
}
static const char *console_trial_text(void) {
  return console_trial_label(context.config.console_trial);
}
static void console_trial_change(int step) {
  context.config.console_trial =
      wrap_index(context.config.console_trial, step, CHIAKI_CONSOLE_TRIAL_COUNT);
  ui_settings_persist_config();
}
static const SettingPicker CONSOLE_TRIAL_PICKER = {CHIAKI_CONSOLE_TRIAL_COUNT,
                                                   console_trial_current,
                                                   console_trial_label,
                                                   CONSOLE_TRIAL_DETAILS,
                                                   NULL,
                                                   "From the next stream"};

static bool bitrate_25_is_on(void) {
  return context.config.bitrate_25;
}
static void bitrate_25_change(int step) {
  (void)step;
  context.config.bitrate_25 = !context.config.bitrate_25;
  config_offered_bitrates(&context.config);
  ui_settings_persist_config();
}

/* The game played, for the session log: the console never says which one runs. */
static bool s_typing_game = false;
static const char *log_game_text(void) {
  return context.config.log_game[0] ? context.config.log_game : "None";
}
static void log_game_edit(void) {
  s_typing_game = ui_keyboard_open(UI_KEYBOARD_TEXT, "Game you play", context.config.log_game,
                                   LOG_GAME_LEN - 1);
}
static bool log_game_poll(void) {
  if (!s_typing_game)
    return false;
  static char text[UI_KEYBOARD_MAX_BYTES];
  const UiKeyboardResult result = ui_keyboard_poll(text, sizeof(text));
  if (result == UI_KEYBOARD_OPEN)
    return true;
  s_typing_game = false;
  if (result == UI_KEYBOARD_DONE) {
    config_set_log_game(&context.config, text);
    ui_settings_persist_config();
  }
  return true;
}

static int auto_test_current(void) {
  return context.config.auto_test;
}
static const char *auto_test_text(void) {
  return auto_test_option_label(context.config.auto_test);
}
static void auto_test_change(int step) {
  context.config.auto_test = wrap_index(context.config.auto_test, step, AUTO_TEST_OPTION_COUNT);
  ui_settings_persist_config();
}
static const SettingPicker AUTO_TEST_PICKER = {
    AUTO_TEST_OPTION_COUNT,       auto_test_current, auto_test_option_label, NULL, NULL,
    "Starts with the next stream"};

/* How many of the options on trial are not at their usual value, for Advanced's Test options row.
 */
static const char *tests_text(void) {
  static char text[24];
  if (context.config.auto_test != AUTO_TEST_NONE)
    return "Automatic test";
  const int changed = test_options_changed(NULL, 0);
  if (changed == 0)
    return "As usual";
  snprintf(text, sizeof(text), "%d changed", changed);
  return text;
}

static void open_tests(void);

static const char *version_text(void) {
  return ui_update_state_text();
}

/* VitaPlay beta 3 (streaming.md 14.1): which losses the congestion reports pass on. */
static const char *loss_reports_text(void) {
  return ui_label_loss_reports(context.config.loss_reports);
}

static void loss_reports_change(int step) {
  context.config.loss_reports = wrap_index(context.config.loss_reports, step, 3);
  host_apply_live_tests();
  ui_settings_persist_config();
}

static int loss_reports_current(void) {
  return context.config.loss_reports;
}
static const char *loss_reports_label(int i) {
  return ui_label_loss_reports(i);
}
static const char *const LOSS_REPORTS_DETAILS[3] = {"Every lost packet, as before",
                                                    "Only while over 5 % is lost for 10 s",
                                                    "Never (to measure only)"};
static const PickerTag LOSS_REPORTS_TAGS[3] = {TAG_NONE, TAG_NONE, TAG_NOT_RECOMMENDED};
static const char *const STATS_DETAILS[VITA_STATS_VIEW_COUNT] = {
    "Nothing over the picture", "Pictures shown, delay and bitrate",
    "Adds round trip, damage and Wi-Fi"};
static const SettingPicker STATS_PICKER = {VITA_STATS_VIEW_COUNT, stats_current, ui_label_stats,
                                           STATS_DETAILS,         NULL,          NOTE_AT_ONCE};

static const SettingPicker LOSS_REPORTS_PICKER = {
    3,           loss_reports_current, loss_reports_label, LOSS_REPORTS_DETAILS, LOSS_REPORTS_TAGS,
    NOTE_AT_ONCE};

static const char *relaunch_pct_text(void) {
  switch (context.config.auto_relaunch_pct) {
    case 60:
      return "60 %";
    case 70:
      return "70 %";
    default:
      return "50 %";
  }
}

static void relaunch_pct_change(int step) {
  static const int PCTS[] = {50, 60, 70};
  int i = context.config.auto_relaunch_pct == 60   ? 1
          : context.config.auto_relaunch_pct == 70 ? 2
                                                   : 0;
  context.config.auto_relaunch_pct = PCTS[wrap_index(i, step, 3)];
  ui_settings_persist_config();
}

static int relaunch_pct_current(void) {
  return context.config.auto_relaunch_pct == 60   ? 1
         : context.config.auto_relaunch_pct == 70 ? 2
                                                  : 0;
}
static const char *relaunch_pct_label(int i) {
  return i == 1 ? "60 %" : i == 2 ? "70 %" : "50 %";
}
static const SettingPicker RELAUNCH_PCT_PICKER = {
    3, relaunch_pct_current, relaunch_pct_label, NULL, NULL, NOTE_AT_ONCE};

static bool frame_records_is_on(void) {
  return context.config.frame_records;
}

static void frame_records_change(int step) {
  (void)step;
  context.config.frame_records = !context.config.frame_records;
  ui_settings_persist_config();
}

/* ============================================================================
 * Network (beta 3): the Vita's own address and signal, for troubleshooting
 * ============================================================================ */

static char s_vita_ip[24] = "";
static char s_vita_wifi[32] = "";
static uint64_t s_net_read_us = 0;

/* Read once a second at most (the page asks every frame). */
static void read_network(void) {
  const uint64_t now = sceKernelGetProcessTimeWide();
  if (s_net_read_us != 0 && now - s_net_read_us < 1000000ull)
    return;
  s_net_read_us = now;
  SceNetCtlInfo info;
  if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) >= 0 && info.ip_address[0])
    snprintf(s_vita_ip, sizeof(s_vita_ip), "%s", info.ip_address);
  else
    snprintf(s_vita_ip, sizeof(s_vita_ip), "Not connected");
  int rssi = -1;
  unsigned channel = 0;
  if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_RSSI_PERCENTAGE, &info) >= 0)
    rssi = (int)info.rssi_percentage;
  if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_CHANNEL, &info) >= 0)
    channel = info.channel;
  if (rssi < 0)
    snprintf(s_vita_wifi, sizeof(s_vita_wifi), "Unknown");
  else if (channel)
    snprintf(s_vita_wifi, sizeof(s_vita_wifi), "%d %% \xC2\xB7 ch %u", rssi, channel);
  else
    snprintf(s_vita_wifi, sizeof(s_vita_wifi), "%d %%", rssi);
}

static const char *vita_ip_text(void) {
  read_network();
  return s_vita_ip;
}

static const char *vita_wifi_text(void) {
  read_network();
  return s_vita_wifi;
}

/* ============================================================================
 * Controller (beta 3: the Controller page's presets and the Controls rows)
 * ============================================================================ */

static int preset_current(void) {
  switch (context.config.controller_map_id) {
    case VITAKI_CONTROLLER_MAP_CUSTOM_2:
      return 1;
    case VITAKI_CONTROLLER_MAP_CUSTOM_3:
      return 2;
    default:
      return 0;
  }
}

static const char *preset_label(int i) {
  return i == 1 ? "Custom 2" : i == 2 ? "Custom 3" : "Custom 1";
}

static const char *preset_text(void) {
  return preset_label(preset_current());
}

static void preset_change(int step) {
  static const int IDS[3] = {VITAKI_CONTROLLER_MAP_CUSTOM_1, VITAKI_CONTROLLER_MAP_CUSTOM_2,
                             VITAKI_CONTROLLER_MAP_CUSTOM_3};
  context.config.controller_map_id = IDS[wrap_index(preset_current(), step, 3)];
  ui_settings_persist_config();
}

static const char *const PRESET_DETAILS[3] = {"Your first layout", "Your second layout",
                                              "Your third layout"};
static const SettingPicker PRESET_PICKER = {3,    preset_current,  preset_label, PRESET_DETAILS,
                                            NULL, NOTE_NEXT_STREAM};

static UIScreenType edit_layout_open(void) {
  ui_controller_page_open(preset_current());
  return UI_SCREEN_TYPE_CONTROLLER;
}

/* ============================================================================
 * Account (beta 3: the Profile page's PlayStation Network and Account ID rows)
 * ============================================================================ */

/** The Vita of the Controller card (draw_controller_card()). */
static vita2d_texture *s_card_art = NULL;

static const char TOAST_PSN_REFRESHED[] = "Consoles refreshed over the Internet";
static const char TOAST_PSN_REFRESH_FAILED[] = "Could not refresh the consoles";
static const char TOAST_PSN_SIGNED_IN[] = "Signed in to PlayStation Network";
static const char TOAST_PSN_SIGNED_OUT[] = "Signed out of PlayStation Network";
static const char TOAST_PSN_LOGIN_FAILED[] = "PlayStation sign-in could not start";
static const char TOAST_ID_REFRESHED[] = "Account ID read again from this Vita";
static const char TOAST_ID_FAILED[] = "Could not read the Account ID";

static PsnAuthState psn_now_state(void) {
  return psn_auth_state((uint64_t)time(NULL));
}

static bool psn_signed_in(void) {
  return psn_now_state() == PSN_AUTH_STATE_TOKEN_VALID;
}

static const char *psn_text(void) {
  if (psn_auth_device_login_active())
    return "Signing in";
  switch (psn_now_state()) {
    case PSN_AUTH_STATE_TOKEN_VALID:
      return "Signed in";
    case PSN_AUTH_STATE_TOKEN_REFRESHING:
      return "Checking";
    case PSN_AUTH_STATE_DISABLED:
    case PSN_AUTH_STATE_LOGGED_OUT:
    case PSN_AUTH_STATE_ERROR:
    default:
      return "Sign in";
  }
}

static const char *psn_description(void) {
  if (psn_auth_device_login_active())
    return "Finish on your phone, then paste the address of the page you land on.";
  if (psn_signed_in())
    return context.config.psn_remoteplay_enabled
               ? "Signed in. Your consoles can be reached over the Internet. Cross refreshes them."
               : "Signed in. Turn Play over the Internet on to reach your consoles from afar.";
  return "Sign in once to play away from home. A code appears: scan it with your phone's camera, "
         "not with the PS App, and sign in in the browser. Your password never goes through the "
         "Vita.";
}

static void psn_phone_login(void) {
  if (!psn_auth_begin_device_login((uint64_t)time(NULL))) {
    const char *error = psn_auth_last_error();
    ui_toast_show(error && error[0] ? error : TOAST_PSN_LOGIN_FAILED, UI_TOAST_ERR);
  }
}

/* The saved login was tried by the worker thread (VitaPlay 0.1.31: the menus stopped meanwhile). */
static void psn_saved_login_tried(bool hosts_applied) {
  if (psn_signed_in())
    ui_toast_show(hosts_applied ? TOAST_PSN_REFRESHED : TOAST_PSN_SIGNED_IN, UI_TOAST_OK);
  else
    psn_phone_login();
}

/* Sign in: a saved login that refreshes needs nothing more; otherwise start the phone sign-in.
 * Play over the Internet is turned on first, since signing in is for it. */
static void psn_sign_in(void) {
  if (!context.config.psn_remoteplay_enabled) {
    context.config.psn_remoteplay_enabled = true;
    ui_settings_persist_config();
  }
  if (!psn_background_refresh_begin(PSN_REFRESH_PROFILE, psn_saved_login_tried))
    psn_phone_login();
}

static void psn_hosts_refreshed(bool applied) {
  ui_toast_show(applied ? TOAST_PSN_REFRESHED : TOAST_PSN_REFRESH_FAILED,
                applied ? UI_TOAST_OK : UI_TOAST_ERR);
}

static void psn_refresh(void) {
  if (!psn_background_refresh_begin(PSN_REFRESH_PROFILE, psn_hosts_refreshed))
    ui_toast_show(TOAST_PSN_REFRESH_FAILED, UI_TOAST_ERR);
}

/* The PlayStation Network row: sign in, paste the address while signing in, refresh once in. */
static void psn_row_run(void) {
  if (psn_auth_device_login_active()) {
    ui_profile_login_paste();
    return;
  }
  if (psn_signed_in()) {
    psn_refresh();
    return;
  }
  psn_sign_in();
}

static const char *psn_row_hint(void) {
  if (psn_auth_device_login_active())
    return "Paste";
  return psn_signed_in() ? "Refresh" : "Sign in";
}

static void psn_sign_out(void) {
  psn_auth_clear_tokens();
  psn_remote_clear_cached_hosts();
  ui_settings_persist_config();
  ui_cards_update_cache(true);
  ui_toast_show(TOAST_PSN_SIGNED_OUT, UI_TOAST_OK);
}

static void refresh_account_id(void) {
  if (ui_reload_psn_account_id()) {
    ui_settings_persist_config();
    ui_toast_show(TOAST_ID_REFRESHED, UI_TOAST_OK);
  } else {
    ui_toast_show(TOAST_ID_FAILED, UI_TOAST_ERR);
  }
}

static const char *account_typed_text(void) {
  return ui_profile_account_has_manual() ? ui_profile_account_manual_text() : "None";
}

/* ============================================================================
 * The tabs
 * ============================================================================ */

static const char TIP_AWAY[] = "If the picture often freezes far from home, choose one step lower.";

static const SettingDef STREAM_ROWS[] = {
    {"Profile", UI_SETTING_CHOICE,
     "One choice sets the five rows below. Smooth: 8 Mbit/s, every picture. Lowest latency: 8 "
     "Mbit/s, the newest picture at once. Weak Wi-Fi: 3 Mbit/s. Change a row, and the profile "
     "becomes Custom.",
     NULL, profile_text, profile_change, .picker = &PROFILE_PICKER},
    {"Quality", UI_SETTING_CHOICE,
     "Video resolution asked of the console. 540p is the Vita's own screen: shown pixel for "
     "pixel, faster to decode and quicker to recover after a loss. 1080p is limited to 30 fps.",
     NULL, quality_text, quality_change, .picker = &QUALITY_PICKER},
    {"Frame rate", UI_SETTING_CHOICE, "Frame rate asked of the console.", NULL, fps_text,
     fps_change, fps_is_locked, FPS_LOCK_TAG,
     "Fixed at 30 fps at 1080p. The Vita cannot decode 1080p any faster, and above about 42 fps "
     "the picture falls further behind. Choose 720p for 60 fps.",
     .picker = &FPS_PICKER},
    {"Bitrate at home", UI_SETTING_CHOICE,
     "Bitrate on your home network. Higher looks better, with fewer blocks in dark or smoky "
     "scenes, but needs a stronger Wi-Fi. With 15 or more, turn Light reception on in Test "
     "options. Also in the stream menu.",
     NULL, latency_text, latency_change, .picker = &LATENCY_PICKER, .side = SIDE_BITRATE},
    {"Bitrate away", UI_SETTING_CHOICE,
     "Bitrate asked of the console when you play over the Internet. Auto uses three quarters of "
     "Bitrate at home, 10 Mbit/s at most. With 15 or more, turn Light reception on in Test "
     "options. Also in the stream menu.",
     NULL, away_text, away_change, .picker = &AWAY_PICKER, .side = SIDE_BITRATE, .tip = TIP_AWAY},
    {"Display", UI_SETTING_CHOICE,
     "How pictures reach the screen. Smooth: every picture, one per refresh. Lowest latency: the "
     "newest picture at once. Also in the stream menu.",
     NULL, display_mode_text, display_mode_change, .picker = &DISPLAY_MODE_PICKER},
    {"Bitrate for each Wi-Fi", UI_SETTING_TOGGLE,
     "Keep Bitrate at home and Bitrate away for each Wi-Fi, and bring them back when the Vita is "
     "on it again. The Wi-Fi's name is not kept.",
     wifi_bitrates_is_on, NULL, wifi_bitrates_change},
    {"Fill screen", UI_SETTING_TOGGLE, "Stretch the picture to fill the whole screen.",
     fill_screen_is_on, NULL, fill_screen_change},
    {"Sound volume", UI_SETTING_CHOICE,
     "Raise a game that stays too quiet with the Vita's volume at its highest. The loudest sounds "
     "are held back, so they do not crackle.",
     NULL, volume_text, volume_change, .picker = &VOLUME_PICKER},
    {"Connect at launch", UI_SETTING_TOGGLE,
     "Go straight to the console you played last when VitaPlay opens. Any button stays on Home. "
     "The LiveArea's Connect button does the same once.",
     connect_at_launch_is_on, NULL, connect_at_launch_change},
};

static const SettingDef ON_SCREEN_ROWS[] = {
    {"Statistics", UI_SETTING_CHOICE,
     "Figures over the stream. Light: pictures shown, the real delay and the bitrate. Full: also "
     "the round trip, the damaged pictures and the Wi-Fi. Also in the stream menu.",
     NULL, stats_text, stats_change, .picker = &STATS_PICKER},
    {"Alerts during the game", UI_SETTING_TOGGLE,
     "Say why the picture suffers (weak Wi-Fi, slow Internet, the console late) and when the "
     "battery is at 15 %.",
     network_alerts_is_on, NULL, network_alerts_change},
    {"Stream menu reminder", UI_SETTING_TOGGLE,
     "Show how to open the stream menu (L + R + Start) when the stream starts.", exit_hint_is_on,
     NULL, exit_hint_change},
    {"Button hints", UI_SETTING_TOGGLE, "Show the button hints along the bottom of the menus.",
     button_hints_is_on, NULL, button_hints_change},
};

static const SettingDef CONTROLLER_ROWS[] = {
    {"Button layout", UI_SETTING_CHOICE,
     "Which of your three layouts the stream uses: buttons, and the front and rear touchpads.",
     NULL, preset_text, preset_change, .picker = &PRESET_PICKER, .side = SIDE_CONTROLLER},
    {"Edit layout", UI_SETTING_ACTION,
     "Change what each button and each touch zone sends to the console.", .open = edit_layout_open,
     .hint = "Edit", .side = SIDE_CONTROLLER},
    {"Microphone", UI_SETTING_TOGGLE,
     "Send the Vita microphone to the console. Takes effect the next time a stream starts.",
     microphone_is_on, NULL, microphone_change},
    {"Mic button on screen", UI_SETTING_TOGGLE,
     "Show a small mic button at the bottom of the stream. Tap it to mute or unmute. It stays "
     "faint until you touch it.",
     mic_button_is_on, NULL, mic_button_change, .is_disabled = mic_button_is_disabled,
     .disabled_description = "Turn Microphone on to use this. Your choice is kept."},
    {"Steady motion sensor", UI_SETTING_TOGGLE,
     "Ignore the smallest movements of the motion sensor. Applies from the next stream.",
     motion_deadband_is_on, NULL, motion_deadband_change},
    {"Stick dead zone", UI_SETTING_CHOICE,
     "Ignore the sticks near their middle, for one that drifts: the character walks alone. The "
     "rest of the movement stays even.",
     NULL, dead_zone_text, dead_zone_change, .picker = &DEAD_ZONE_PICKER},
    {"Circle confirms", UI_SETTING_TOGGLE,
     "Use Circle to confirm and Cross to go back, on every screen.", circle_confirm_is_on, NULL,
     circle_confirm_change},
};

static bool account_typed_visible(void) {
  return context.config.psn_account_id_source == PSN_ACCOUNT_ID_SOURCE_MANUAL;
}

/* Read Account ID Again is only useful while the Vita's own ID is the one chosen and is missing. */
static bool account_reread_visible(void) {
  return context.config.psn_account_id_source != PSN_ACCOUNT_ID_SOURCE_MANUAL &&
         !ui_profile_account_in_use_set();
}

/* Mock-up 4: PlayStation Network (sign in, then refresh the consoles), Account ID, Play over the
 * Internet. The rows that only matter in one case (a typed ID, an unread Vita ID, signed in) show
 * only then. */
static const SettingDef ACCOUNT_ROWS[] = {
    {"PlayStation Network", UI_SETTING_ACTION, NULL, NULL, psn_text,
     .description_text = psn_description, .run = psn_row_run, .side = SIDE_PSN},
    {"Account ID", UI_SETTING_CHOICE, NULL, NULL, ui_profile_account_source_text,
     ui_profile_account_change_source, .description_text = ui_profile_account_source_description},
    {"Typed account ID", UI_SETTING_ACTION, NULL, NULL, account_typed_text,
     .description_text = ui_profile_account_manual_description, .visible = account_typed_visible,
     .run = ui_profile_account_edit_manual, .hint = "Type"},
    {"Read account ID again", UI_SETTING_ACTION, NULL, NULL, NULL,
     .description_text = ui_profile_account_refresh_description, .visible = account_reread_visible,
     .run = refresh_account_id, .hint = "Read"},
    {"Play over the Internet", UI_SETTING_TOGGLE,
     "Reach your consoles over the Internet with your PlayStation Network account.",
     psn_internet_is_on, NULL, psn_internet_change},
    {"Find consoles", UI_SETTING_TOGGLE,
     "Look for the consoles of this network. Takes effect the next time VitaPlay opens. Off, a "
     "console is added by its IP address.",
     auto_discovery_is_on, NULL, auto_discovery_change},
    {"Wi-Fi", UI_SETTING_INFO,
     "The Vita's Wi-Fi signal and channel. Below 50\xC2\xA0% the picture freezes more: come "
     "closer to the box.",
     NULL, vita_wifi_text},
    {"This Vita", UI_SETTING_INFO, "The Vita's address on the network it is connected to.", NULL,
     vita_ip_text},
    {"Sign out", UI_SETTING_ACTION, "Remove the saved PlayStation Network sign-in from this Vita.",
     .visible = psn_signed_in, .run = psn_sign_out, .hint = "Sign out", .confirm_twice = true},
};

static const SettingDef APPEARANCE_ROWS[] = {
    {"Background", UI_SETTING_CHOICE,
     "The picture behind every menu: Light, or Legacy VitaRPS5's waves.", NULL, background_text,
     background_change, .picker = &BACKGROUND_PICKER},
    {"Theme", UI_SETTING_CHOICE, "Colour of the background and highlights. Text stays the same.",
     NULL, theme_text, theme_change, .picker = &THEME_PICKER},
    {"Animations", UI_SETTING_TOGGLE,
     "Let the background move. Off holds it still. Nothing moves during a stream either way.",
     animation_is_on, NULL, animation_change},
    {"Menu sounds", UI_SETTING_TOGGLE,
     "Short, quiet sounds when you move, open and go back in the menus. Never during a stream.",
     ui_sounds_is_on, NULL, ui_sounds_change},
};

static const SettingDef ADVANCED_ROWS[] = {
    {"Motion during loss", UI_SETTING_TOGGLE,
     "Keep the picture moving while packets are lost, with artifacts until a clean picture. Off, "
     "it freezes instead.",
     motion_during_loss_is_on, NULL, motion_during_loss_change},
    {"Loss reports", UI_SETTING_CHOICE,
     "What VitaPlay tells the PS5 about lost packets. The PS5 lowers its bitrate on each report "
     "and raises it slowly; Sustained only hides short Wi-Fi accidents. Also in the stream menu.",
     NULL, loss_reports_text, loss_reports_change, .picker = &LOSS_REPORTS_PICKER},
    {"Auto relaunch", UI_SETTING_TOGGLE,
     "Reconnect when the PS5 has kept its bitrate under the threshold below for 60 s while the "
     "Wi-Fi is fine (signal 50\xC2\xA0% or more, under 0.5\xC2\xA0% loss). At most once every 5 "
     "minutes.",
     auto_relaunch_is_on, NULL, auto_relaunch_change},
    {"Auto relaunch threshold", UI_SETTING_CHOICE,
     "Auto relaunch reconnects when the PS5's bitrate stays under this share of its start. "
     "60 and 70 % relaunch sooner.",
     NULL, relaunch_pct_text, relaunch_pct_change, .picker = &RELAUNCH_PCT_PICKER,
     .visible = auto_relaunch_is_on},
    {"Session log", UI_SETTING_TOGGLE,
     "Write what happens during a session on the memory card, to find out why something went "
     "wrong. It holds no address of yours.",
     logging_is_on, NULL, logging_change},
    {"Game in the log", UI_SETTING_ACTION,
     "The console does not say which game runs. Type its name to find it again in the session "
     "logs. It stays until you change it.",
     NULL, log_game_text, .visible = logging_is_on, .run = log_game_edit, .hint = "Type"},
    {"Send logs to a phone", UI_SETTING_ACTION,
     "Show a code to scan with a phone on the same Wi-Fi: its browser lists the logs, and a touch "
     "saves one. Nothing to install.",
     .run = ui_log_share_open, .hint = "Open"},
    {"Check for updates", UI_SETTING_ACTION,
     "Look on GitHub for a newer VitaPlay, download it on this Vita and say how to install it.",
     NULL, version_text, .run = ui_update_check_now, .hint = "Check"},
    {"Test options", UI_SETTING_ACTION,
     "What is being measured before it becomes the default, or not: change one at a time.", NULL,
     tests_text, .run = open_tests, .hint = "Open"},
};

/* VitaPlay 0.1.30: the options under test, and the older ones a measurement settled, on a page of
 * their own: a player never needs them. */
static const SettingDef TEST_ROWS[] = {
    {"Automatic test", UI_SETTING_CHOICE,
     "VitaPlay tries one option for you while you play for half an hour, off and on in turn every "
     "two minutes. Home then shows the delay, the pictures and the freezes, and asks which to "
     "keep.",
     NULL, auto_test_text, auto_test_change, .picker = &AUTO_TEST_PICKER},
    {"Reconnect when late", UI_SETTING_TOGGLE,
     "When a weak Wi-Fi keeps the picture and the sound more than a second behind, reconnect at a "
     "lower bitrate. Restore full quality, in the stream menu, goes back up.",
     late_guard_is_on, NULL, late_guard_change},
    {"Keep damaged pictures", UI_SETTING_TOGGLE,
     "When a picture lost packets that cannot be repaired, decode the parts that came instead of "
     "dropping it whole.",
     keep_pieces_is_on, NULL, keep_pieces_change},
    {"Sound reserve", UI_SETTING_TOGGLE,
     "VitaMoon's sound output: it keeps as much sound ahead as the network asks for, and hides "
     "short cuts. From the next stream.",
     sound_reserve_is_on, NULL, sound_reserve_change},
    {"Skip the network test", UI_SETTING_TOGGLE,
     "Away from home, do not measure again a connection already measured: about a second and a "
     "half "
     "less to connect.",
     known_network_is_on, NULL, known_network_change},
    {"25 Mbit/s", UI_SETTING_TOGGLE,
     "Add 25 Mbit/s to the bitrates, to see whether the PS5 accepts it. Turn Light reception on.",
     bitrate_25_is_on, NULL, bitrate_25_change},
    {"Reconnect without picture", UI_SETTING_TOGGLE,
     "When no picture has come for 5 s and the sound goes on, or nothing at all for 10 s, connect "
     "again. At most once a minute.",
     picture_watch_is_on, NULL, picture_watch_change},
    {"Lighter network wait", UI_SETTING_TOGGLE,
     "Wait for the network's packets with one call kept open instead of a new one each time. Less "
     "work for the processor. From the next stream.",
     light_wait_is_on, NULL, light_wait_change},
    {"Foretold decoder wait", UI_SETTING_TOGGLE,
     "Ask the decoder for a picture when it can be ready, from its size, instead of twenty times "
     "from the start. With the two-step decoder.",
     foretold_decode_is_on, NULL, foretold_decode_change},
    {"Paced buttons", UI_SETTING_TOGGLE,
     "Read the buttons just after the Vita has, and do nothing when nothing moved, instead of "
     "reading them 440 times a second.",
     paced_input_is_on, NULL, paced_input_change},
    {"Lighter statistics", UI_SETTING_TOGGLE,
     "With Smooth late draw on Direct, let the graphics chip put Statistics over the picture "
     "instead of the processor.",
     light_statistics_is_on, NULL, light_statistics_change},
    {"PS5 request", UI_SETTING_CHOICE,
     "Ask the PS5 for the stream in another way, one at a time, to see if it answers sooner. If it "
     "refuses, the game goes on as usual. From the next stream.",
     NULL, console_trial_text, console_trial_change, .picker = &CONSOLE_TRIAL_PICKER},
    {"Split picture", UI_SETTING_TOGGLE,
     "A trial of one minute: each picture is given to the decoder in two parts, to learn if it can "
     "start before the end. The picture may break up. Not in a game: in the PS5's menus.",
     split_picture_is_on, NULL, split_picture_change},
    {"Late packet wait", UI_SETTING_TOGGLE,
     "When a picture is missing pieces, wait up to 16 ms for late ones before giving up on it. "
     "Fewer damaged pictures; only a picture with missing pieces waits.",
     late_packet_wait_is_on, NULL, late_packet_wait_change},
    {"Smooth late draw", UI_SETTING_CHOICE,
     "In Smooth, show each picture just before the screen refresh, so it does not wait behind the "
     "previous one: about 15 ms less delay. Direct gives the screen the decoder's own picture; "
     "choose it before the stream.",
     NULL, late_draw_text, late_draw_change, .picker = &LATE_DRAW_PICKER},
    {"Skip repeated pictures", UI_SETTING_TOGGLE,
     "In Smooth, a game that runs at 30 fps sends each picture twice: show it once, without "
     "queueing its copy. Less delay in those games, but less even motion.",
     skip_repeats_is_on, NULL, skip_repeats_change},
    {"Decoder catch-up", UI_SETTING_TOGGLE,
     "With the two-step decoder, when the decoder stays one picture behind after a burst, skip "
     "one picture to catch up. About 8 ms less delay.",
     decoder_catchup_is_on, NULL, decoder_catchup_change},
    {"Picture without smoothing", UI_SETTING_TOGGLE,
     "Draw the game without the smoothing of edges, which only the menus need. The picture is the "
     "same and the graphics chip works about half as long.",
     plain_picture_is_on, NULL, plain_picture_change},
    {"Draw margin", UI_SETTING_CHOICE,
     "The time Smooth late draw keeps to draw a picture before the screen refresh. 5 ms shows a "
     "fresher one, with Picture without smoothing on. Automatic measures the drawings: about 9 ms "
     "with graphics at 111 MHz.",
     NULL, draw_margin_text, draw_margin_change, .picker = &DRAW_MARGIN_PICKER},
    {"Picture thread", UI_SETTING_TOGGLE,
     "Take the pictures out of the decoder on a thread that waits for each one, as Sony's app "
     "does. "
     "It would replace Decoder catch-up. From the next stream.",
     picture_thread_is_on, NULL, picture_thread_change},
    {"Low delay decoder", UI_SETTING_TOGGLE,
     "Ask the decoder for its low delay mode, the one Sony's app uses. From the next stream.",
     low_delay_decoder_is_on, NULL, low_delay_decoder_change},
    {"Faster display", UI_SETTING_TOGGLE,
     "Take each picture the moment the decoder has it, without making the screen wait, and send "
     "the buttons as soon as the Vita reads them. About 1 or 2 ms less delay.",
     fast_display_is_on, NULL, fast_display_change},
    {"Light reception", UI_SETTING_TOGGLE,
     "Do the same work on each network packet with far less processor time, and decode the sound "
     "apart. For high bitrates and lower speeds. From the next stream.",
     light_receive_is_on, NULL, light_receive_change},
    {"Speed", UI_SETTING_CHOICE,
     "The speed of the Vita's processor and graphics chip. Lower is cooler and lasts longer. With "
     "graphics at 111 MHz, turn Picture without smoothing on.",
     NULL, speed_text, speed_change, .picker = &SPEED_PICKER},
    {"Extend damage reports", UI_SETTING_CHOICE,
     "With Motion during loss, tell the PS5 again, 0.5 or 0.2 s later, that the picture is still "
     "damaged, so it sends a clean one sooner.",
     NULL, damage_reports_text, damage_reports_change, .picker = &DAMAGE_REPORTS_PICKER},
    {"Damage report only", UI_SETTING_TOGGLE,
     "Tell the PS5 which pictures are damaged and let it repair them, without asking for a whole "
     "one. After a second without a repair, ask as usual.",
     damage_report_only_is_on, NULL, damage_report_only_change},
    {"Patient picture request", UI_SETTING_TOGGLE,
     "Ask again for a whole picture after 1.3 s instead of 1. The PS5 answers after 1.1 s, so the "
     "second one came for nothing.",
     patient_key_request_is_on, NULL, patient_key_request_change},
    {"Exact loss count", UI_SETTING_TOGGLE,
     "Do not count as lost a packet that was only late, and count the repair packets, as Sony's "
     "app "
     "does. The PS5 lowers its bitrate on what it is told.",
     exact_loss_count_is_on, NULL, exact_loss_count_change},
    {"Quiet heartbeat", UI_SETTING_TOGGLE,
     "With a PS5, only answer its heartbeats instead of sending ours too, as Sony's app does. Ours "
     "comes back when the PS5 is silent for a second.",
     quiet_heartbeat_is_on, NULL, quiet_heartbeat_change},
    {"Faster resend", UI_SETTING_TOGGLE,
     "Send a lost message again after 50 ms instead of 190, and answer at once one the PS5 "
     "repeats. From the next stream.",
     fast_message_resend_is_on, NULL, fast_message_resend_change},
    {"Faster connect", UI_SETTING_TOGGLE,
     "At home, start as soon as the PS5 accepts: about 2 s less. Through PlayStation, do the slow "
     "searches while the rest goes on: about half the time.",
     fast_connect_is_on, NULL, fast_connect_change},
    {"Resend inputs", UI_SETTING_TOGGLE,
     "Send each press and release again 20, 50, 100 and 200 ms later, numbered so the PS5 "
     "applies it once. A lost release no longer leaves a button held.",
     resend_inputs_is_on, NULL, resend_inputs_change},
    {"Keyboard for the PS5", UI_SETTING_TOGGLE,
     "When a game or the PS5 waits for text, open the Vita's keyboard. From the next stream.",
     console_keyboard_is_on, NULL, console_keyboard_change},
    {"Long decode queue", UI_SETTING_TOGGLE,
     "Let up to 1 s of pictures wait for the decoder, so those of a Wi-Fi freeze are not thrown "
     "away. On by default. Applies from the next stream.",
     long_queue_is_on, NULL, long_queue_change},
    {"Spaced decoder calls", UI_SETTING_TOGGLE,
     "Feed the decoder at least 10 ms apart unless 3 pictures wait. Off by default.",
     spaced_calls_is_on, NULL, spaced_calls_change},
    {"Two-step decoder", UI_SETTING_TOGGLE,
     "At 720p and below, take each picture out as soon as it is ready. On by default. From the "
     "next stream; restart VitaPlay after turning it off.",
     two_step_is_on, NULL, two_step_change},
    {"Heartbeat reply", UI_SETTING_TOGGLE,
     "Answer the PS5's heartbeats at once, so it measures the real round trip. On by default.",
     heartbeat_reply_is_on, NULL, heartbeat_reply_change},
    {"Smooth catch-up", UI_SETTING_TOGGLE,
     "In Smooth, drop the oldest picture when two have waited for 20 refreshes in a row. On by "
     "default.",
     smooth_catchup_is_on, NULL, smooth_catchup_change},
    {"Faster input", UI_SETTING_TOGGLE,
     "Send button and stick changes 4 ms apart at least, instead of 8. On by default.",
     faster_input_is_on, NULL, faster_input_change},
    {"Lower bitrate after a loss", UI_SETTING_TOGGLE,
     "Limit the bitrate when the stream restarts after packet loss. On by default.",
     clamp_restart_is_on, NULL, clamp_restart_change},
    {"Picture by picture log", UI_SETTING_TOGGLE,
     "Write one line per picture in the session log. On by default; off measures what it costs.",
     frame_records_is_on, NULL, frame_records_change},
};

typedef struct setting_tab_t {
  const char *name;
  const SettingDef *rows;
  int count;
} SettingTab;

/* The most rows a tab can hold. A tab with more does not build: until 0.1.33 the rows past the
 * twenty-first of Test options were there and never shown. */
#define ROWS_MAX 48
#define ROWS_OF(t) (t), (int)(sizeof(t) / sizeof((t)[0]))
#define ROWS_FIT(t) \
  _Static_assert(sizeof(t) / sizeof((t)[0]) <= ROWS_MAX, #t " has more rows than a page shows")
ROWS_FIT(STREAM_ROWS);
ROWS_FIT(ON_SCREEN_ROWS);
ROWS_FIT(ACCOUNT_ROWS);
ROWS_FIT(APPEARANCE_ROWS);
ROWS_FIT(ADVANCED_ROWS);
ROWS_FIT(CONTROLLER_ROWS);
ROWS_FIT(TEST_ROWS);
static const SettingTab TABS[UI_SETTINGS_TAB_COUNT] = {
    [UI_SETTINGS_TAB_STREAM] = {"Stream", ROWS_OF(STREAM_ROWS)},
    [UI_SETTINGS_TAB_ON_SCREEN] = {"On screen", ROWS_OF(ON_SCREEN_ROWS)},
    [UI_SETTINGS_TAB_ACCOUNT] = {"Account", ROWS_OF(ACCOUNT_ROWS)},
    [UI_SETTINGS_TAB_APPEARANCE] = {"Appearance", ROWS_OF(APPEARANCE_ROWS)},
    [UI_SETTINGS_TAB_ADVANCED] = {"Advanced", ROWS_OF(ADVANCED_ROWS)},
    [UI_SETTINGS_TAB_CONTROLLER] = {"Controller", ROWS_OF(CONTROLLER_ROWS)},
    [UI_SETTINGS_TAB_TESTS] = {"Test options", ROWS_OF(TEST_ROWS)},
};

/* The quick settings sheet (mock-up 2): five rows of the tables above, renamed for the console. */
static const SettingDef QUICK_ROWS[] = {
    {"Profile", UI_SETTING_CHOICE, NULL, NULL, profile_text, profile_change,
     .picker = &PROFILE_PICKER},
    {"Bitrate at home", UI_SETTING_CHOICE, NULL, NULL, latency_text, latency_change,
     .picker = &LATENCY_PICKER},
    {"Bitrate away", UI_SETTING_CHOICE, NULL, NULL, away_text, away_change, .picker = &AWAY_PICKER},
    {"Display", UI_SETTING_CHOICE, NULL, NULL, display_mode_text, display_mode_change,
     .picker = &DISPLAY_MODE_PICKER},
    {"Statistics", UI_SETTING_CHOICE, NULL, NULL, stats_text, stats_change,
     .picker = &STATS_PICKER},
};
#define QUICK_COUNT ((int)(sizeof(QUICK_ROWS) / sizeof(QUICK_ROWS[0])))

/* Copy */
static const char TAG_RECOMMENDED_TEXT[] = "Recommended";
static const char TAG_NOT_RECOMMENDED_TEXT[] = "Not recommended";
static const char HINT_CHANGE[] = "Change";
static const char HINT_TOGGLE[] = "Toggle";
static const char HINT_CHOOSE[] = "Choose";
static const char HINT_BACK[] = "Back";
static const char HINT_CLOSE[] = "Close";
static const char HINT_TABS[] = "Tabs";
static const char HINT_ADVANCED[] = "Advanced";
static const char HINT_STOP[] = "Stop";
static const char HINT_SECTIONS[] = "Sections";
static const char HINT_ALL[] = "All settings";
static const char HINT_CANCEL_SIGNIN[] = "Cancel sign-in";
static const char QUICK_TITLE[] = "Quick settings";
static const char QUICK_NOTE[] = "used from the next connection";
static const char QUICK_CONNECT[] = "Connect";
static const char QUICK_ALL[] = "All settings";
static const char ARMED_LABEL[] = "Press again to confirm";
#define ARM_WINDOW_US 3000000ull

/* ============================================================================
 * State
 * ============================================================================ */

static int s_tab = 0;
/* 0.1.27: the Controller section shows the Controller tab alone; Settings remembers its own tab. */
static bool s_controller_page = false;
static int s_settings_tab = 0;
static int s_focus[UI_SETTINGS_TAB_COUNT]; /* each tab remembers its row (among the visible) */
static int s_first[UI_SETTINGS_TAB_COUNT]; /* first visible row in view */
/* The rows of the tab shown, without the hidden ones. Rebuilt every frame (a sign-in shows rows).
 */
static const SettingDef *s_rows[ROWS_MAX];
static int s_row_count = 0;
/* The value picker, for the focused row of the page or of the quick sheet */
static bool s_picker_open = false;
static const SettingDef *s_picker_def = NULL;
static int s_picker_focus = 0;
static int s_picker_first = 0;
static UiRect s_option_hit[UI_SHEET_ROWS_VISIBLE];
/* The quick settings sheet */
static bool s_quick_open = false;
static int s_quick_focus = 0; /* 0..QUICK_COUNT-1 rows, then the two buttons */
static char s_quick_console[64];
static UiRect s_quick_hit[QUICK_COUNT + 2];
/* The card's description, wrapped when the focused row or its text changes */
static UiWrapped s_desc;
static const SettingDef *s_desc_def = NULL;
static const char *s_desc_text = NULL;
static UiWrapped s_tip;
static const char *s_tip_text = NULL;
/* 0.1.27: the card's title, on two lines when it is too long for one (it never overflows). */
static UiWrapped s_title;
static const char *s_title_text = NULL;
/* An action armed by its first press */
static const SettingDef *s_armed = NULL;
static uint64_t s_armed_us = 0;
/* Hit boxes of the last draw */
static UiRect s_tab_hit[UI_SETTINGS_TAB_COUNT];
static UiRect s_row_hit[UI_HM_LIST_VISIBLE];

/* ============================================================================
 * Rows
 * ============================================================================ */

static bool row_is_disabled(const SettingDef *def) {
  return def->is_disabled && def->is_disabled();
}

static bool row_is_locked(const SettingDef *def) {
  return def->is_locked && def->is_locked();
}

/* Advanced, Test options: the page of the tests, whose Back returns to Advanced. */
static void open_tests(void) {
  s_tab = UI_SETTINGS_TAB_TESTS;
  s_focus[s_tab] = 0;
  s_first[s_tab] = 0;
}

static void build_rows(void) {
  const SettingTab *t = &TABS[s_tab];
  s_row_count = 0;
  for (int i = 0; i < t->count && s_row_count < ROWS_MAX; i++) {
    if (t->rows[i].visible && !t->rows[i].visible())
      continue;
    s_rows[s_row_count++] = &t->rows[i];
  }
  if (s_focus[s_tab] >= s_row_count)
    s_focus[s_tab] = s_row_count > 0 ? s_row_count - 1 : 0;
}

static const SettingDef *focused_def(void) {
  return s_row_count > 0 ? s_rows[s_focus[s_tab]] : NULL;
}

static bool armed(const SettingDef *def) {
  return def && def == s_armed && sceKernelGetProcessTimeWide() - s_armed_us < ARM_WINDOW_US;
}

static UiKitRowKind kit_kind(const SettingDef *def) {
  switch (def->kind) {
    case UI_SETTING_TOGGLE:
      return UI_KIT_ROW_TOGGLE;
    case UI_SETTING_CHOICE:
      return row_is_locked(def) ? UI_KIT_ROW_INFO : UI_KIT_ROW_CHOICE;
    case UI_SETTING_ACTION:
      return UI_KIT_ROW_ACTION;
    default:
      return UI_KIT_ROW_INFO;
  }
}

static const char *row_description(const SettingDef *def) {
  if (!def)
    return "";
  if (row_is_locked(def) && def->lock_description)
    return def->lock_description;
  if (row_is_disabled(def) && def->disabled_description)
    return def->disabled_description;
  if (def->description_text)
    return def->description_text();
  return def->description ? def->description : "";
}

static void open_picker(const SettingDef *def) {
  s_picker_open = true;
  s_picker_def = def;
  s_picker_focus = def->picker->current();
  s_picker_first = 0;
}

/* Cross or a tap on @def: toggle, open the picker, step a choice without one, run an action.
 * Returns the screen an action opened, or UI_SCREEN_TYPE_NONE. */
static UIScreenType activate(const SettingDef *def) {
  if (!def || row_is_disabled(def) || row_is_locked(def))
    return UI_SCREEN_TYPE_NONE;
  if (def->kind == UI_SETTING_CHOICE && def->picker) {
    open_picker(def);
    return UI_SCREEN_TYPE_NONE;
  }
  if (def->kind == UI_SETTING_ACTION) {
    if (def->confirm_twice && !armed(def)) {
      s_armed = def;
      s_armed_us = sceKernelGetProcessTimeWide();
      return UI_SCREEN_TYPE_NONE;
    }
    s_armed = NULL;
    if (def->open)
      return def->open();
    if (def->run)
      def->run();
    return UI_SCREEN_TYPE_NONE;
  }
  if (def->change)
    def->change(1);
  return UI_SCREEN_TYPE_NONE;
}

static void choose_option(int i) {
  const SettingDef *def = s_picker_def;
  s_picker_open = false;
  if (!def || !def->picker)
    return;
  const int cur = def->picker->current();
  if (i != cur)
    def->change(i - cur);
}

/* ============================================================================
 * Setup
 * ============================================================================ */

void ui_settings_init(void) {
  s_card_art = ui_load_png_linear(TEXTURE_PATH "controller_card.png");
  memset(s_focus, 0, sizeof(s_focus));
  memset(s_first, 0, sizeof(s_first));
  s_tab = 0;
  s_settings_tab = 0;
  s_controller_page = false;
  s_picker_open = false;
  s_quick_open = false;
}

void ui_settings_set_page(UiSettingsPage page) {
  const bool controller = page == UI_SETTINGS_PAGE_CONTROLLER;
  if (controller == s_controller_page)
    return;
  if (controller) {
    s_settings_tab = s_tab;
    s_tab = UI_SETTINGS_TAB_CONTROLLER;
  } else {
    s_tab = s_settings_tab < UI_SETTINGS_BAR_TABS ? s_settings_tab : UI_SETTINGS_TAB_ADVANCED;
  }
  s_controller_page = controller;
  s_picker_open = false;
  s_armed = NULL;
}

void ui_settings_open(int tab) {
  if (tab < 0 || tab >= UI_SETTINGS_TAB_COUNT)
    tab = UI_SETTINGS_TAB_STREAM;
  if (tab == UI_SETTINGS_TAB_CONTROLLER) {
    ui_settings_set_page(UI_SETTINGS_PAGE_CONTROLLER);
  } else {
    s_controller_page = false;
    s_tab = tab;
  }
  s_picker_open = false;
  s_armed = NULL;
}

bool ui_settings_poll(void) {
  const bool busy = ui_profile_login_busy() || ui_profile_account_busy() || log_game_poll();
  ui_profile_login_poll();
  ui_profile_account_poll();
  ui_profile_login_update();
  return busy;
}

/* ============================================================================
 * The page: drawing
 * ============================================================================ */

/* 0.1.30: five tabs in Inter 18, the side menu's size. Controller is a section of Home, and the
 * tests open from Advanced. */
static bool tab_in_bar(int t) {
  return t >= 0 && t < UI_SETTINGS_BAR_TABS;
}

static void draw_tabs(int dy, bool focused) {
  int x = UI_HM_CONTENT_X;
  for (int t = 0; t < UI_SETTINGS_TAB_COUNT; t++) {
    s_tab_hit[t] = (UiRect){0, 0, 0, 0};
    if (!tab_in_bar(t))
      continue;
    const int w = ui_text_face_width(UI_FACE_T18, TABS[t].name) + 2 * UI_ST_TAB_PAD;
    UiRect r = {x, UI_ST_TAB_Y + dy, w, UI_ST_TAB_H};
    s_tab_hit[t] = r;
    if (t == s_tab)
      ui_shape3_draw(UI_SHAPE3_PILL_32, r.x, r.y, r.w, UI_ST_TAB_FILL);
    ui_text_draw_face_centered_v(UI_FACE_T18, x + UI_ST_TAB_PAD, r.y, r.h,
                                 t == s_tab ? UI_TEXT : UI_TEXT_3, TABS[t].name);
    x += w + UI_ST_TAB_GAP;
  }
  (void)focused;
}

static void draw_rows(int dy, bool focused) {
  const int focus = s_focus[s_tab];
  int *first = &s_first[s_tab];
  if (focus < *first)
    *first = focus;
  if (focus >= *first + UI_HM_LIST_VISIBLE)
    *first = focus - UI_HM_LIST_VISIBLE + 1;
  for (int v = 0; v < UI_HM_LIST_VISIBLE; v++) {
    s_row_hit[v] = (UiRect){0, 0, 0, 0};
    const int i = *first + v;
    if (i >= s_row_count)
      continue;
    const SettingDef *def = s_rows[i];
    UiRect r = {UI_HM_CONTENT_X, UI_HM_BODY_Y + dy + v * UI_HM_LIST_PITCH, UI_HM_LIST_W,
                UI_HM_LIST_ROW_H};
    s_row_hit[v] = r;
    const bool is_focus = focused && i == focus && !s_picker_open;
    const bool dim = row_is_disabled(def);
    const char *value = def->value_text ? def->value_text() : NULL;
    char locked[64];
    if (row_is_locked(def)) {
      snprintf(locked, sizeof(locked), "%s (%s)", value ? value : "",
               def->lock_tag ? def->lock_tag : "");
      value = locked;
    }
    if (armed(def)) {
      ui_kit_card(r, is_focus);
      ui_text_draw_face_centered_v(UI_FACE_T16, r.x + UI_HM_ROW_PAD, r.y, r.h, UI_WARN,
                                   ARMED_LABEL);
      continue;
    }
    ui_kit_row(r, def->label, value, kit_kind(def), def->is_on && def->is_on(), is_focus, dim);
  }
  if (s_row_count > UI_HM_LIST_VISIBLE)
    ui_scroll_indicator_draw(
        UI_HM_SCROLL_X, UI_HM_BODY_Y + dy,
        UI_HM_LIST_VISIBLE * UI_HM_LIST_PITCH - (UI_HM_LIST_PITCH - UI_HM_LIST_ROW_H), s_row_count,
        UI_HM_LIST_VISIBLE, *first);
}

static void update_texts(const SettingDef *def, int w) {
  const char *text = row_description(def);
  if (def != s_desc_def || text != s_desc_text) {
    s_desc_def = def;
    s_desc_text = text;
    ui_kit_wrap(text, UI_FACE_T14, w, 8, &s_desc);
  }
  const char *tip = def ? def->tip : NULL;
  if (tip != s_tip_text) {
    s_tip_text = tip;
    ui_kit_wrap(tip ? tip : "", UI_FACE_T14, w, 3, &s_tip);
  }
}

/* The bitrate card's lines: what the setting gives now, and the home figure. */
static void draw_bitrate_lines(int x, int right, int y) {
  char now[32], home[32];
  const uint32_t home_kbps = latency_policy_kbps(context.config.latency_mode);
  uint32_t ignored = 0;
  const uint32_t away_kbps = latency_policy_start_kbps(context.config.latency_mode, true,
                                                       context.config.away_bitrate, &ignored);
  snprintf(home, sizeof(home), "%u.%u Mbit/s", (unsigned)(home_kbps / 1000),
           (unsigned)((home_kbps % 1000) / 100));
  snprintf(now, sizeof(now), "%u.%u Mbit/s", (unsigned)(away_kbps / 1000),
           (unsigned)((away_kbps % 1000) / 100));
  ui_kit_kv(x, right, y, "At home", home);
  ui_kit_kv(x, right, y + 28, "Over the Internet", now);
}

/* 0.1.27: the card's Vita is VitaRPS5's drawing reduced ahead of time to the card's width, its
 * lines thickened before the reduction (vita/res/assets/controller_card.png, 296 x 134, white on
 * transparent), and drawn pixel for pixel. Scaled down at run time it broke into dots (seen
 * on 0.1.26). The Edit layout page keeps the full-size drawing. */

static void draw_controller_card(UiRect c, int x, int right) {
  const int w = right - x;
  const int h = 168;
  if (s_card_art) {
    const int tw = (int)vita2d_texture_get_width(s_card_art);
    const int th = (int)vita2d_texture_get_height(s_card_art);
    vita2d_draw_texture_tint(s_card_art, (float)(x + (w - tw) / 2),
                             (float)(c.y + 104 + (h - th) / 2), ui_layer_color(UI_TEXT_2));
  }
  char line[64];
  snprintf(line, sizeof(line), "%s \xC2\xB7 edit it with Edit layout", preset_text());
  ui_text_draw_face_centered_v(UI_FACE_T14, x, c.y + 104 + h + 12, 20, UI_TEXT_3, line);
}

/* The card of the Account tab's PlayStation Network row: the phone sign-in while it runs. The row
 * itself pastes the address (Cross, or a tap), so the card holds no button. */
static void draw_psn_card(UiRect c, int x, int right) {
  if (!psn_auth_device_login_active()) {
    ui_kit_wrapped(&s_desc, UI_FACE_T14, x, c.y + 56, 22, UI_TEXT_2);
    return;
  }
  ui_profile_login_draw_card(c, x, right);
}

static void draw_card(int dy, bool focused) {
  /* 0.1.27: an open value picker takes the card's place; the card is not drawn under it. */
  if (s_picker_open && !s_quick_open)
    return;
  const UiRect c = {UI_HM_SIDE_X, UI_HM_BODY_Y + dy, UI_HM_SIDE_W, UI_HM_SIDE_H};
  ui_kit_side_card(c);
  if (ui_log_share_is_open()) {
    ui_log_share_draw(c);
    return;
  }
  const SettingDef *def = focused_def();
  const int x = c.x + UI_HM_SIDE_PAD, right = c.x + c.w - UI_HM_SIDE_PAD;
  update_texts(def, right - x);
  if (!def)
    return;
  const bool psn_login = def->side == SIDE_PSN && psn_auth_device_login_active();
  const char *title = psn_login ? "Sign in to PlayStation" : def->label;
  if (title != s_title_text) {
    s_title_text = title;
    ui_kit_wrap(title, UI_FACE_T20, right - x, 2, &s_title);
  }
  ui_kit_wrapped(&s_title, UI_FACE_T20, x, c.y + 20, 28, UI_TEXT);
  /* What follows the title moves down by the title's second line, if it has one. */
  const int body_y = c.y + 56 + (s_title.count > 1 ? (s_title.count - 1) * 28 : 0);
  switch (def->side) {
    case SIDE_PSN:
      draw_psn_card(c, x, right);
      return;
    case SIDE_CONTROLLER:
      ui_kit_wrapped(&s_desc, UI_FACE_T14, x, body_y, 22, UI_TEXT_2);
      draw_controller_card(c, x, right);
      return;
    default:
      break;
  }
  ui_kit_wrapped(&s_desc, UI_FACE_T14, x, body_y, 22, UI_TEXT_2);
  int y = body_y + s_desc.count * 22 + 16;
  if (def->side == SIDE_BITRATE) {
    ui_kit_rule(x, y, right - x);
    draw_bitrate_lines(x, right, y + 16);
    y += 16 + 56;
  }
  if (def->picker && def->picker->tags) {
    const int cur = def->picker->current();
    const PickerTag tag = def->picker->tags[cur];
    if (tag != TAG_NONE) {
      y += 8;
      const char *label = def->picker->label(cur);
      ui_text_draw_face_centered_v(UI_FACE_T14, x, y, 24, UI_TEXT_2, label);
      ui_kit_tag(x + ui_text_face_width(UI_FACE_T14, label) + 8, y + 12, tag == TAG_RECOMMENDED,
                 tag == TAG_RECOMMENDED ? TAG_RECOMMENDED_TEXT : TAG_NOT_RECOMMENDED_TEXT);
    }
  }
  if (s_tip.count > 0)
    ui_kit_wrapped(&s_tip, UI_FACE_T14, x, c.y + c.h - 20 - s_tip.count * 20, 20, UI_TEXT_3);
}

void ui_settings_page_draw(bool focused, int dy) {
  build_rows();
  if (s_controller_page) {
    for (int t = 0; t < UI_SETTINGS_TAB_COUNT; t++)
      s_tab_hit[t] = (UiRect){0, 0, 0, 0};
    ui_kit_title(TABS[UI_SETTINGS_TAB_CONTROLLER].name, dy);
  } else if (s_tab == UI_SETTINGS_TAB_TESTS) {
    for (int t = 0; t < UI_SETTINGS_TAB_COUNT; t++)
      s_tab_hit[t] = (UiRect){0, 0, 0, 0};
    ui_kit_title("Advanced \xE2\x80\xBA Test options", dy);
  } else {
    draw_tabs(dy, focused);
  }
  draw_rows(dy, focused);
  draw_card(dy, focused);
}

/* ============================================================================
 * The picker and the quick sheet: drawing
 * ============================================================================ */

static void draw_sheet_frame(void) {
  vita2d_draw_rectangle(0, 0, VITA_WIDTH, VITA_HEIGHT, ui_layer_color(UI_ST_PICK_SCRIM));
  const UiRect sheet = {UI_SHEET_X, UI_SHEET_Y, UI_SHEET_W, UI_SHEET_H};
  ui_shape9_draw(UI_SHAPE9_LG, sheet, UI_ST_PICK_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, sheet, UI_WHITE_PCT(12));
}

/* Where the value picker sits. Over the quick sheet, in the sheet's place; on a Settings page,
 * 0.1.27, in the side card's place, opaque, so it neither covers the list nor lets the card show
 * through (seen on 0.1.26). */
typedef struct {
  UiRect r;
  int pad, title_dy, note_dy, row_dy, visible;
} PickerFrame;

static int measure_t14(const char *text, void *ctx) {
  (void)ctx;
  return ui_text_face_width(UI_FACE_T14, text);
}

static PickerFrame picker_frame(void) {
  if (s_quick_open)
    return (PickerFrame){{UI_SHEET_X, UI_SHEET_Y, UI_SHEET_W, UI_SHEET_H},
                         UI_SHEET_PAD,
                         12,
                         40,
                         UI_SHEET_ROW_Y - UI_SHEET_Y,
                         UI_SHEET_ROWS_VISIBLE};
  return (PickerFrame){{UI_HM_SIDE_X, UI_HM_BODY_Y, UI_HM_SIDE_W, UI_HM_SIDE_H},
                       UI_HM_SIDE_PAD,
                       UI_ST_PICK_TITLE_DY,
                       UI_ST_PICK_NOTE_DY,
                       UI_ST_PICK_ROW_DY,
                       UI_ST_PICK_ROWS_VISIBLE};
}

static void draw_picker(void) {
  const SettingDef *def = s_picker_def;
  if (!def || !def->picker)
    return;
  const SettingPicker *pk = def->picker;
  const PickerFrame f = picker_frame();
  if (s_quick_open) {
    draw_sheet_frame();
  } else {
    vita2d_draw_rectangle(0, 0, VITA_WIDTH, VITA_HEIGHT, ui_layer_color(UI_ST_PICK_SCRIM));
    ui_shape9_draw(UI_SHAPE9_LG, f.r, UI_ST_PICK_OPAQUE);
    ui_shape9_draw(UI_SHAPE9_LG_BORDER, f.r, UI_WHITE_PCT(12));
  }
  const int x = f.r.x + f.pad, w = f.r.w - 2 * f.pad;
  ui_text_draw_face_centered_v(UI_FACE_T20, x, f.r.y + f.title_dy, 28, UI_TEXT, def->label);
  ui_text_draw_face_centered_v(UI_FACE_T14, x, f.r.y + f.note_dy, 20, UI_TEXT_3,
                               pk->note ? pk->note : "");
  if (s_picker_focus < s_picker_first)
    s_picker_first = s_picker_focus;
  if (s_picker_focus >= s_picker_first + f.visible)
    s_picker_first = s_picker_focus - f.visible + 1;
  const int current = pk->current();
  for (int v = 0; v < UI_SHEET_ROWS_VISIBLE; v++) {
    const int i = s_picker_first + v;
    s_option_hit[v] = (UiRect){0, 0, 0, 0};
    if (v >= f.visible || i >= picker_count(pk))
      continue;
    UiRect r = {x, f.r.y + f.row_dy + v * UI_HM_LIST_PITCH, w, UI_HM_LIST_ROW_H};
    s_option_hit[v] = r;
    ui_kit_card(r, i == s_picker_focus);
    if (i == current)
      ui_kit_dot(r.x + 20, r.y + r.h / 2, UI_ACCENT);
    const char *detail = pk->details ? pk->details[i] : NULL;
    const int tx = r.x + 36;
    if (detail && detail[0]) {
      ui_text_draw_face_centered_v(UI_FACE_T16, tx, r.y + 4, 22, UI_TEXT, pk->label(i));
      /* 0.1.27: a detail never runs past its row (the picker is 296 wide in the side card). */
      const int room = r.x + r.w - 12 - tx;
      if (ui_text_face_width(UI_FACE_T14, detail) > room) {
        static char fit[96];
        ui_ellipsize_to_fit(detail, room, measure_t14, NULL, fit, sizeof(fit));
        detail = fit;
      }
      ui_text_draw_face_centered_v(UI_FACE_T14, tx, r.y + 25, 18, UI_TEXT_3, detail);
    } else {
      ui_text_draw_face_centered_v(UI_FACE_T16, tx, r.y, r.h, UI_TEXT, pk->label(i));
    }
    if (pk->tags && pk->tags[i] != TAG_NONE) {
      const bool rec = pk->tags[i] == TAG_RECOMMENDED;
      const char *t = rec ? TAG_RECOMMENDED_TEXT : TAG_NOT_RECOMMENDED_TEXT;
      const int tw = ui_text_face_width(UI_FACE_T14, t) + 16;
      /* 0.1.27: on the label's line when the row has a detail, so the narrower picker's detail
       * line keeps its whole width. */
      ui_kit_tag(r.x + r.w - 12 - tw, detail && detail[0] ? r.y + 15 : r.y + r.h / 2, rec, t);
    }
  }
  if (picker_count(pk) > f.visible)
    ui_scroll_indicator_draw(f.r.x + f.r.w - 8, f.r.y + f.row_dy, f.visible * UI_HM_LIST_PITCH - 8,
                             picker_count(pk), f.visible, s_picker_first);
}

static void draw_quick(void) {
  draw_sheet_frame();
  const int x = UI_SHEET_X + UI_SHEET_PAD, w = UI_SHEET_W - 2 * UI_SHEET_PAD;
  ui_text_draw_face_centered_v(UI_FACE_T20, x, UI_SHEET_Y + 12, 28, UI_TEXT, QUICK_TITLE);
  char note[96];
  snprintf(note, sizeof(note), "%s \xC2\xB7 %s", s_quick_console, QUICK_NOTE);
  ui_text_draw_face_centered_v(UI_FACE_T14, x, UI_SHEET_Y + 40, 20, UI_TEXT_3, note);
  for (int i = 0; i < QUICK_COUNT; i++) {
    const SettingDef *def = &QUICK_ROWS[i];
    UiRect r = {x, UI_SHEET_ROW_Y + i * UI_HM_LIST_PITCH, w, UI_HM_LIST_ROW_H};
    s_quick_hit[i] = r;
    ui_kit_row(r, def->label, def->value_text ? def->value_text() : NULL, kit_kind(def),
               def->is_on && def->is_on(), !s_picker_open && s_quick_focus == i, false);
  }
  const int by = UI_SHEET_Y + UI_SHEET_H - UI_SHEET_PAD - UI_HM_BTN_H;
  const int bw = (w - UI_SHEET_PAD) / 2;
  UiRect b0 = {x, by, bw, UI_HM_BTN_H};
  UiRect b1 = {x + bw + UI_SHEET_PAD, by, bw, UI_HM_BTN_H};
  s_quick_hit[QUICK_COUNT] = b0;
  s_quick_hit[QUICK_COUNT + 1] = b1;
  ui_kit_button(b0, QUICK_CONNECT, true, !s_picker_open && s_quick_focus == QUICK_COUNT, false);
  ui_kit_button(b1, QUICK_ALL, false, !s_picker_open && s_quick_focus == QUICK_COUNT + 1, false);
}

void ui_settings_overlay_draw(void) {
  if (s_quick_open)
    draw_quick();
  if (s_picker_open)
    draw_picker();
}

/* ============================================================================
 * Input
 * ============================================================================ */

/* The picker takes every input while open; returns nothing (closing stays where it was). */
static void picker_input(const UiInput *in) {
  const SettingPicker *pk = s_picker_def ? s_picker_def->picker : NULL;
  if (!pk) {
    s_picker_open = false;
    return;
  }
  if (ui_touch_tap(in)) {
    for (int v = 0; v < UI_SHEET_ROWS_VISIBLE; v++) {
      if (s_picker_first + v < picker_count(pk) &&
          ui_rect_contains(s_option_hit[v], in->touch.x, in->touch.y)) {
        choose_option(s_picker_first + v);
        return;
      }
    }
    const UiRect fr = picker_frame().r;
    if (!ui_rect_contains(fr, in->touch.x, in->touch.y))
      s_picker_open = false;
    return;
  }
  if ((in->repeat & UI_BTN_UP) && s_picker_focus > 0) {
    s_picker_focus--;
    ui_sound_play(UI_SOUND_MOVE);
  }
  if ((in->repeat & UI_BTN_DOWN) && s_picker_focus + 1 < picker_count(pk)) {
    s_picker_focus++;
    ui_sound_play(UI_SOUND_MOVE);
  }
  if (in->pressed & UI_BTN_CONFIRM) {
    ui_sound_play(UI_SOUND_OPEN);
    choose_option(s_picker_focus);
  } else if (in->pressed & (UI_BTN_CANCEL | UI_BTN_LEFT)) {
    ui_sound_play(UI_SOUND_BACK);
    s_picker_open = false;
  }
}

static void set_tab(int tab) {
  if (s_controller_page || s_tab == UI_SETTINGS_TAB_TESTS || tab == s_tab || !tab_in_bar(tab))
    return;
  s_tab = tab;
  s_armed = NULL;
  build_rows();
  ui_sound_play(UI_SOUND_MOVE);
}

bool ui_settings_page_tap(const UiInput *in) {
  if (!ui_touch_tap(in))
    return false;
  for (int t = 0; t < UI_SETTINGS_TAB_COUNT; t++) {
    if (ui_rect_contains(s_tab_hit[t], in->touch.x, in->touch.y)) {
      set_tab(t);
      return true;
    }
  }
  for (int v = 0; v < UI_HM_LIST_VISIBLE; v++) {
    if (s_first[s_tab] + v < s_row_count &&
        ui_rect_contains(s_row_hit[v], in->touch.x, in->touch.y))
      return true;
  }
  return false;
}

UiSettingsResult ui_settings_page_input(const UiInput *in, UIScreenType *next) {
  build_rows();
  if (s_picker_open) {
    picker_input(in);
    return UI_SETTINGS_STAY;
  }
  /* The logs' card keeps the page until Stop, or a touch outside it. */
  if (ui_log_share_is_open()) {
    const UiRect card = {UI_HM_SIDE_X, UI_HM_BODY_Y, UI_HM_SIDE_W, UI_HM_SIDE_H};
    if ((in->pressed & UI_BTN_CANCEL) ||
        (ui_touch_tap(in) && !ui_rect_contains(card, in->touch.x, in->touch.y))) {
      ui_sound_play(UI_SOUND_BACK);
      ui_log_share_close();
    }
    return UI_SETTINGS_STAY;
  }
  const SettingDef *def = focused_def();
  const bool psn_login = def && def->side == SIDE_PSN && psn_auth_device_login_active();
  if (ui_touch_tap(in)) {
    for (int t = 0; t < UI_SETTINGS_TAB_COUNT; t++) {
      if (ui_rect_contains(s_tab_hit[t], in->touch.x, in->touch.y)) {
        set_tab(t);
        return UI_SETTINGS_STAY;
      }
    }
    for (int v = 0; v < UI_HM_LIST_VISIBLE; v++) {
      const int i = s_first[s_tab] + v;
      if (i < s_row_count && ui_rect_contains(s_row_hit[v], in->touch.x, in->touch.y)) {
        s_focus[s_tab] = i;
        const UIScreenType opened = activate(s_rows[i]);
        if (opened != UI_SCREEN_TYPE_NONE) {
          *next = opened;
          return UI_SETTINGS_SCREEN;
        }
        return UI_SETTINGS_STAY;
      }
    }
    return UI_SETTINGS_STAY;
  }
  const int before = s_focus[s_tab];
  if ((in->repeat & UI_BTN_UP) && s_focus[s_tab] > 0)
    s_focus[s_tab]--;
  if ((in->repeat & UI_BTN_DOWN) && s_focus[s_tab] + 1 < s_row_count)
    s_focus[s_tab]++;
  if (s_focus[s_tab] != before) {
    s_armed = NULL;
    ui_sound_play(UI_SOUND_MOVE);
  }
  /* L and R step through the tabs in the bar (Home handles them on the Controller page). */
  if (in->pressed & UI_BTN_L)
    set_tab(s_tab - 1);
  if (in->pressed & UI_BTN_R)
    set_tab(s_tab + 1);
  if (psn_login && (in->pressed & UI_BTN_CLEAR)) {
    psn_auth_cancel_device_login();
    return UI_SETTINGS_STAY;
  }
  if (in->pressed & UI_BTN_CONFIRM) {
    ui_sound_play(UI_SOUND_OPEN);
    const UIScreenType opened = activate(focused_def());
    if (opened != UI_SCREEN_TYPE_NONE) {
      *next = opened;
      return UI_SETTINGS_SCREEN;
    }
  }
  if (in->pressed & (UI_BTN_CANCEL | UI_BTN_LEFT)) {
    s_armed = NULL;
    ui_sound_play(UI_SOUND_BACK);
    if (s_tab == UI_SETTINGS_TAB_TESTS) {
      s_tab = UI_SETTINGS_TAB_ADVANCED;
      return UI_SETTINGS_STAY;
    }
    return UI_SETTINGS_BACK;
  }
  return UI_SETTINGS_STAY;
}

int ui_settings_page_hints(UiHintItem out[UI_HINT_MAX_ITEMS]) {
  int n = 0;
  if (ui_log_share_is_open()) {
    out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = HINT_STOP};
    return n;
  }
  if (s_picker_open) {
    out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = HINT_CHOOSE};
    out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = HINT_BACK};
    return n;
  }
  build_rows();
  const SettingDef *def = focused_def();
  if (def && !row_is_disabled(def) && !row_is_locked(def) && def->kind != UI_SETTING_INFO) {
    const char *verb = def->kind == UI_SETTING_TOGGLE ? HINT_TOGGLE : HINT_CHANGE;
    if (def->kind == UI_SETTING_ACTION)
      verb = def == &ACCOUNT_ROWS[0] ? psn_row_hint() : (def->hint ? def->hint : "Open");
    out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = verb};
  }
  if (def && def->side == SIDE_PSN && psn_auth_device_login_active())
    out[n++] = (UiHintItem){.action = UI_BTN_CLEAR, .label = HINT_CANCEL_SIGNIN};
  if (s_tab == UI_SETTINGS_TAB_TESTS) {
    out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = HINT_ADVANCED};
    return n;
  }
  out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = HINT_BACK};
  out[n++] = (UiHintItem){.action = UI_BTN_L | UI_BTN_R,
                          .label = s_controller_page ? HINT_SECTIONS : HINT_TABS};
  return n;
}

/* ============================================================================
 * Quick settings
 * ============================================================================ */

void ui_settings_quick_open(const char *console) {
  snprintf(s_quick_console, sizeof(s_quick_console), "%s", console ? console : "");
  s_quick_open = true;
  s_quick_focus = 0;
  s_picker_open = false;
}

bool ui_settings_quick_is_open(void) {
  return s_quick_open;
}

static UiQuickResult quick_run(int item) {
  if (item < QUICK_COUNT) {
    activate(&QUICK_ROWS[item]);
    return UI_QUICK_STAY;
  }
  s_quick_open = false;
  return item == QUICK_COUNT ? UI_QUICK_CONNECT : UI_QUICK_ALL_SETTINGS;
}

UiQuickResult ui_settings_quick_input(const UiInput *in) {
  if (!s_quick_open)
    return UI_QUICK_CLOSE;
  if (s_picker_open) {
    picker_input(in);
    return UI_QUICK_STAY;
  }
  if (ui_touch_tap(in)) {
    for (int i = 0; i < QUICK_COUNT + 2; i++) {
      if (ui_rect_contains(s_quick_hit[i], in->touch.x, in->touch.y)) {
        s_quick_focus = i;
        return quick_run(i);
      }
    }
    if (in->touch.x < UI_SHEET_X) {
      s_quick_open = false;
      return UI_QUICK_CLOSE;
    }
    return UI_QUICK_STAY;
  }
  const int before = s_quick_focus;
  if (in->repeat & UI_BTN_UP) {
    if (s_quick_focus == QUICK_COUNT + 1)
      s_quick_focus = QUICK_COUNT - 1;
    else if (s_quick_focus > 0)
      s_quick_focus--;
  }
  if (in->repeat & UI_BTN_DOWN) {
    if (s_quick_focus < QUICK_COUNT)
      s_quick_focus++;
  }
  if ((in->repeat & UI_BTN_RIGHT) && s_quick_focus == QUICK_COUNT)
    s_quick_focus = QUICK_COUNT + 1;
  if ((in->repeat & UI_BTN_LEFT) && s_quick_focus == QUICK_COUNT + 1)
    s_quick_focus = QUICK_COUNT;
  if (s_quick_focus != before)
    ui_sound_play(UI_SOUND_MOVE);
  if (in->pressed & UI_BTN_CONFIRM) {
    ui_sound_play(UI_SOUND_OPEN);
    return quick_run(s_quick_focus);
  }
  if (in->pressed & UI_BTN_OPTIONS) {
    s_quick_open = false;
    return UI_QUICK_ALL_SETTINGS;
  }
  if (in->pressed & UI_BTN_CANCEL) {
    ui_sound_play(UI_SOUND_BACK);
    s_quick_open = false;
    return UI_QUICK_CLOSE;
  }
  return UI_QUICK_STAY;
}

int ui_settings_quick_hints(UiHintItem out[UI_HINT_MAX_ITEMS]) {
  int n = 0;
  if (s_picker_open) {
    out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = HINT_CHOOSE};
    out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = HINT_BACK};
    return n;
  }
  out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM,
                          .label = s_quick_focus == QUICK_COUNT       ? QUICK_CONNECT
                                   : s_quick_focus == QUICK_COUNT + 1 ? HINT_ALL
                                                                      : HINT_CHANGE};
  out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = HINT_CLOSE};
  out[n++] = (UiHintItem){.action = UI_BTN_OPTIONS, .label = HINT_ALL};
  return n;
}

/* ============================================================================
 * Summary for Home
 * ============================================================================ */

const char *ui_settings_summary(bool internet) {
  static char text[96];
  uint32_t home = 0;
  const uint32_t kbps = latency_policy_start_kbps(context.config.latency_mode, internet,
                                                  context.config.away_bitrate, &home);
  const bool fps30 = host_resolution_forces_30fps(context.config.resolution) ||
                     context.config.fps == CHIAKI_VIDEO_FPS_PRESET_30;
  const unsigned tenths = (unsigned)((kbps + 50u) / 100u);
  char rate[16];
  if (tenths % 10u == 0)
    snprintf(rate, sizeof(rate), "%u", tenths / 10u);
  else
    snprintf(rate, sizeof(rate), "%u.%u", tenths / 10u, tenths % 10u);
  snprintf(text, sizeof(text), "%s \xC2\xB7 %s \xC2\xB7 %s fps \xC2\xB7 %s Mbit/s", profile_text(),
           ui_label_resolution(context.config.resolution), fps30 ? "30" : "60", rate);
  return text;
}
