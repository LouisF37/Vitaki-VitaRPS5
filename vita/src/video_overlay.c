#include "video_overlay.h"

#include "auto_test_run.h"
#include "context.h"
#include "debug_tools.h"
#include "host.h"
#include "host_input.h"
#include "host_metrics.h"
#include "latency_policy.h"
#include "quick_menu.h"
#include "route_plan.h"
#include "stream_alert.h"
#include "ui.h"
#include "ui/ui_component.h"
#include "ui/ui_hint_row.h"
#include "ui/ui_chrome_layout.h"
#include "ui/ui_draw_stats.h"
#include "ui/ui_kit.h"
#include "ui/ui_mic.h"
#include "ui/ui_pill.h"
#include "ui/ui_shapes.h"
#include "ui/ui_stream_stats.h"
#include "ui/ui_theme.h"
#include "ui/ui_text.h"
#include "ui/ui_value_labels.h"
#include "video.h"
#include "vita_battery.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <psp2/kernel/processmgr.h>
#include <psp2/rtc.h>
#include <vita2d.h>

enum {
  SCREEN_WIDTH = 960,
  SCREEN_HEIGHT = 544,
};

/* A link that was late says so this long after: the pictures it held come back in a burst. */
#define BEHIND_KEEP_US (3ULL * 1000000ULL)

static uint64_t stream_exit_hint_start_us = 0;

/* VitaPlay 0.1.33, direct display: the still panels are drawn square and opaque, and these say what
 * the last frame drawn held: a number that changes with the text, 0 for no panel, and the place. */
static bool panels_still = false;
static uint64_t stats_drawn = 0, measure_drawn = 0;
static UiRect stats_drawn_rect, measure_drawn_rect;

static void draw_panel_box(UiRect box) {
  if (panels_still)
    vita2d_draw_rectangle(box.x, box.y, box.w, box.h, UI_OVERLAY_FILL | 0xFF000000u);
  else
    ui_shape9_draw(UI_SHAPE9_LG, box, UI_OVERLAY_FILL);
}

/* ============================================================================
 * The alerts (stream_alert.h; VitaPlay 0.1.30, mock-up 06)
 * ============================================================================ */

#define ALERT_X 24
#define ALERT_Y 472
#define ALERT_H UI_SHAPE_H_ALERT
#define ALERT_PAD 16
#define ALERT_GAP 12

static StreamAlerts alerts;
static uint64_t alerts_tick_us = 0;
static int alert_title_w = 0;
static int alert_text_w = 0;

static bool menu_is_open(void) {
  int selected = 0;
  bool confirm_quit = false;
  return host_input_quick_menu(&selected, &confirm_quit);
}

bool vitavideo_overlay_menu_open(void) {
  return menu_is_open();
}

/* Once a second: what is true now, and the alert it calls for. Its widths are measured once. */
static void alerts_update(uint64_t now_us) {
  if (alerts_tick_us != 0 && now_us - alerts_tick_us < 1000000ULL)
    return;
  alerts_tick_us = now_us;
  const VitaBattery battery = vita_battery_read();
  const StreamAlertFacts facts = {
      .network = context.config.show_network_indicator,
      .losing = now_us < context.stream.loss_alert_until_us,
      .internet = route_is_internet(context.stream.last_route),
      .quality_drop = now_us < context.stream.quality_drop_until_us,
      .behind = host_metrics_link_in_trouble(BEHIND_KEEP_US),
      .lowered_kbps = context.stream.stream_start_cause == HOST_START_LATE_LINK
                          ? (int)context.stream.held_kbps
                          : 0,
      .wifi_percent = (int)context.stream.wifi_rssi,
      .incoming_fps = (int)context.stream.measured_incoming_fps,
      .target_fps = (int)(context.stream.target_fps ? context.stream.target_fps
                                                    : context.stream.negotiated_fps),
      .battery_percent = battery.percent,
      .battery_minutes = battery.minutes_left,
      .charging = battery.charging,
  };
  const StreamAlert before = alerts.shown;
  const StreamAlert now = stream_alerts_tick(&alerts, &facts, now_us / 1000ULL);
  if (now == STREAM_ALERT_NONE || now == before)
    return;
  alert_title_w = ui_text_face_width(UI_FACE_T16, alerts.title);
  alert_text_w = ui_text_face_width(UI_FACE_T14, alerts.text);
  LOGD("ALERT/SHOWN kind=%d wifi=%d fps=%d battery=%d late_ms=%u", (int)now, facts.wifi_percent,
       facts.incoming_fps, facts.battery_percent, (unsigned)context.stream.late_ms);
}

