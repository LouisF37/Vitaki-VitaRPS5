/**
 * @file ui_settings.c
 * @brief The XMB Settings page (SPEC.md section 3.6)
 *
 * Rows are data: SettingDef says what a row is called, what kind it is, what it does, how to read
 * its value and how to change it. A group is a table of rows. Adding a setting means adding a row
 * to its group's table (and, if it has a side effect, the function that applies it).
 */

#include "ui/ui_settings.h"

#include "context.h"
#include "logging.h"
#include "video.h"
#include "ui/ui_hint_row.h"
#include "ui/ui_home.h"
#include "ui/ui_home_detail.h"
#include "ui/ui_input.h"
#include "ui/ui_internal.h"
#include "ui/ui_graphics.h"
#include "ui/ui_shapes.h"
#include "ui/ui_sound.h"
#include "ui/ui_scroll_indicator.h"
#include "ui/ui_setting_list.h"
#include "ui/ui_settings_actions.h"
#include "ui/ui_text.h"
#include "ui/ui_text_wrap.h"
#include "ui/ui_toast.h"
#include "ui/ui_theme.h"
#include "ui/ui_top_bar.h"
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
} SettingPicker;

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
} SettingDef;

typedef struct setting_group_t {
  const SettingDef *rows;
  int count;
} SettingGroup;

/** Index @current moved by @step inside 0..@count-1, wrapping both ways. */
static int wrap_index(int current, int step, int count) {
  return (current + step + count) % count;
}

/* Video */

static const char FPS_LOCK_TAG[] = "1080p limit";
static const char TOAST_FPS_LIMITED[] = "Frame rate set to 30 FPS (1080p limit)";

static const char *quality_text(void) {
  return ui_label_resolution(context.config.resolution);
}

static void quality_change(int step) {
  context.config.resolution = ui_settings_next_resolution(context.config.resolution, step);
  ui_settings_persist_config();
  /* The stored FPS Target is left alone (it applies again below 1080p); say that the stream will
   * not use it, once, when the user lands on the preset that overrides it. */
  if (host_resolution_forces_30fps(context.config.resolution) &&
      context.config.fps == CHIAKI_VIDEO_FPS_PRESET_60) {
    ui_toast_show(TOAST_FPS_LIMITED, UI_TOAST_LOCK);
  }
}

static const char *latency_text(void) {
  return ui_label_latency_mode(context.config.latency_mode);
}

static void latency_change(int step) {
  context.config.latency_mode = (VitaChiakiLatencyMode)wrap_index((int)context.config.latency_mode,
                                                                  step, VITA_LATENCY_MODE_COUNT);
  ui_settings_persist_config();
}

static const char *away_text(void) {
  return ui_label_away_bitrate(context.config.away_bitrate, context.config.latency_mode);
}

/* Auto, then every Latency Mode step from the lowest: index 0 is Auto (VITA_AWAY_BITRATE_AUTO). */
static void away_change(int step) {
  const int index = wrap_index(context.config.away_bitrate + 1, step, VITA_LATENCY_MODE_COUNT + 1);
  context.config.away_bitrate = index - 1;
  ui_settings_persist_config();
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
  ui_settings_persist_config();
}

static bool fill_screen_is_on(void) {
  return context.config.stretch_video;
}

static void fill_screen_change(int step) {
  (void)step;
  context.config.stretch_video = !context.config.stretch_video;
  ui_settings_persist_config();
}

/* Pickers of the Video rows */
static const char NOTE_NEXT_STREAM[] = "Applies to the next stream";
static const char NOTE_AT_ONCE[] = "Applies at once";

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

static int latency_current(void) {
  return (int)context.config.latency_mode;
}
static const char *latency_label(int i) {
  return ui_label_latency_mode((VitaChiakiLatencyMode)i);
}
static const char *const LATENCY_DETAILS[VITA_LATENCY_MODE_COUNT] = {
    "For a weak or busy Wi-Fi",     "", "", "", "The default", "For a strong Wi-Fi",
    "Strong Wi-Fi close to the box"};
static const SettingPicker LATENCY_PICKER = {
    VITA_LATENCY_MODE_COUNT, latency_current, latency_label, LATENCY_DETAILS, NULL,
    NOTE_NEXT_STREAM};

static int away_current(void) {
  return context.config.away_bitrate + 1;
}
static const char *away_label(int i) {
  return ui_label_away_bitrate(i - 1, context.config.latency_mode);
}
static const char *const AWAY_DETAILS[VITA_LATENCY_MODE_COUNT + 1] = {
    "Three quarters of Latency Mode", "", "", "", "", "", "", ""};
