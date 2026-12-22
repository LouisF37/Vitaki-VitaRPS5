#include "video_overlay.h"

#include "context.h"
#include "debug_tools.h"
#include "host_input.h"
#include "quick_menu.h"
#include "ui.h"
#include "ui/ui_component.h"
#include "ui/ui_hint_row.h"
#include "ui/ui_draw_stats.h"
#include "ui/ui_mic.h"
#include "ui/ui_pill.h"
#include "ui/ui_shapes.h"
#include "ui/ui_stream_stats.h"
#include "ui/ui_theme.h"
#include "ui/ui_text.h"
#include "ui/ui_value_labels.h"
#include "video.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <psp2/kernel/processmgr.h>
#include <vita2d.h>

enum {
  SCREEN_WIDTH = 960,
  SCREEN_HEIGHT = 544,
};

static bool poor_net_active = false;
static uint64_t stream_exit_hint_start_us = 0;

#define POOR_NET_TEXT "Network Unstable"

/** Width of the Network Unstable pill; measured once on first use, 0 until then. */
static int poor_net_width = 0;

/** Alert length used when the stream has not set one (the Network Alerts default, 5 s). */
#define POOR_NET_DEFAULT_DURATION_US (5 * 1000 * 1000ULL)

/**
 * Draw the Network Unstable pill (C19 unstable, SPEC 3.5) at the bottom right while the alert
 * deadline is in the future. It fades linearly over the alert duration through the layer
 * opacity (restored to 1 before returning), on top of the pill's own pulse.
 */