/* The pill at the bottom left; it fades over its last half second. The menu covers its place. */
static void draw_alert(void) {
  const uint64_t now_us = sceKernelGetProcessTimeWide();
  alerts_update(now_us);
  const uint64_t now_ms = now_us / 1000ULL;
  if (alerts.shown == STREAM_ALERT_NONE || now_ms >= alerts.until_ms || menu_is_open())
    return;
  const uint64_t left = alerts.until_ms - now_ms;
  ui_layer_set_alpha(left < 500 ? (float)left / 500.0f : 1.0f);
  const int w =
      ALERT_PAD + 8 + ALERT_GAP + alert_title_w + ALERT_GAP + alert_text_w + ALERT_PAD + 4;
  ui_shape3_draw(UI_SHAPE3_PILL_40, ALERT_X, ALERT_Y, w, UI_OVERLAY_FILL);
  const bool battery =
      alerts.shown == STREAM_ALERT_BATTERY_LOW || alerts.shown == STREAM_ALERT_BATTERY_EMPTY;
  int x = ALERT_X + ALERT_PAD;
  ui_kit_dot(x + 4, ALERT_Y + ALERT_H / 2, battery ? UI_ERR : UI_WARN);
  x += 8 + ALERT_GAP;
  ui_text_draw_face_centered_v(UI_FACE_T16, x, ALERT_Y, ALERT_H, UI_TEXT, alerts.title);
  x += alert_title_w + ALERT_GAP;
  ui_text_draw_face_centered_v(UI_FACE_T14, x, ALERT_Y, ALERT_H, UI_TEXT_3, alerts.text);
  ui_layer_set_alpha(1.0f);
}

/* VitaPlay 0.1.31: the end of an automatic test, at the place of the alerts. */
static void draw_auto_test_notice(void) {
  const char *text = auto_test_run_notice();
  if (!text || menu_is_open())
    return;
  const int w = 2 * ALERT_PAD + ui_text_face_width(UI_FACE_T16, text) + 4;
  ui_shape3_draw(UI_SHAPE3_PILL_40, ALERT_X, ALERT_Y, w, UI_OVERLAY_FILL);
  ui_text_draw_face_centered_v(UI_FACE_T16, ALERT_X + ALERT_PAD, ALERT_Y, ALERT_H, UI_TEXT, text);
}

/* VitaPlay 0.1.38: a moment was marked, at the place of the alerts, for two seconds. */
#define MARK_NOTICE_US 2000000ULL
static bool mark_notice_on(uint64_t now_us) {
  return context.stream.marked_us != 0 && now_us - context.stream.marked_us < MARK_NOTICE_US;
}

static void draw_mark_notice(void) {
  if (!mark_notice_on(sceKernelGetProcessTimeWide()) || menu_is_open())
    return;
  static uint32_t said = 0;
  static char text[32] = "";
  static int width = 0;
  if (said != context.stream.marks) {
    said = context.stream.marks;
    snprintf(text, sizeof(text), "Moment %u marked", (unsigned)said);
    width = 2 * ALERT_PAD + ui_text_face_width(UI_FACE_T16, text) + 4;
  }
  ui_shape3_draw(UI_SHAPE3_PILL_40, ALERT_X, ALERT_Y, width, UI_OVERLAY_FILL);
  ui_text_draw_face_centered_v(UI_FACE_T16, ALERT_X + ALERT_PAD, ALERT_Y, ALERT_H, UI_TEXT, text);
}

/** Parts of the exit hint pill: "Back to menu: Hold [L] + [R] + [Start]". */
static UiPillPart exit_hint_parts[] = {
    {.text = "Stream menu: "}, {.glyph = UI_BTN_L}, {.text = " + "},
    {.glyph = UI_BTN_R},       {.text = " + "},     {.glyph = UI_BTN_FILTER},
};
#define EXIT_HINT_PART_COUNT ((int)(sizeof(exit_hint_parts) / sizeof(exit_hint_parts[0])))

/** Parts of the mic hint pill: "Mute mic: Hold [L] + [R] + [Select]". */
static UiPillPart mute_hint_parts[] = {
    {.text = "Mute mic: Hold "}, {.glyph = UI_BTN_L}, {.text = " + "},
    {.glyph = UI_BTN_R},         {.text = " + "},     {.glyph = UI_BTN_SELECT},
};
#define MUTE_HINT_PART_COUNT ((int)(sizeof(mute_hint_parts) / sizeof(mute_hint_parts[0])))

/** Widths of the two hint pills; measured once on first use, 0 until then. */
static int exit_hint_width = 0;
static int mute_hint_width = 0;

/** True when the mute hint pill is stacked under the exit hint pill, which pushes the stats panel
 * down. With the exit hint off the mute hint takes the top slot and nothing moves. */
static bool hints_stacked(void) {
  return context.config.microphone && context.config.show_stream_exit_hint;
}