static const PickerTag AWAY_TAGS[VITA_LATENCY_MODE_COUNT + 1] = {TAG_RECOMMENDED};
static const SettingPicker AWAY_PICKER = {
    VITA_LATENCY_MODE_COUNT + 1,     away_current, away_label, AWAY_DETAILS, AWAY_TAGS,
    "When playing over the Internet"};

static int fps_current(void) {
  return context.config.fps == CHIAKI_VIDEO_FPS_PRESET_30 ? 0 : 1;
}
static const char *fps_label(int i) {
  return ui_label_fps(i == 0 ? CHIAKI_VIDEO_FPS_PRESET_30 : CHIAKI_VIDEO_FPS_PRESET_60);
}
static const char *const FPS_DETAILS[] = {"Half the pictures", "Smooth, as the console sends it"};
static const SettingPicker FPS_PICKER = {2,           fps_current, fps_label,
                                         FPS_DETAILS, NULL,        NOTE_NEXT_STREAM};

static const SettingDef VIDEO_ROWS[] = {
    {"Quality Preset", UI_SETTING_CHOICE,
     "Video resolution requested from the console. 540p is the Vita's own screen: shown pixel for "
     "pixel, faster to decode and quicker to recover after a loss. 1080p is limited to 30 FPS.",
     NULL, quality_text, quality_change, .picker = &QUALITY_PICKER},
    {"Latency Mode", UI_SETTING_CHOICE,
     "Bitrate on your local network. Higher looks better but needs a stronger connection.", NULL,
     latency_text, latency_change, .picker = &LATENCY_PICKER},
    {"Away Bitrate", UI_SETTING_CHOICE,
     "Bitrate when playing over the Internet. Auto is three quarters of the Latency Mode bitrate.",
     NULL, away_text, away_change, .picker = &AWAY_PICKER},
    {"FPS Target", UI_SETTING_CHOICE, "Frame rate requested from the console.", NULL, fps_text,
     fps_change, fps_is_locked, FPS_LOCK_TAG,
     "Fixed at 30 FPS at 1080p. The Vita cannot decode 1080p any faster, and above about 42 FPS "
     "the picture falls further behind. Choose 720p for 60 FPS.",
     .picker = &FPS_PICKER},
    {"Fill Screen", UI_SETTING_TOGGLE, "Stretch the video to fill the whole screen.",
     fill_screen_is_on, NULL, fill_screen_change},
};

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

static const SettingDef NETWORK_ROWS[] = {
    {"Auto Discovery", UI_SETTING_TOGGLE,
     "Find consoles on your network automatically. Takes effect the next time the app starts.",
     auto_discovery_is_on, NULL, auto_discovery_change},
    {"Enable PSN Internet Mode", UI_SETTING_TOGGLE,
     "Connect to your consoles over the internet with your PSN account.", psn_internet_is_on, NULL,
     psn_internet_change},
};

/* Display */

static bool show_latency_is_on(void) {
  return context.config.show_latency;
}

static void show_latency_change(int step) {
  (void)step;
  context.config.show_latency = !context.config.show_latency;
  ui_settings_persist_config();
}

static bool network_alerts_is_on(void) {
  return context.config.show_network_indicator;
}

static void network_alerts_change(int step) {
  (void)step;
  context.config.show_network_indicator = !context.config.show_network_indicator;
  ui_settings_persist_config();
  if (!context.config.show_network_indicator)
    vitavideo_hide_poor_net_indicator();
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
  switch (context.config.display_mode) {
    case VITA_DISPLAY_MODE_SMOOTH:
      return "Smooth";
    case VITA_DISPLAY_MODE_LOWEST:
      return "Lowest Latency";
    default:
      return "Current";
  }
}

/* VitaPlay beta 1: the UI thread reads the mode on every stream pass, so storing it applies it. */
static void display_mode_change(int step) {
  context.config.display_mode =
      wrap_index(context.config.display_mode, step, VITA_DISPLAY_MODE_COUNT);
  ui_settings_persist_config();
}

static int display_mode_current(void) {
  return context.config.display_mode;
}
static const char *display_mode_label(int i) {
  return i == VITA_DISPLAY_MODE_SMOOTH   ? "Smooth"
         : i == VITA_DISPLAY_MODE_LOWEST ? "Lowest Latency"
                                         : "Current";
}
static const char *const DISPLAY_MODE_DETAILS[VITA_DISPLAY_MODE_COUNT] = {
    [VITA_DISPLAY_MODE_SMOOTH] = "Every picture, one per refresh",
    [VITA_DISPLAY_MODE_LOWEST] = "The newest picture at once",
};
static const PickerTag DISPLAY_MODE_TAGS[VITA_DISPLAY_MODE_COUNT] = {[VITA_DISPLAY_MODE_SMOOTH] =
                                                                         TAG_RECOMMENDED};