static void draw_indicators(void) {
  if (!poor_net_active)
    return;

  uint64_t now_us = sceKernelGetProcessTimeWide();
  if (!context.stream.loss_alert_until_us || now_us >= context.stream.loss_alert_until_us) {
    poor_net_active = false;
    return;
  }

  uint64_t duration = context.stream.loss_alert_duration_us ? context.stream.loss_alert_duration_us
                                                            : POOR_NET_DEFAULT_DURATION_US;
  float opacity = (float)(context.stream.loss_alert_until_us - now_us) / (float)duration;
  if (opacity > 1.0f)
    opacity = 1.0f;

  if (poor_net_width == 0)
    poor_net_width = ui_pill_width(UI_PILL_UNSTABLE, POOR_NET_TEXT);

  ui_layer_set_alpha(opacity);
  ui_pill_draw(UI_PILL_UNSTABLE, SCREEN_WIDTH - UI_STREAM_OVERLAY_MARGIN - poor_net_width,
               SCREEN_HEIGHT - UI_STREAM_OVERLAY_MARGIN - UI_PILL_H, poor_net_width, POOR_NET_TEXT);
  ui_layer_set_alpha(1.0f);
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
static const char *const stats_title = "Stream Stats";
/* VitaPlay 0.1.27: Statistics Light shows these rows only (pictures shown, the delay on the Vita,
 * the bitrate) and no title (Louis, 22/12/2026: too many figures over the game). */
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
static void draw_stream_stats_panel(void) {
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
  ui_shape9_draw(UI_SHAPE9_LG, box, UI_OVERLAY_FILL);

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

/* VitaPlay beta 1: the stream menu (quick_menu.h), drawn from the copy the input thread
 * publishes. Beta 3 layout (mock-up 13-stream-menu): the console's name and the live figures in
 * the head, eight rows of 48 px every 56 px, values right-aligned before a chevron. Values are
 * short fixed strings; the live line is formatted at most once a second. */
static const char *quick_menu_label(int row, bool confirm_quit) {
  switch (row) {
    case QM_RESUME:
      return "Resume";
    case QM_STATS:
      return "Statistics";
    case QM_DISPLAY:
      return "Display";
    case QM_MEASURE:
      return "Measure delay";
    case QM_LOSS_REPORTS:
      return "Loss reports";
    case QM_RELAUNCH:
      return "Auto relaunch";
    case QM_RELAUNCH_NOW:
      return "Relaunch now";
    case QM_QUIT:
      return confirm_quit ? "Press again to quit" : "Quit stream";
    default:
      return "";
  }
}

static const char *quick_menu_value(int row) {
  switch (row) {
    case QM_STATS:
      return ui_label_stats(vita_stats_view(&context.config));
    case QM_DISPLAY:
      if (context.config.display_mode == VITA_DISPLAY_MODE_SMOOTH)
        return "Smooth";
      if (context.config.display_mode == VITA_DISPLAY_MODE_LOWEST)
        return "Lowest latency";
      return "Current";
    case QM_LOSS_REPORTS:
      return ui_label_loss_reports(context.config.loss_reports);
    case QM_RELAUNCH:
      return context.config.auto_relaunch ? "On" : "Off";
    case QM_MEASURE:
      return vita_video_press_measure_running() ? "Running" : NULL;
    default:
      return NULL;
  }
}

/* The head's live line, "Delay 51 ms · 7.8 Mbit/s · Round trip 4 ms", rebuilt once a second. */
static struct {
  uint64_t built_us;
  char text[80];
} qm_live;

static const char *quick_menu_live_line(uint64_t now_us) {
  if (qm_live.built_us != 0 && now_us - qm_live.built_us < UI_STATS_REBUILD_US)
    return qm_live.text;
  qm_live.built_us = now_us;
  char delay[16], rtt[16];
  ui_stream_stats_delay(context.stream.latency_p50_ms, delay, sizeof(delay));
  ui_stream_stats_round_trip(context.stream.net_rtt_us, rtt, sizeof(rtt));
  const uint32_t t = (context.stream.console_target_kbps + 50u) / 100u;
  if (t > 0)
    snprintf(qm_live.text, sizeof(qm_live.text),
             "Delay %s \xC2\xB7 %u.%u Mbit/s \xC2\xB7 Round trip %s", delay, (unsigned)(t / 10u),
             (unsigned)(t % 10u), rtt);
  else
    snprintf(qm_live.text, sizeof(qm_live.text), "Delay %s \xC2\xB7 Round trip %s", delay, rtt);
  return qm_live.text;
}

#define QM_TEXT_X (QM_X + QM_ROW_INSET + 16)
#define QM_ROW_X (QM_X + QM_ROW_INSET)
#define QM_ROW_W (QM_W - 2 * QM_ROW_INSET)
#define QM_VALUE_RIGHT (QM_ROW_X + QM_ROW_W - 16)

static void draw_quick_menu(void) {
  int selected = 0;
  bool confirm_quit = false;
  if (!host_input_quick_menu(&selected, &confirm_quit))
    return;
  UiRect panel = {QM_X, QM_Y, QM_W, QM_H};
  ui_shape9_draw(UI_SHAPE9_LG, panel, UI_ST_PICK_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, panel, UI_HM_CARD_BORDER);
  const char *console = context.active_host && context.active_host->hostname[0]
                            ? context.active_host->hostname
                            : "Stream";
  ui_text_draw_face_centered_v(UI_FACE_T20, QM_TEXT_X - 16, QM_Y + 8, 28, UI_TEXT, console);
  ui_text_draw_face_centered_v(UI_FACE_T14, QM_TEXT_X - 16, QM_Y + 32, 16, UI_TEXT_3,
                               quick_menu_live_line(sceKernelGetProcessTimeWide()));
  const int chevron_w = ui_text_face_width(UI_FACE_T16, ">");
  for (int row = 0; row < QM_COUNT; row++) {
    const int y = QM_Y + QM_HEAD + row * QM_ROW_PITCH;
    const bool focus = row == selected;
    UiRect r = {QM_ROW_X, y, QM_ROW_W, QM_ROW_H};
    ui_shape9_draw(UI_SHAPE9_LG, r, focus ? UI_HM_CARD_FOCUS_FILL : UI_HM_CARD_FILL);
    ui_shape9_draw(UI_SHAPE9_LG_BORDER, r, UI_HM_CARD_BORDER);
    if (focus) {
      const int g = UI_FOCUS_RING_GAP + UI_FOCUS_RING_W;
      ui_shape9_draw(UI_SHAPE9_FOCUS, (UiRect){r.x - g, r.y - g, r.w + 2 * g, r.h + 2 * g},
                     UI_HM_FOCUS_RING);
    }
    const unsigned int label_colour = (row == QM_QUIT && confirm_quit) ? UI_WARN
                                      : row == QM_QUIT                 ? UI_ERR
                                      : focus                          ? UI_TEXT
                                                                       : UI_TEXT_2;
    ui_text_draw_face_centered_v(UI_FACE_T16, QM_TEXT_X, y, QM_ROW_H, label_colour,
                                 quick_menu_label(row, confirm_quit));
    const char *value = quick_menu_value(row);
    if (value) {
      ui_text_draw_face_centered_v(UI_FACE_T16, QM_VALUE_RIGHT - chevron_w, y, QM_ROW_H, UI_TEXT_3,
                                   ">");
      const int w = ui_text_face_width(UI_FACE_T16, value);
      ui_text_draw_face_centered_v(UI_FACE_T16, QM_VALUE_RIGHT - chevron_w - 8 - w, y, QM_ROW_H,
                                   UI_TEXT_2, value);
    }
  }
}

/* VitaPlay beta 3: "Picture quality dropped" (host_metrics.c, at most once a stream, Auto relaunch
 * off). A plain pill at the bottom left for 8 s, fading out over its last second; hidden while the
 * stream menu is open, which offers Relaunch now itself. */
static UiPillPart quality_drop_parts[] = {
    {.text = "Picture quality dropped \xC2\xB7 Stream menu: Relaunch now"},
};
static int quality_drop_width = 0;

static void draw_quality_drop(void) {
  const uint64_t until = context.stream.quality_drop_until_us;
  if (!until)
    return;
  const uint64_t now_us = sceKernelGetProcessTimeWide();
  if (now_us >= until)
    return;
  int selected = 0;
  bool confirm_quit = false;
  if (host_input_quick_menu(&selected, &confirm_quit))
    return;
  if (quality_drop_width == 0)
    quality_drop_width = ui_pill_plain_layout(quality_drop_parts, 1);
  const uint64_t left = until - now_us;
  ui_layer_set_alpha(left < 1000000ull ? (float)left / 1000000.0f : 1.0f);
  ui_pill_plain_draw(UI_STREAM_OVERLAY_MARGIN, SCREEN_HEIGHT - UI_STREAM_OVERLAY_MARGIN - UI_PILL_H,
                     quality_drop_width, quality_drop_parts, 1);
  ui_layer_set_alpha(1.0f);
}

/* VitaPlay, "Measure delay" (press_measure.h, streaming.md 13.2): a panel at the top centre
 * while the test runs and for PRESS_MEASURE_SHOW_US after it ends. The three lines are formatted
 * only when the state or the sample count changes, never per frame. Hidden while the stream menu
 * is open (the menu covers that part of the screen). */
#define PM_PANEL_W 460
#define PM_PANEL_Y UI_STREAM_OVERLAY_MARGIN
#define PM_LINE_H 22

static struct {
  PressMeasureState state;
  uint32_t n;
  char line[3][80];
} pm_text = {PRESS_MEASURE_IDLE, 0xffffffffu, {"", "", ""}};

static void press_measure_text(const PressMeasure *pm) {
  if (pm->state == pm_text.state && pm->n == pm_text.n)
    return;
  pm_text.state = pm->state;
  pm_text.n = pm->n;
  switch (pm->state) {
    case PRESS_MEASURE_RUNNING:
      snprintf(pm_text.line[0], sizeof(pm_text.line[0]), "Delay test   %u / %u", (unsigned)pm->n,
               (unsigned)PRESS_MEASURE_TARGET);
      snprintf(pm_text.line[1], sizeof(pm_text.line[1]),
               "In a PS5 menu, press left or right about once a second.");
      snprintf(pm_text.line[2], sizeof(pm_text.line[2]), "To stop: stream menu, Measure delay.");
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
               "Median of %u presses, %u to %u ms. Also in the log.", (unsigned)pm->n,
               (unsigned)pm->min_ms, (unsigned)pm->max_ms);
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

static void draw_press_measure(void) {
  const PressMeasure *pm = vita_video_press_measure_update(sceKernelGetProcessTimeWide());
  if (pm->state == PRESS_MEASURE_IDLE)
    return;
  int selected = 0;
  bool confirm_quit = false;
  if (host_input_quick_menu(&selected, &confirm_quit))
    return;
  press_measure_text(pm);
  const int x = (SCREEN_WIDTH - PM_PANEL_W) / 2;
  const int h = UI_STATS_PAD_Y * 2 + 3 * PM_LINE_H;
  UiRect box = {x, PM_PANEL_Y, PM_PANEL_W, h};
  ui_shape9_draw(UI_SHAPE9_LG, box, UI_OVERLAY_FILL);
  const int tx = x + UI_STATS_PAD_X;
  int y = PM_PANEL_Y + UI_STATS_PAD_Y;
  const unsigned int head = pm->state == PRESS_MEASURE_FAILED ? UI_WARN : UI_TEXT;
  ui_text_draw_face_centered_v(UI_FACE_T16, tx, y, PM_LINE_H, head, pm_text.line[0]);
  y += PM_LINE_H;
  ui_text_draw_face_centered_v(UI_FACE_T14, tx, y, PM_LINE_H, UI_TEXT_2, pm_text.line[1]);
  y += PM_LINE_H;
  ui_text_draw_face_centered_v(UI_FACE_T14, tx, y, PM_LINE_H, UI_TEXT_3, pm_text.line[2]);
}

void vitavideo_overlay_render(void) {
  UI_DRAW_STATS_FRAME_BEGIN();
  draw_stream_hints();
  draw_stream_stats_panel();
  draw_indicators();
  draw_quality_drop();
  draw_press_measure();
  draw_quick_menu();
  ui_mic_draw();
#if VITARPS5_DEBUG_TOOLS
  debug_tools_draw_widget();
#endif
  UI_DRAW_STATS_FRAME_END("overlay");
}

void vitavideo_overlay_on_stream_start(void) {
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

void vitavideo_overlay_show_poor_net_indicator(void) {
  if (!context.config.show_network_indicator)
    return;
  uint64_t now_us = sceKernelGetProcessTimeWide();
  if (now_us - context.stream.net_unstable_last_activated_us < 500000ULL)
    return;
  context.stream.net_unstable_last_activated_us = now_us;
  LOGD("PIPE/NET_UNSTABLE activated");
  poor_net_active = true;
}

void vitavideo_overlay_hide_poor_net_indicator(void) {
  poor_net_active = false;
}