/** Draw @parts as a plain pill right-aligned at the overlay margin, @slot pills below the top. */
static void draw_hint_pill(UiPillPart *parts, int count, int *width, int slot) {
  if (*width == 0)
    *width = ui_pill_plain_layout(parts, count);
  ui_pill_plain_draw(SCREEN_WIDTH - UI_STREAM_OVERLAY_MARGIN - *width,
                     UI_STREAM_OVERLAY_MARGIN + slot * UI_STREAM_HINT_STEP, *width, parts, count);
}

/** The hints of the stream's first seconds are gone. */
static bool stream_hints_over(uint64_t now_us) {
  if (!context.config.show_stream_exit_hint && !context.config.microphone)
    return true;
  return stream_exit_hint_start_us != 0 &&
         now_us - stream_exit_hint_start_us >=
             (UI_STREAM_HINT_VISIBLE_MS + UI_STREAM_HINT_FADE_MS) * 1000ULL;
}

/**
 * Draw the stream hints (C19 plain, SPEC 3.5): the exit hint (Show Exit Shortcut Hint on) and,
 * under it, the mic hint (Microphone on). Both are visible for UI_STREAM_HINT_VISIBLE_MS from the
 * first frame of the stream, then fade out linearly over UI_STREAM_HINT_FADE_MS. The fade is the
 * layer opacity, restored to 1 before returning.
 */
static void draw_stream_hints(void) {
  if (!context.config.show_stream_exit_hint && !context.config.microphone)
    return;

  uint64_t now_us = sceKernelGetProcessTimeWide();
  if (stream_exit_hint_start_us == 0) {
    stream_exit_hint_start_us = now_us;
  }

  const uint64_t visible_us = UI_STREAM_HINT_VISIBLE_MS * 1000ULL;
  const uint64_t fade_us = UI_STREAM_HINT_FADE_MS * 1000ULL;
  uint64_t elapsed_us = now_us - stream_exit_hint_start_us;
  if (elapsed_us >= visible_us + fade_us) {
    return;
  }

  float opacity = 1.0f;
  if (elapsed_us > visible_us) {
    opacity = 1.0f - (float)(elapsed_us - visible_us) / (float)fade_us;
  }

  ui_layer_set_alpha(opacity);
  if (context.config.show_stream_exit_hint)
    draw_hint_pill(exit_hint_parts, EXIT_HINT_PART_COUNT, &exit_hint_width, 0);
  if (context.config.microphone)
    draw_hint_pill(mute_hint_parts, MUTE_HINT_PART_COUNT, &mute_hint_width,
                   context.config.show_stream_exit_hint ? 1 : 0);
  ui_layer_set_alpha(1.0f);
}

/** Row labels of the stats panel, top to bottom; the value strings in StatsCache follow this order.
 */
/* VitaPlay beta 2: "Real delay" is the shown picture's own first packet to its swap (streaming.md
 * 12.8); beta 1's "Vita delay" took the newest frame fed and read 9 to 23 ms for 27 to 94. */
/* "Round trip" (VitaPlay): network round trip to the console and back, median of the last acks
 * (streaming.md 13.1). */
/* Beta 3: "Damaged" (pictures FEC could not repair over the last minute) and "Wi-Fi" (signal and
 * channel), for the ratchet tests. */
static const char *const stats_labels[UI_STATS_ROWS] = {"Shown",   "Real delay", "Round trip",
                                                        "Bitrate", "Damaged",    "Wi-Fi"};
static const char *const stats_title = "Statistics";
/* VitaPlay 0.1.27: Statistics Light shows these rows only (pictures shown, the delay on the Vita,
 * the bitrate) and no title: fewer figures over the game. */
static const int stats_light_rows[] = {0, 1, 3};
#define STATS_LIGHT_COUNT ((int)(sizeof(stats_light_rows) / sizeof(stats_light_rows[0])))

/**
 * The stats panel's text and measurements. Rebuilt at most once per UI_STATS_REBUILD_US so the
 * numbers do not flicker and the draw path never formats or measures text.
 */
typedef struct {
  bool valid; /**< False until the first build after a stream start. */
  uint64_t built_us;
  char values[UI_STATS_ROWS][32];
  int value_w[UI_STATS_ROWS];
  int label_w[UI_STATS_ROWS];
  int panel_w;
  int light_w; /**< The light panel's width (its three rows only). */
} StatsCache;

static StatsCache stats_cache;

/** Measure the cached texts and set the panel width: the widest row or the title, never under
 * UI_STATS_MIN_W. */