static const SettingPicker DISPLAY_MODE_PICKER = {VITA_DISPLAY_MODE_COUNT, display_mode_current,
                                                  display_mode_label,      DISPLAY_MODE_DETAILS,
                                                  DISPLAY_MODE_TAGS,       NOTE_AT_ONCE};

static const SettingDef DISPLAY_ROWS[] = {
    {"Display Mode", UI_SETTING_CHOICE,
     "How pictures reach the screen. Current: as VitaRPS5. Smooth: every picture, one per refresh. "
     "Lowest Latency: the newest picture at once. Also in the stream menu (L+R+Start).",
     NULL, display_mode_text, display_mode_change, .picker = &DISPLAY_MODE_PICKER},
    {"Show Latency", UI_SETTING_TOGGLE,
     "Show pictures shown per second, the real delay (a picture's first packet to the screen) "
     "and the bitrate during the stream.",
     show_latency_is_on, NULL, show_latency_change},
    {"Show Network Alerts", UI_SETTING_TOGGLE, "Show a badge when the connection becomes unstable.",
     network_alerts_is_on, NULL, network_alerts_change},
    {"Show Exit Shortcut Hint", UI_SETTING_TOGGLE,
     "Show how to open the stream menu (L + R + Start) when the stream starts.", exit_hint_is_on,
     NULL, exit_hint_change},
    {"Show Button Hints", UI_SETTING_TOGGLE, "Show the button hints along the bottom of menus.",
     button_hints_is_on, NULL, button_hints_change},
};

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

static const SettingDef APPEARANCE_ROWS[] = {
    {"Background", UI_SETTING_CHOICE,
     "The picture behind every menu: Light, or Legacy VitaRPS5's waves.", NULL, background_text,
     background_change, .picker = &BACKGROUND_PICKER},
    {"Theme", UI_SETTING_CHOICE, "Colour of the background and highlights. Text stays the same.",
     NULL, theme_text, theme_change, .picker = &THEME_PICKER},
    {"Animations", UI_SETTING_TOGGLE,
     "Let the background move. Off holds it still. Nothing moves during a stream either way.",
     animation_is_on, NULL, animation_change},
    {"Navigation Sounds", UI_SETTING_TOGGLE,
     "Short, quiet sounds when you move, open and go back in the menus. Never during a stream.",
     ui_sounds_is_on, NULL, ui_sounds_change},
};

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

static const SettingDef CONTROLS_ROWS[] = {
    {"Microphone", UI_SETTING_TOGGLE,
     "Send the Vita microphone to the console. Takes effect the next time a stream starts.",
     microphone_is_on, NULL, microphone_change},
    {"Display mic button on-screen", UI_SETTING_TOGGLE,
     "Show a small mic button at the bottom of the stream. Tap it to mute or unmute. It stays "
     "faint until you touch it.",
     mic_button_is_on, NULL, mic_button_change, .is_disabled = mic_button_is_disabled,
     .disabled_description = "Turn Microphone on to use this. Your choice is kept."},
    {"Circle Button Confirm", UI_SETTING_TOGGLE,
     "Use Circle to confirm and Cross to go back, on every screen.", circle_confirm_is_on, NULL,
     circle_confirm_change},
    {"Motion Deadband", UI_SETTING_TOGGLE,
     "Ignore small movements of the motion sensor. Applies from the next stream.",
     motion_deadband_is_on, NULL, motion_deadband_change},
};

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

static const SettingDef ADVANCED_ROWS[] = {
    {"Long Decode Queue", UI_SETTING_TOGGLE,
     "Let up to 1 s of frames wait for the decoder, so the frames of a Wi-Fi freeze are not thrown "
     "away. Applies from the next stream.",
     long_queue_is_on, NULL, long_queue_change},
    {"Spaced Decoder Calls", UI_SETTING_TOGGLE,
     "Feed the decoder at least 10 ms apart unless 3 frames wait. The decoder then keeps fewer "
     "pictures back.",
     spaced_calls_is_on, NULL, spaced_calls_change},
    {"Two-Step Decoder (Test)", UI_SETTING_TOGGLE,
     "At 720p and below, take each picture out as soon as it is ready. Falls back to the usual "
     "decoder if refused. From the next stream; restart VitaPlay after turning it off.",
     two_step_is_on, NULL, two_step_change},
    {"Loss Reports", UI_SETTING_CHOICE,
     "What VitaPlay tells the PS5 about lost packets. The PS5 lowers its bitrate on each report "
     "and raises it slowly; Sustained only hides short Wi-Fi accidents. Also in the stream menu.",
     NULL, loss_reports_text, loss_reports_change, .picker = &LOSS_REPORTS_PICKER},
    {"Auto Relaunch", UI_SETTING_TOGGLE,
     "Reconnect when the PS5 has kept its bitrate under the threshold below for 60 s while the "
     "Wi-Fi is fine (signal 50 % or more, under 0.5 % loss). At most once every 5 minutes.",
     auto_relaunch_is_on, NULL, auto_relaunch_change},
    {"Auto Relaunch Threshold", UI_SETTING_CHOICE,
     "Auto Relaunch reconnects when the PS5's bitrate stays under this share of its start. "
     "60 and 70 % relaunch sooner.",
     NULL, relaunch_pct_text, relaunch_pct_change, .picker = &RELAUNCH_PCT_PICKER},
    {"Heartbeat Reply", UI_SETTING_TOGGLE,
     "Answer the PS5's heartbeats at once, so it measures the real round trip (4 ms instead of "
     "about 100 at home). Its bitrate then holds better.",
     heartbeat_reply_is_on, NULL, heartbeat_reply_change},
    {"Smooth Catch-up", UI_SETTING_TOGGLE,
     "In Smooth, drop the oldest picture when two have waited for 20 refreshes in a row, so the "
     "picture does not stay one refresh late.",
     smooth_catchup_is_on, NULL, smooth_catchup_change},
    {"Faster Input", UI_SETTING_TOGGLE,
     "Send button and stick changes 4 ms apart at least, instead of 8.", faster_input_is_on, NULL,
     faster_input_change},
    {"Frame Records", UI_SETTING_TOGGLE,
     "Write one line per frame in the session log. Turn off to measure what the log costs.",
     frame_records_is_on, NULL, frame_records_change},
    {"Clamp Soft Restart Bitrate", UI_SETTING_TOGGLE,
     "Limit the bitrate when the stream restarts after packet loss.", clamp_restart_is_on, NULL,
     clamp_restart_change},
    {"Motion during loss (artifacts) (Experimental)", UI_SETTING_TOGGLE,
     "Keep motion going while packets are lost. May show visual artifacts.",
     motion_during_loss_is_on, NULL, motion_during_loss_change},
    {"Enable Logging", UI_SETTING_TOGGLE, "Write diagnostic logs on the Vita for troubleshooting.",
     logging_is_on, NULL, logging_change},
};

/** Groups, in the order of Home's Settings list. */
static const SettingGroup GROUPS[UI_SETTINGS_GROUP_COUNT] = {
    [UI_SETTINGS_GROUP_VIDEO] = {VIDEO_ROWS, (int)(sizeof(VIDEO_ROWS) / sizeof(VIDEO_ROWS[0]))},
    [UI_SETTINGS_GROUP_NETWORK] = {NETWORK_ROWS,
                                   (int)(sizeof(NETWORK_ROWS) / sizeof(NETWORK_ROWS[0]))},
    [UI_SETTINGS_GROUP_DISPLAY] = {DISPLAY_ROWS,
                                   (int)(sizeof(DISPLAY_ROWS) / sizeof(DISPLAY_ROWS[0]))},
    [UI_SETTINGS_GROUP_APPEARANCE] = {APPEARANCE_ROWS,
                                      (int)(sizeof(APPEARANCE_ROWS) / sizeof(APPEARANCE_ROWS[0]))},
    [UI_SETTINGS_GROUP_CONTROLS] = {CONTROLS_ROWS,
                                    (int)(sizeof(CONTROLS_ROWS) / sizeof(CONTROLS_ROWS[0]))},
    [UI_SETTINGS_GROUP_ADVANCED] = {ADVANCED_ROWS,
                                    (int)(sizeof(ADVANCED_ROWS) / sizeof(ADVANCED_ROWS[0]))},
};

static const char *const GROUP_NAMES[UI_SETTINGS_GROUP_COUNT] = {
    "Video", "Network", "Display", "Appearance", "Controls", "Advanced"};

/* Copy */
static const char HINT_MOVE[] = "Move";
static const char HINT_TOGGLE[] = "Toggle";
static const char HINT_CHANGE[] = "Change";
static const char HINT_CHOOSE[] = "Choose";
static const char HINT_GROUP[] = "Group";
static const char HINT_BACK[] = "Back";
static const char TAG_RECOMMENDED_TEXT[] = "Recommended";
static const char TAG_NOT_RECOMMENDED_TEXT[] = "Not recommended";

/* ============================================================================
 * State
 * ============================================================================ */