static void stats_cache_measure(void) {
  int content_w = ui_text_face_width(UI_FACE_T16, stats_title);
  for (int i = 0; i < UI_STATS_ROWS; i++) {
    stats_cache.label_w[i] = ui_text_face_width(UI_FACE_T16, stats_labels[i]);
    stats_cache.value_w[i] = ui_text_face_width(UI_FACE_T16, stats_cache.values[i]);
    int row_w = stats_cache.label_w[i] + UI_STATS_COL_GAP + stats_cache.value_w[i];
    if (row_w > content_w)
      content_w = row_w;
  }
  stats_cache.panel_w = content_w + UI_STATS_PAD_X * 2;
  if (stats_cache.panel_w < UI_STATS_MIN_W)
    stats_cache.panel_w = UI_STATS_MIN_W;
  int light_w = 0;
  for (int k = 0; k < STATS_LIGHT_COUNT; k++) {
    const int i = stats_light_rows[k];
    const int row_w = stats_cache.label_w[i] + UI_STATS_COL_GAP + stats_cache.value_w[i];
    if (row_w > light_w)
      light_w = row_w;
  }
  stats_cache.light_w = light_w + UI_STATS_PAD_X * 2;
}

/**
 * Keep the stats cache current. Rebuilds from the live stream metrics on the first call after a
 * reset and then once per UI_STATS_REBUILD_US; between rebuilds the cached text is reused.
 */
static void stats_cache_update(uint64_t now_us) {
  if (stats_cache.valid && now_us - stats_cache.built_us < UI_STATS_REBUILD_US)
    return;
  /* VitaPlay beta 1: pictures shown (not received), the Vita-side delay (first packet to screen,
   * median of the last second) and the bitrate received against the console's target. */
  ui_stream_stats_format(context.stream.display_fps, context.stream.target_fps,
                         context.stream.negotiated_fps, stats_cache.values[0],
                         sizeof(stats_cache.values[0]));
  ui_stream_stats_delay(context.stream.latency_p50_ms, stats_cache.values[1],
                        sizeof(stats_cache.values[1]));
  float mbps = context.stream.windowed_bitrate_mbps;
  uint32_t received_kbps = mbps > 0.0f ? (uint32_t)(mbps * 1000.0f) : 0;
  ui_stream_stats_round_trip(context.stream.net_rtt_us, stats_cache.values[2],
                             sizeof(stats_cache.values[2]));
  ui_stream_stats_bitrate(received_kbps, context.stream.console_target_kbps, stats_cache.values[3],
                          sizeof(stats_cache.values[3]));
  ui_stream_stats_damaged(context.stream.damaged_per_min, context.stream.damaged_seconds_known,
                          stats_cache.values[4], sizeof(stats_cache.values[4]));
  ui_stream_stats_wifi((int)context.stream.wifi_rssi, context.stream.wifi_channel,
                       stats_cache.values[5], sizeof(stats_cache.values[5]));
  stats_cache.built_us = now_us;
  stats_cache.valid = true;
  stats_cache_measure();
}

/**
 * Draw the stream stats panel (C25, SPEC 3.5) in its fixed slot. Paper cost: 9-slice 9, title 1,
 * one run per label and per value (18 in all).
 */
/** What the panel shows, as one number: it changes with the text, the view and the place. */
static uint64_t stats_shown(void) {
  if (!context.config.show_latency || !stats_cache.valid)
    return 0;
  return stats_cache.built_us << 2 | (context.config.stats_light ? 2u : 0u) |
         (hints_stacked() ? 1u : 0u);
}

static void draw_stream_stats_panel(void) {
  stats_drawn = 0;
  if (!context.config.show_latency) {
    stats_cache.valid = false;  // switching it back on builds the text on the first frame
    return;
  }

  stats_cache_update(sceKernelGetProcessTimeWide());

  const bool light = context.config.stats_light;
  const int rows = light ? STATS_LIGHT_COUNT : UI_STATS_ROWS;
  const int box_w = light ? stats_cache.light_w : stats_cache.panel_w;
  const int box_h = UI_STATS_PAD_Y * 2 + (light ? 0 : UI_STATS_LINE_H + UI_STATS_TITLE_GAP) +
                    rows * UI_STATS_LINE_H;
  const int box_x = SCREEN_WIDTH - UI_STREAM_OVERLAY_MARGIN - box_w;
  const int top = UI_STATS_TOP + (hints_stacked() ? UI_STREAM_HINT_STEP : 0);
  UiRect box = {box_x, top, box_w, box_h};
  draw_panel_box(box);
  stats_drawn = stats_shown();
  stats_drawn_rect = box;

  const int text_x = box_x + UI_STATS_PAD_X;
  int line_y = top + UI_STATS_PAD_Y;
  if (!light) {
    ui_text_draw_face_centered_v(UI_FACE_T16, text_x, line_y, UI_STATS_LINE_H, UI_TEXT_2,
                                 stats_title);
    line_y += UI_STATS_LINE_H + UI_STATS_TITLE_GAP;
  }
  for (int k = 0; k < rows; k++) {
    const int i = light ? stats_light_rows[k] : k;
    ui_text_draw_face_centered_v(UI_FACE_T16, text_x, line_y, UI_STATS_LINE_H, UI_TEXT_3,
                                 stats_labels[i]);
    ui_text_draw_face_centered_v(UI_FACE_T16,
                                 box_x + box_w - UI_STATS_PAD_X - stats_cache.value_w[i], line_y,
                                 UI_STATS_LINE_H, UI_TEXT, stats_cache.values[i]);
    line_y += UI_STATS_LINE_H;
  }
}