static int s_group = 0;
static int s_focus[UI_SETTINGS_GROUP_COUNT]; /* each tab remembers its row */
static int s_first = 0;                      /* first row in view */
/* The value picker (a sheet on the right) for the focused choice row. */
static bool s_picker_open = false;
static int s_picker_focus = 0;
static int s_picker_first = 0;
/** Description of the focused row, wrapped once when the focus changes. */
static UiWrapped s_desc;
static int s_desc_group = -1;
static int s_desc_row = -1;
static bool s_desc_locked = false;
static bool s_desc_disabled = false;
static UiHintLayout s_hints;
static UiRect s_tab_hit[UI_SETTINGS_GROUP_COUNT];
static UiRect s_row_hit[UI_ST_ROWS_VISIBLE];
static UiRect s_option_hit[UI_ST_PICK_VISIBLE];

/* ============================================================================
 * Rows and description
 * ============================================================================ */

static bool row_is_disabled(const SettingDef *def) {
  return def->is_disabled && def->is_disabled();
}

static bool row_is_locked(const SettingDef *def) {
  return def->is_locked && def->is_locked();
}

static const SettingDef *focused_def(void) {
  const SettingGroup *g = &GROUPS[s_group];
  return g->count > 0 ? &g->rows[s_focus[s_group]] : NULL;
}

static int measure_description(const char *text, void *ctx) {
  (void)ctx;
  return ui_text_face_width(UI_FACE_T14, text);
}

static void update_description(void) {
  const SettingDef *def = focused_def();
  const bool locked = def && row_is_locked(def);
  const bool disabled = def && row_is_disabled(def);
  if (s_desc_group == s_group && s_desc_row == s_focus[s_group] && s_desc_locked == locked &&
      s_desc_disabled == disabled)
    return;
  s_desc_group = s_group;
  s_desc_row = s_focus[s_group];
  s_desc_locked = locked;
  s_desc_disabled = disabled;
  const char *text = "";
  if (def) {
    if (locked && def->lock_description)
      text = def->lock_description;
    else if (disabled && def->disabled_description)
      text = def->disabled_description;
    else
      text = def->description;
  }
  ui_text_wrap(text, UI_ST_W - 2 * UI_ST_TEXT_X, measure_description, NULL, &s_desc);
}

/* ============================================================================
 * Setup
 * ============================================================================ */

void ui_settings_init(void) {
  s_hints.count = 0;
  ui_settings_open(UI_SETTINGS_GROUP_VIDEO);
}

void ui_settings_open(int group) {
  if (group < 0 || group >= UI_SETTINGS_GROUP_COUNT)
    group = UI_SETTINGS_GROUP_VIDEO;
  s_group = group;
  s_picker_open = false;
  s_hints.count = 0;
  s_desc_group = -1;
}

/* ============================================================================
 * Input
 * ============================================================================ */

static void set_group(int group) {
  if (group < 0 || group >= UI_SETTINGS_GROUP_COUNT || group == s_group)
    return;
  s_group = group;
  s_first = 0;
}

static void open_picker(const SettingDef *def) {
  s_picker_open = true;
  s_picker_focus = def->picker->current();
  s_picker_first = 0;
}

/* Cross (or a tap) on the focused row: toggle, open the picker, or step a choice without one. */
static void activate_row(void) {
  const SettingDef *def = focused_def();
  if (!def || row_is_disabled(def) || row_is_locked(def))
    return;
  if (def->kind == UI_SETTING_CHOICE && def->picker) {
    open_picker(def);
    return;
  }
  if (def->change)
    def->change(1);
}

static void choose_option(int i) {
  const SettingDef *def = focused_def();
  s_picker_open = false;
  if (!def || !def->picker)
    return;
  const int cur = def->picker->current();
  if (i != cur)
    def->change(i - cur);
}

/** Returns true when the page should go back to Home. */
static bool picker_input(const UiInput *in) {
  const SettingPicker *pk = focused_def() ? focused_def()->picker : NULL;
  if (!pk) {
    s_picker_open = false;
    return false;
  }
  if (ui_touch_tap(in)) {
    for (int v = 0; v < UI_ST_PICK_VISIBLE; v++) {
      if (s_picker_first + v < pk->count &&
          ui_rect_contains(s_option_hit[v], in->touch.x, in->touch.y)) {
        choose_option(s_picker_first + v);
        return false;
      }
    }
    if (in->touch.x < UI_ST_PICK_X)
      s_picker_open = false;
    return false;
  }
  if ((in->repeat & UI_BTN_UP) && s_picker_focus > 0)
    s_picker_focus--;
  if ((in->repeat & UI_BTN_DOWN) && s_picker_focus + 1 < pk->count)
    s_picker_focus++;
  if (in->pressed & UI_BTN_CONFIRM)
    choose_option(s_picker_focus);
  else if (in->pressed & (UI_BTN_CANCEL | UI_BTN_LEFT))
    s_picker_open = false;
  return false;
}

static bool page_input(const UiInput *in) {
  const SettingGroup *g = &GROUPS[s_group];
  if (ui_touch_tap(in)) {
    for (int t = 0; t < UI_SETTINGS_GROUP_COUNT; t++) {
      if (ui_rect_contains(s_tab_hit[t], in->touch.x, in->touch.y)) {
        set_group(t);
        return false;
      }
    }
    for (int v = 0; v < UI_ST_ROWS_VISIBLE; v++) {
      if (s_first + v < g->count && ui_rect_contains(s_row_hit[v], in->touch.x, in->touch.y)) {
        s_focus[s_group] = s_first + v;
        activate_row();
        return false;
      }
    }
    return false;
  }
  const int before_row = s_focus[s_group], before_group = s_group;
  if ((in->repeat & UI_BTN_UP) && s_focus[s_group] > 0)
    s_focus[s_group]--;
  if ((in->repeat & UI_BTN_DOWN) && s_focus[s_group] + 1 < g->count)
    s_focus[s_group]++;
  if (in->pressed & UI_BTN_L)
    set_group(s_group - 1);
  if (in->pressed & UI_BTN_R)
    set_group(s_group + 1);
  if (s_group != before_group || s_focus[s_group] != before_row)
    ui_sound_play(UI_SOUND_MOVE);
  if (in->pressed & UI_BTN_CONFIRM) {
    ui_sound_play(UI_SOUND_OPEN);
    activate_row();
  }
  const bool back = (in->pressed & (UI_BTN_CANCEL | UI_BTN_LEFT)) != 0;
  if (back)
    ui_sound_play(UI_SOUND_BACK);
  return back;
}

/* ============================================================================
 * Draw
 * ============================================================================ */

static void draw_tabs(void) {
  const int lw = ui_hint_row_glyph_width(UI_BTN_L);
  int x = UI_ST_X;
  ui_hint_row_glyph_draw(UI_BTN_L, x, UI_ST_TAB_Y, UI_ST_TAB_H, UI_TEXT_3);
  x += lw + UI_ST_TAB_GAP;
  for (int t = 0; t < UI_SETTINGS_GROUP_COUNT; t++) {
    const int w = ui_text_face_width(UI_FACE_T16, GROUP_NAMES[t]) + 2 * UI_ST_TAB_PAD;
    UiRect r = {x, UI_ST_TAB_Y, w, UI_ST_TAB_H};
    s_tab_hit[t] = r;
    if (t == s_group)
      ui_shape9_draw(UI_SHAPE9_SM, r, UI_ST_TAB_FILL);
    ui_text_draw_face_centered_v(UI_FACE_T16, x + UI_ST_TAB_PAD, r.y, r.h,
                                 t == s_group ? UI_TEXT : UI_TEXT_3, GROUP_NAMES[t]);
    x += w + UI_ST_TAB_GAP;
  }
  ui_hint_row_glyph_draw(UI_BTN_R, x, UI_ST_TAB_Y, UI_ST_TAB_H, UI_TEXT_3);
}

static void draw_switch(int right, int y, int h, bool on, bool dim) {
  const int w = UI_ST_SWITCH_W;
  const int x = right - w;
  const int ty = y + (h - 24) / 2;
  uint32_t track = on ? UI_ACCENT : UI_WHITE_PCT(18);
  if (dim)
    track = ui_color_scale_alpha(track, 0.5f);
  ui_shape3_draw(UI_SHAPE3_PILL_24, x, ty, w, track);
  ui_draw_circle(on ? x + w - 12 : x + 12, ty + 12, 9, UI_TEXT);
}