/* ============================================================================
 * The stream menu (quick_menu.h; VitaPlay 0.1.30, mock-up 05), drawn from the copy the input thread
 * publishes
 * ============================================================================ */

/* The bitrates of the page (VitaPlay 0.1.35), as the settings offer them. */
static const char *rate_label(int i) {
  VitaChiakiLatencyMode steps[LATENCY_POLICY_STEPS_MAX];
  const int count = latency_policy_steps(context.config.bitrate_25, steps);
  return i < count ? ui_label_latency_mode(steps[i]) : "";
}

static const char *bitrate_head(void) {
  return context.stream.last_route == HOST_ROUTE_PSN ? "Reconnects: half a minute"
                                                     : "Reconnects: about 3 s";
}

/* What this stream asked for, "" before it did; the page marks it Now. */
static const char *rate_now_text(void) {
  static uint32_t said = 0;
  static char text[16] = "";
  const uint32_t kbps = context.stream.session.connect_info.video_profile.bitrate;
  if (kbps != said) {
    said = kbps;
    if (kbps % 1000u == 0)
      snprintf(text, sizeof(text), "%u Mbit/s", (unsigned)(kbps / 1000u));
    else
      snprintf(text, sizeof(text), "%u.%u Mbit/s", (unsigned)(kbps / 1000u),
               (unsigned)(kbps % 1000u / 100u));
  }
  return text;
}

static const char *quick_menu_label(int item, bool confirm_quit) {
  switch (item) {
    case QM_RESUME:
      return "Resume";
    case QM_PS_BUTTON:
      return "PS button";
    case QM_TOUCHPAD:
      return "Touchpad click";
    case QM_MARK:
      return "Mark this moment";
    case QM_DISPLAY:
      return "Display";
    case QM_STATS:
      return "Statistics";
    case QM_BITRATE:
      return "Bitrate";
    case QM_RESTORE:
      return "Restore full quality";
    case QM_TESTS:
      return "Tests";
    case QM_QUIT:
      return confirm_quit ? "Press again to quit" : "Quit stream";
    case QM_MEASURE:
      return "Measure delay";
    case QM_LOSS_REPORTS:
      return "Loss reports";
    case QM_RELAUNCH:
      return "Auto relaunch";
    case QM_LATE_WAIT:
      return "Late packet wait";
    case QM_LATE_DRAW:
      return "Smooth late draw";
    case QM_SKIP_REPEATS:
      return "Skip repeated pictures";
    case QM_BACK:
    case QM_RATE_BACK:
      return "Back";
    default:
      return item >= QM_RATE && item < QM_RATE_BACK ? rate_label(item - QM_RATE) : "";
  }
}

static const char *on_off(bool on) {
  return on ? "On" : "Off";
}

/* The last result of Measure delay stays there until the app closes. */
static const char *measure_value(void) {
  static uint32_t said_ms = 0;
  static char text[16] = "";
  if (vita_video_press_measure_running())
    return "Running";
  const char *line;
  const uint32_t last_ms = vita_video_press_measure_last(&line);
  if (last_ms != said_ms) {
    said_ms = last_ms;
    snprintf(text, sizeof(text), "%u ms", (unsigned)last_ms);
  }
  return text;
}

/* How many moments were marked since the app opened. */
static const char *marks_value(void) {
  static uint32_t said = 0;
  static char text[12] = "";
  if (context.stream.marks != said) {
    said = context.stream.marks;
    snprintf(text, sizeof(text), "%u", (unsigned)said);
  }
  return text;
}

/* What the head of Tests says: the automatic test under way, the parts of the last Measure delay
 * while its row is chosen, or the rule. */
static const char *tests_head(int selected) {
  const char *test = auto_test_run_text();
  if (test)
    return test;
  const char *line;
  if (selected == QM_MEASURE && vita_video_press_measure_last(&line) > 0)
    return line;
  return "One change at a time";
}

/* The value at the right of an item; "" for a chevron alone, NULL for nothing. */
static const char *quick_menu_value(int item) {
  switch (item) {
    case QM_STATS:
      return ui_label_stats(vita_stats_view(&context.config));
    case QM_DISPLAY:
      return ui_label_display_mode(context.config.display_mode);
    case QM_LOSS_REPORTS:
      return ui_label_loss_reports(context.config.loss_reports);
    case QM_RELAUNCH:
      return on_off(context.config.auto_relaunch);
    case QM_LATE_WAIT:
      return on_off(context.config.late_packet_wait);
    case QM_LATE_DRAW:
      return ui_label_late_draw(ui_late_draw_choice(&context.config));
    case QM_SKIP_REPEATS:
      return on_off(context.config.skip_repeats);
    case QM_MEASURE:
      return measure_value();
    case QM_MARK:
      return marks_value();
    case QM_BITRATE:
      return rate_now_text();
    case QM_RESTORE:
    case QM_TESTS:
      return "";
    default:
      if (item >= QM_RATE && item < QM_RATE_BACK)
        return strcmp(rate_label(item - QM_RATE), rate_now_text()) == 0 ? "Now" : NULL;
      return NULL;
  }
}