static void draw_rows(void) {
  const SettingGroup *g = &GROUPS[s_group];
  const int focus = s_focus[s_group];
  if (focus < s_first)
    s_first = focus;
  if (focus >= s_first + UI_ST_ROWS_VISIBLE)
    s_first = focus - UI_ST_ROWS_VISIBLE + 1;
  for (int v = 0; v < UI_ST_ROWS_VISIBLE; v++) {
    const int i = s_first + v;
    s_row_hit[v] = (UiRect){0, 0, 0, 0};
    if (i >= g->count)
      continue;
    const SettingDef *def = &g->rows[i];
    UiRect r = {UI_ST_X, UI_ST_ROW_Y + v * UI_ST_ROW_PITCH, UI_ST_W, UI_ST_ROW_H};
    s_row_hit[v] = r;
    const bool focused = i == focus && !s_picker_open;
    const bool dim = row_is_disabled(def);
    ui_shape9_draw(UI_SHAPE9_LG, r, focused ? UI_HM_CARD_FOCUS_FILL : UI_HM_CARD_FILL);
    ui_shape9_draw(UI_SHAPE9_LG_BORDER, r, UI_HM_CARD_BORDER);
    if (focused) {
      const int gg = UI_FOCUS_RING_GAP + UI_FOCUS_RING_W;
      ui_shape9_draw(UI_SHAPE9_FOCUS, (UiRect){r.x - gg, r.y - gg, r.w + 2 * gg, r.h + 2 * gg},
                     UI_HM_FOCUS_RING);
    }
    const uint32_t text = dim ? UI_TEXT_3 : UI_TEXT;
    ui_text_draw_face_centered_v(UI_FACE_T16, r.x + UI_ST_TEXT_X, r.y, r.h, text, def->label);
    const int right = r.x + r.w - UI_ST_TEXT_X;
    if (def->kind == UI_SETTING_TOGGLE) {
      draw_switch(right, r.y, r.h, def->is_on && def->is_on(), dim);
      continue;
    }
    const char *value = def->value_text ? def->value_text() : "";
    if (row_is_locked(def)) {
      char locked[64];
      snprintf(locked, sizeof(locked), "%s  (%s)", value, def->lock_tag ? def->lock_tag : "");
      const int w = ui_text_face_width(UI_FACE_T16, locked);
      ui_text_draw_face_centered_v(UI_FACE_T16, right - w, r.y, r.h, UI_TEXT_3, locked);
      continue;
    }
    const int cw = ui_text_face_width(UI_FACE_T16, ">");
    ui_text_draw_face_centered_v(UI_FACE_T16, right - cw, r.y, r.h, UI_TEXT_3, ">");
    const int w = ui_text_face_width(UI_FACE_T16, value);
    ui_text_draw_face_centered_v(UI_FACE_T16, right - cw - 12 - w, r.y, r.h,
                                 dim ? UI_TEXT_3 : UI_TEXT_2, value);
  }
  if (g->count > UI_ST_ROWS_VISIBLE)
    ui_scroll_indicator_draw(UI_ST_X + UI_ST_W + 8, UI_ST_ROW_Y,
                             UI_ST_ROWS_VISIBLE * UI_ST_ROW_PITCH - (UI_ST_ROW_PITCH - UI_ST_ROW_H),
                             g->count, UI_ST_ROWS_VISIBLE, s_first);
}

static void draw_description(void) {
  if (ui_toast_active() || s_desc.count == 0)
    return;
  UiRect r = {UI_ST_X, UI_ST_DESC_Y, UI_ST_W, UI_ST_DESC_H};
  ui_shape9_draw(UI_SHAPE9_LG, r, UI_HM_CARD_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, r, UI_HM_CARD_BORDER);
  for (int i = 0; i < s_desc.count && i < 3; i++)
    ui_text_draw_face_centered_v(UI_FACE_T14, r.x + UI_ST_TEXT_X, r.y + 10 + i * 20, 20, UI_TEXT_2,
                                 s_desc.lines[i]);
}

static void draw_tag(int right, int cy, PickerTag tag) {
  if (tag == TAG_NONE)
    return;
  const char *text = tag == TAG_RECOMMENDED ? TAG_RECOMMENDED_TEXT : TAG_NOT_RECOMMENDED_TEXT;
  const int w = ui_text_face_width(UI_FACE_T14, text) + 20;
  const uint32_t fill =
      tag == TAG_RECOMMENDED ? ui_color_scale_alpha(UI_OK, 0.18f) : UI_WHITE_PCT(10);
  ui_shape3_draw(UI_SHAPE3_PILL_24, right - w, cy - 12, w, fill);
  ui_text_draw_face_centered_v(UI_FACE_T14, right - w + 10, cy - 12, 24,
                               tag == TAG_RECOMMENDED ? UI_OK : UI_TEXT_3, text);
}

static void draw_picker(void) {
  const SettingDef *def = focused_def();
  if (!def || !def->picker)
    return;
  const SettingPicker *pk = def->picker;
  vita2d_draw_rectangle(0, 0, VITA_WIDTH, VITA_HEIGHT, UI_ST_PICK_SCRIM);
  vita2d_draw_rectangle((float)UI_ST_PICK_X, 0, (float)(VITA_WIDTH - UI_ST_PICK_X), VITA_HEIGHT,
                        UI_ST_PICK_FILL);
  vita2d_draw_rectangle((float)UI_ST_PICK_X, 0, 1.0f, VITA_HEIGHT, UI_HM_CARD_BORDER);
  const int x = UI_ST_PICK_X + 24;
  const int w = VITA_WIDTH - UI_ST_PICK_X - 48;
  ui_text_draw_face_centered_v(UI_FACE_T28, x, 56, 40, UI_TEXT, def->label);
  char note[64];
  snprintf(note, sizeof(note), "%s \xC2\xB7 %s", GROUP_NAMES[s_group], pk->note ? pk->note : "");
  ui_text_draw_face_centered_v(UI_FACE_T14, x, 96, 20, UI_TEXT_3, note);
  if (s_picker_focus < s_picker_first)
    s_picker_first = s_picker_focus;
  if (s_picker_focus >= s_picker_first + UI_ST_PICK_VISIBLE)
    s_picker_first = s_picker_focus - UI_ST_PICK_VISIBLE + 1;
  const int current = pk->current();
  for (int v = 0; v < UI_ST_PICK_VISIBLE; v++) {
    const int i = s_picker_first + v;
    s_option_hit[v] = (UiRect){0, 0, 0, 0};
    if (i >= pk->count)
      continue;
    UiRect r = {x, UI_ST_PICK_Y + v * UI_ST_PICK_PITCH, w, UI_ST_PICK_H};
    s_option_hit[v] = r;
    const bool focused = i == s_picker_focus;
    ui_shape9_draw(UI_SHAPE9_LG, r, focused ? UI_HM_CARD_FOCUS_FILL : UI_HM_CARD_FILL);
    ui_shape9_draw(UI_SHAPE9_LG_BORDER, r, UI_HM_CARD_BORDER);
    if (focused) {
      const int gg = UI_FOCUS_RING_GAP + UI_FOCUS_RING_W;
      ui_shape9_draw(UI_SHAPE9_FOCUS, (UiRect){r.x - gg, r.y - gg, r.w + 2 * gg, r.h + 2 * gg},
                     UI_HM_FOCUS_RING);
    }
    if (i == current)
      ui_draw_circle(r.x + 24, r.y + r.h / 2, 5, UI_ACCENT);
    const char *detail = pk->details ? pk->details[i] : NULL;
    if (detail && detail[0]) {
      ui_text_draw_face_centered_v(UI_FACE_T16, r.x + 44, r.y + 6, 24, UI_TEXT, pk->label(i));
      ui_text_draw_face_centered_v(UI_FACE_T14, r.x + 44, r.y + 30, 20, UI_TEXT_3, detail);
    } else {
      ui_text_draw_face_centered_v(UI_FACE_T16, r.x + 44, r.y, r.h, UI_TEXT, pk->label(i));
    }
    if (pk->tags)
      draw_tag(r.x + r.w - 12, r.y + r.h / 2, pk->tags[i]);
  }
  if (pk->count > UI_ST_PICK_VISIBLE)
    ui_scroll_indicator_draw(VITA_WIDTH - 14, UI_ST_PICK_Y, UI_ST_PICK_VISIBLE * UI_ST_PICK_PITCH,
                             pk->count, UI_ST_PICK_VISIBLE, s_picker_first);
}

static int build_hints(UiHintItem out[UI_HINT_MAX_ITEMS]) {
  int n = 0;
  out[n++] = (UiHintItem){.action = UI_BTN_UP | UI_BTN_DOWN, .label = HINT_MOVE};
  if (s_picker_open) {
    out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = HINT_CHOOSE};
    out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = HINT_BACK};
    return n;
  }
  const SettingDef *def = focused_def();
  if (def && !row_is_disabled(def) && !row_is_locked(def))
    out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM,
                            .label = def->kind == UI_SETTING_TOGGLE ? HINT_TOGGLE : HINT_CHANGE};
  out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = HINT_BACK};
  out[n++] = (UiHintItem){.action = UI_BTN_L | UI_BTN_R, .label = HINT_GROUP};
  return n;
}

/* ============================================================================
 * Frame
 * ============================================================================ */

UIScreenType ui_settings_frame(void) {
  UiInput in = *ui_input_snapshot();
  const uint32_t tapped = ui_hint_row_tap(&s_hints, &in);
  if (tapped) {
    in.pressed |= tapped;
    in.repeat |= tapped & UI_BTN_DPAD;
    in.touch.pressed = false;
    in.touch.released = false;
    in.touch.down = false;
  }
  const bool back = s_picker_open ? picker_input(&in) : page_input(&in);
  update_description();

  ui_top_bar_draw(NULL);
  draw_tabs();
  draw_rows();
  draw_description();
  if (s_picker_open)
    draw_picker();

  UiHintItem hints[UI_HINT_MAX_ITEMS];
  const int hint_count = build_hints(hints);
  ui_hint_row_layout(&s_hints, hints, hint_count);
  ui_hint_row_draw(&s_hints);
  ui_toast_draw();

  if (!back)
    return UI_SCREEN_TYPE_SETTINGS;
  ui_home_select_settings_group(s_group);
  return UI_SCREEN_TYPE_MAIN;
}