/* The head: formatted once a second, never per frame. */
static struct {
  uint64_t built_us;
  char name[64];
  char clock[8];
  char played[32];
  char battery[40];
} qm_head;

/* Since when the player is in this game: a relaunch or a recovery does not start it again. */
static uint64_t played_since_us = 0;
static bool new_stream = false;

static int measure_t20(const char *text, void *ctx) {
  (void)ctx;
  return ui_text_face_width(UI_FACE_T20, text);
}

#define QM_IN_X (QM_X + QM_ROW_INSET)
#define QM_IN_RIGHT (QM_X + QM_W - QM_ROW_INSET)

static void quick_menu_head(uint64_t now_us) {
  if (qm_head.built_us != 0 && now_us - qm_head.built_us < UI_STATS_REBUILD_US)
    return;
  qm_head.built_us = now_us;
  SceDateTime time;
  if (sceRtcGetCurrentClockLocalTime(&time) >= 0)
    snprintf(qm_head.clock, sizeof(qm_head.clock), "%02u:%02u", (unsigned)time.hour % 24u,
             (unsigned)time.minute % 60u);
  const int clock_w = ui_text_face_width(UI_FACE_T20, qm_head.clock);
  ui_ellipsize_to_fit(context.active_host ? host_label(context.active_host) : "Stream",
                      QM_IN_RIGHT - QM_IN_X - clock_w - 16, measure_t20, NULL, qm_head.name,
                      sizeof(qm_head.name));
  char span[16];
  vita_battery_duration(played_since_us ? (int)((now_us - played_since_us) / 60000000ULL) : 0, span,
                        sizeof(span));
  snprintf(qm_head.played, sizeof(qm_head.played), "Played %s", span);
  const VitaBattery battery = vita_battery_read();
  if (battery.percent < 0) {
    qm_head.battery[0] = '\0';
  } else if (battery.minutes_left > 0) {
    vita_battery_duration(battery.minutes_left, span, sizeof(span));
    snprintf(qm_head.battery, sizeof(qm_head.battery), "Battery %d %% \xC2\xB7 %s", battery.percent,
             span);
  } else {
    snprintf(qm_head.battery, sizeof(qm_head.battery),
             battery.charging ? "Battery %d %% \xC2\xB7 charging" : "Battery %d %%",
             battery.percent);
  }
}

static void draw_menu_right(UiFace face, int y, int h, uint32_t colour, const char *text) {
  ui_text_draw_face_centered_v(face, QM_IN_RIGHT - ui_text_face_width(face, text), y, h, colour,
                               text);
}

static void draw_quick_menu(void) {
  int selected = 0;
  bool confirm_quit = false;
  if (!host_input_quick_menu(&selected, &confirm_quit))
    return;
  quick_menu_head(sceKernelGetProcessTimeWide());
  const UiRect panel = {QM_X, QM_Y, QM_W, QM_H};
  ui_shape9_draw(UI_SHAPE9_LG, panel, UI_ST_PICK_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, panel, UI_HM_CARD_BORDER);
  const int page = qm_page_of(selected);
  ui_text_draw_face_centered_v(UI_FACE_T20, QM_IN_X, QM_Y + 12, 28, UI_TEXT,
                               page == 1 ? "Tests" : (page == 2 ? "Bitrate" : qm_head.name));
  draw_menu_right(UI_FACE_T20, QM_Y + 12, 28, UI_TEXT, qm_head.clock);
  ui_text_draw_face_centered_v(UI_FACE_T14, QM_IN_X, QM_Y + 42, 24, UI_TEXT_3,
                               page == 1   ? tests_head(selected)
                               : page == 2 ? bitrate_head()
                                           : qm_head.played);
  if (qm_head.battery[0] && !page)
    draw_menu_right(UI_FACE_T14, QM_Y + 42, 24, UI_TEXT_3, qm_head.battery);

  VitaChiakiLatencyMode steps[LATENCY_POLICY_STEPS_MAX];
  const int rates = latency_policy_steps(context.config.bitrate_25, steps);
  for (int item = 0; item < QM_COUNT; item++) {
    if (qm_page_of(item) != page || !qm_item_shown(item, rates))
      continue;
    UiRect r;
    qm_item_rect(item, &r.x, &r.y, &r.w, &r.h);
    const bool focus = item == selected;
    ui_kit_card(r, focus);
    const char *label = quick_menu_label(item, confirm_quit);
    const uint32_t colour = item == QM_QUIT ? (confirm_quit ? UI_WARN : UI_ERR) : UI_TEXT;
    if (item == QM_PS_BUTTON || item == QM_TOUCHPAD) {
      const int w = ui_text_face_width(UI_FACE_T16, label);
      ui_text_draw_face_centered_v(UI_FACE_T16, r.x + (r.w - w) / 2, r.y, r.h, colour, label);
      continue;
    }
    ui_text_draw_face_centered_v(UI_FACE_T16, r.x + 16, r.y, r.h, colour, label);
    const char *value = quick_menu_value(item);
    if (!value)
      continue;
    const int right = r.x + r.w - 16;
    const int chevron_w =
        qm_page_of(item) == 2 ? -8 : ui_kit_chevron(right, r.y, r.h, UI_TEXT_3); /* "Now" alone */
    if (value[0])
      ui_text_draw_face_centered_v(UI_FACE_T16,
                                   right - chevron_w - 8 - ui_text_face_width(UI_FACE_T16, value),
                                   r.y, r.h, UI_TEXT_2, value);
  }
}

/* VitaPlay, "Measure delay" (press_measure.h, streaming.md 13.2): a panel at the top centre
 * while the test runs and for PRESS_MEASURE_SHOW_US after it ends. The lines are formatted
 * only when the state or the sample count changes, never per frame. Hidden while the stream menu
 * is open (the menu covers that part of the screen). */
#define PM_PANEL_W 460
#define PM_PANEL_Y UI_STREAM_OVERLAY_MARGIN
#define PM_LINE_H 22

static struct {
  PressMeasureState state;
  uint32_t n;
  char line[4][80];
} pm_text = {PRESS_MEASURE_IDLE, 0xffffffffu, {"", "", "", ""}};

static void press_measure_text(const PressMeasure *pm) {
  if (pm->state == pm_text.state && pm->n == pm_text.n)
    return;
  pm_text.state = pm->state;
  pm_text.n = pm->n;
  pm_text.line[3][0] = '\0';
  switch (pm->state) {
    case PRESS_MEASURE_RUNNING:
      snprintf(pm_text.line[0], sizeof(pm_text.line[0]), "Delay test   %u / %u", (unsigned)pm->n,
               (unsigned)PRESS_MEASURE_TARGET);
      snprintf(pm_text.line[1], sizeof(pm_text.line[1]),
               "In a PS5 menu, press left or right about once a second.");
      snprintf(pm_text.line[2], sizeof(pm_text.line[2]),
               "To stop: stream menu, Tests, Measure delay.");
      break;
    case PRESS_MEASURE_DONE: {
      snprintf(pm_text.line[0], sizeof(pm_text.line[0]), "Press to picture: %u ms",
               (unsigned)pm->total_ms);
      const uint32_t rtt_ms = (context.stream.net_rtt_us + 500u) / 1000u;
      if (rtt_ms > 0 && rtt_ms < pm->first_ms)
        snprintf(pm_text.line[1], sizeof(pm_text.line[1]), "PS5 ~%u ms, network ~%u ms, Vita %u ms",
                 (unsigned)(pm->first_ms - rtt_ms), (unsigned)rtt_ms, (unsigned)pm->vita_ms);
      else
        snprintf(pm_text.line[1], sizeof(pm_text.line[1]), "PS5 and network %u ms, Vita %u ms",
                 (unsigned)pm->first_ms, (unsigned)pm->vita_ms);
      snprintf(pm_text.line[2], sizeof(pm_text.line[2]),
               "On the Vita: reception %u, decoder %u, wait for the screen %u ms",
               (unsigned)pm->receive_ms, (unsigned)pm->decode_ms, (unsigned)pm->wait_ms);
      snprintf(pm_text.line[3], sizeof(pm_text.line[3]),
               "Median of %u presses, average %u, %u to %u ms. Kept in Tests.", (unsigned)pm->n,
               (unsigned)pm->mean_ms, (unsigned)pm->min_ms, (unsigned)pm->max_ms);
      break;
    }
    case PRESS_MEASURE_FAILED:
      snprintf(pm_text.line[0], sizeof(pm_text.line[0]), "Delay test stopped");
      snprintf(pm_text.line[1], sizeof(pm_text.line[1]),
               "Only %u clear answers in %u s (%u needed).", (unsigned)pm->n,
               (unsigned)(PRESS_MEASURE_TIMEOUT_US / 1000000ULL), (unsigned)PRESS_MEASURE_MIN);
      snprintf(pm_text.line[2], sizeof(pm_text.line[2]),
               "Try again in a PS5 menu, one press a second.");
      break;
    default:
      pm_text.line[0][0] = pm_text.line[1][0] = pm_text.line[2][0] = '\0';
      break;
  }
}

static uint64_t measure_shown(const PressMeasure *pm) {
  return pm->state == PRESS_MEASURE_IDLE ? 0 : (uint64_t)pm->n << 8 | (uint64_t)pm->state;
}

static void draw_press_measure(void) {
  const PressMeasure *pm = vita_video_press_measure_update(sceKernelGetProcessTimeWide());
  measure_drawn = 0;
  if (pm->state == PRESS_MEASURE_IDLE)
    return;
  if (menu_is_open())
    return;
  press_measure_text(pm);
  const int x = (SCREEN_WIDTH - PM_PANEL_W) / 2;
  const int h = UI_STATS_PAD_Y * 2 + (pm_text.line[3][0] ? 4 : 3) * PM_LINE_H;
  UiRect box = {x, PM_PANEL_Y, PM_PANEL_W, h};
  draw_panel_box(box);
  measure_drawn = measure_shown(pm);
  measure_drawn_rect = box;
  const int tx = x + UI_STATS_PAD_X;
  int y = PM_PANEL_Y + UI_STATS_PAD_Y;
  const unsigned int head = pm->state == PRESS_MEASURE_FAILED ? UI_WARN : UI_TEXT;
  ui_text_draw_face_centered_v(UI_FACE_T16, tx, y, PM_LINE_H, head, pm_text.line[0]);
  y += PM_LINE_H;
  ui_text_draw_face_centered_v(UI_FACE_T14, tx, y, PM_LINE_H, UI_TEXT_2, pm_text.line[1]);
  y += PM_LINE_H;
  ui_text_draw_face_centered_v(UI_FACE_T14, tx, y, PM_LINE_H, UI_TEXT_3, pm_text.line[2]);
  y += PM_LINE_H;
  if (pm_text.line[3][0])
    ui_text_draw_face_centered_v(UI_FACE_T14, tx, y, PM_LINE_H, UI_TEXT_3, pm_text.line[3]);
}

void vitavideo_overlay_render(void) {
  UI_DRAW_STATS_FRAME_BEGIN();
  if (new_stream) {
    new_stream = false;
    if (played_since_us == 0 || context.stream.stream_start_cause == HOST_START_CONNECT) {
      played_since_us = sceKernelGetProcessTimeWide();
      stream_alerts_reset(&alerts);
    }
    alerts.last_ms[STREAM_ALERT_LOWERED] = 0; /* each time the bitrate is lowered is said */
  }
  draw_stream_hints();
  draw_stream_stats_panel();
  draw_alert();
  if (mark_notice_on(sceKernelGetProcessTimeWide()))
    draw_mark_notice();
  else
    draw_auto_test_notice();
  draw_press_measure();
  draw_quick_menu();
  ui_mic_draw();
#if VITARPS5_DEBUG_TOOLS
  debug_tools_draw_widget();
#endif
  UI_DRAW_STATS_FRAME_END("overlay");
}

void vitavideo_overlay_set_still(bool still) {
  panels_still = still;
}

bool vitavideo_overlay_needs_drawing(void) {
#if VITARPS5_DEBUG_TOOLS
  return true; /* its buttons are always over the picture */
#endif
  const uint64_t now_us = sceKernelGetProcessTimeWide();
  if (new_stream || menu_is_open() || context.config.microphone || context.stream.keyboard_open ||
      !stream_hints_over(now_us) || auto_test_run_notice() || mark_notice_on(now_us))
    return true;
  alerts_update(now_us);
  if (alerts.shown != STREAM_ALERT_NONE && now_us / 1000ULL < alerts.until_ms)
    return true;
  if (measure_shown(vita_video_press_measure_update(now_us)) != measure_drawn)
    return true;
  return stats_shown() != stats_drawn ||
         (context.config.show_latency &&
          (!stats_cache.valid || now_us - stats_cache.built_us >= UI_STATS_REBUILD_US));
}

int vitavideo_overlay_still_panels(UiRect *rects) {
  int count = 0;
  if (stats_drawn)
    rects[count++] = stats_drawn_rect;
  if (measure_drawn)
    rects[count++] = measure_drawn_rect;
  return count;
}

void vitavideo_overlay_on_stream_start(void) {
  panels_still = false;
  stats_drawn = measure_drawn = 0;
  new_stream = true;
  qm_head.built_us = 0;
  stream_exit_hint_start_us = 0;
  ui_mic_on_stream_start();
  memset(&stats_cache, 0, sizeof(stats_cache));
#if VITARPS5_DEBUG_TOOLS
  debug_tools_on_stream_start();
#endif
}

void vitavideo_overlay_on_stream_stop(void) {
  stream_exit_hint_start_us = 0;
  ui_mic_on_stream_stop();
  memset(&stats_cache, 0, sizeof(stats_cache));
}
