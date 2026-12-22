/**
 * @file ui_connecting.c
 * @brief Connecting / Waking screen (VitaPlay redesign of 20/12/2026)
 *
 * Mock-up 12 (Beta 3). The console's tile on the left (PS5 or PS4 wordmark; its edge takes the
 * warning or error colour while the console says it is retrying or failing), its name and the
 * route, then the steps of the flow (done: a green check; current: the small spinner, with its
 * detail and seconds at the right; to come: a grey ring), a 4 px progress bar with a light running
 * along the part done, and a note: what the stream will be (resolution, frame rate, bitrate step,
 * display mode), or over the Internet how long the first picture takes. Circle, or a tap on its
 * hint, cancels.
 */

#include "ui/ui_connecting.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <vita2d.h>

#include "context.h"
#include "host.h"
#include "ui/ui_animation.h"
#include "ui/ui_chrome_layout.h"
#include "ui/ui_console_status.h"
#include "ui/ui_connecting_flow.h"
#include "ui/ui_background.h"
#include "ui/ui_graphics.h"
#include "ui/ui_shapes.h"
#include "ui/ui_value_labels.h"
#include "ui/ui_hint_row.h"
#include "ui/ui_input.h"
#include "ui/ui_internal.h"
#include "ui/ui_page_frame.h"
#include "ui/ui_spinner.h"
#include "ui/ui_state.h"
#include "ui/ui_steps.h"
#include "ui/ui_text.h"
#include "ui/ui_theme.h"
#include "ui/ui_top_bar.h"
#include "ui/ui_type_logo.h"

/** Longest console name kept (display_name is shorter); the name is ellipsized to the art box. */
#define NAME_MAX 96

static UiHintLayout s_hints;
static const char CANCEL_LABEL[] = "Cancel";

/* Per-connect state, reset when a new connect begins (ui_connection_get_serial). */
static uint32_t s_serial;
static bool s_serial_valid = false;
static int s_step;
static int s_warned_stage;

/* Console name, ellipsized and measured once per change, never per frame. */
static char s_name_source[NAME_MAX];
static char s_name[NAME_MAX];
static int s_name_w;

void ui_connecting_init(void) {
  ui_spinner_init();
  ui_page_frame_init();
  s_hints.count = 0;
}

/** Width function for ui_ellipsize_to_fit(): the console name's face. */
static int measure_name(const char *text, void *ctx) {
  (void)ctx;
  return ui_text_face_width(UI_FACE_T28, text);
}

/** The active console's display name, or "" when it has none. */
static const char *host_name(const VitaChiakiHost *host) {
  if (!host)
    return "";
  return host->display_name[0] ? host->display_name : host->hostname;
}

/** Refresh the cached name and its width when the console changed. */
static void update_name(const char *name) {
  if (strcmp(name, s_name_source) == 0)
    return;
  snprintf(s_name_source, sizeof(s_name_source), "%s", name);
  ui_ellipsize_to_fit(name, UI_CN_NAME_W, measure_name, NULL, s_name, sizeof(s_name));
  s_name_w = ui_text_face_width(UI_FACE_T28, s_name);
}

/**
 * current_step() - The step to show for the stage the connect is at.
 *
 * A stage the flow does not list (host.c reporting PSN stages for a standby wake that goes out
 * over the Internet, say) is logged once and the screen keeps the step it had.
 */
static int current_step(UiConnectingFlow flow) {
  const UIConnectionStage stage = ui_connection_stage();
  const uint32_t serial = ui_connection_get_serial();
  if (!s_serial_valid || serial != s_serial) {
    s_serial = serial;
    s_serial_valid = true;
    s_step = 0;
    s_warned_stage = -1;
  }

  const int step = ui_connecting_flow_step(flow, stage);
  if (step != UI_FLOW_STEP_NONE) {
    s_step = step;
  } else if ((int)stage != s_warned_stage) {
    s_warned_stage = (int)stage;
    CHIAKI_LOGW(&(context.log),
                "Connecting screen: stage %d is not in the %s flow, keeping step %d", (int)stage,
                ui_connecting_flow_name(flow), s_step);
  }
  return s_step;
}

/** Fill @out with the flow's steps; returns how many. */
static int build_steps(UiConnectingFlow flow, UiStep out[UI_STEPS_MAX]) {
  const int count = ui_connecting_flow_step_count(flow);
  for (int i = 0; i < count; i++) {
    const int stage = ui_connecting_flow_step_stage(flow, i);
    out[i] = (UiStep){ui_connecting_flow_stage_name(stage), ui_connecting_flow_stage_detail(stage)};
  }
  return count;
}

static UiBgMesh s_mesh;
static int s_last_step = -1;
static uint64_t s_step_us = 0;

/** The edge colour of the tile: warning while retrying, error on a live error, else the border. */
static uint32_t tile_edge(const VitaChiakiHost *host) {
  if (!host)
    return UI_HM_CARD_BORDER;
  switch (ui_console_message_class(host->status_hint, host->status_hint_is_error,
                                   host->status_hint_expire_us, ui_anim_now_us())) {
    case UI_CONSOLE_MESSAGE_RETRYING:
      return UI_WARN;
    case UI_CONSOLE_MESSAGE_ERROR:
      return UI_ERR;
    default:
      return UI_HM_CARD_BORDER;
  }
}

static void draw_tile(const VitaChiakiHost *host) {
  UiRect r = {UI_CN_TILE_X, UI_CN_TILE_Y, UI_HM_TILE_W, UI_HM_TILE_H};
  ui_shape9_draw(UI_SHAPE9_LG, r, UI_HM_TILE_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, r, tile_edge(host));
  if (!host)
    return;
  const bool ps5 = chiaki_target_is_ps5(host->target);
  const UiTypeLogo kind = ps5 ? UI_TYPE_LOGO_PS5 : UI_TYPE_LOGO_PS4;
  const int h = 44;
  const int w = ui_type_logo_width(kind, h);
  ui_type_logo_draw(ps5 ? ps5_logo : img_ps4, kind, r.x + (r.w - w) / 2, r.y + (r.h - h) / 2, h,
                    UI_TEXT);
}

/* Mock-up 12: a green check in a soft disc (done), the spinner (current), a grey ring (to come),
 * each 20 px. */
static void draw_step_icon(int cx, int cy, int state) {
  if (state < 0) {
    ui_draw_circle(cx, cy, 10, ui_color_scale_alpha(UI_OK, 0.18f));
    const float xs[3] = {cx - 4.0f, cx - 1.2f, cx + 4.0f};
    const float ys[3] = {cy + 0.2f, cy + 3.0f, cy - 3.0f};
    static const uint8_t OK_RGB[3] = {0x4E, 0xE0, 0x9A};
    ui_bg_stroke(&s_mesh, xs, ys, 3, OK_RGB, 1.0f, 1.8f, 0.0f, 0.0f);
  } else if (state == 0) {
    ui_spinner_draw_arc(cx, cy, UI_ACCENT);
  } else {
    ui_draw_circle_outline(cx, cy, 9, UI_TEXT_3);
  }
}

static const char NOTE_INTERNET[] = "Over the Internet, the first picture takes 20 to 50 s.";

/* What the stream will be: "540p · 60 FPS · Max · Smooth". */
static void footer_text(char *out, size_t size) {
  const char *mode = context.config.display_mode == VITA_DISPLAY_MODE_SMOOTH   ? "Smooth"
                     : context.config.display_mode == VITA_DISPLAY_MODE_LOWEST ? "Lowest latency"
                                                                               : "Current";
  /* "Max · 6 Mbit/s" (ui_label_latency_mode()) */
  const char *lat = ui_label_latency_mode(context.config.latency_mode);
  snprintf(out, size, "%s \xC2\xB7 %s \xC2\xB7 %s \xC2\xB7 %s",
           ui_label_resolution(context.config.resolution),
           ui_label_fps(host_resolution_forces_30fps(context.config.resolution)
                            ? CHIAKI_VIDEO_FPS_PRESET_30
                            : context.config.fps),
           lat, mode);
}

static void draw_connecting(const VitaChiakiHost *host, UiConnectingFlow flow, int step,
                            const UiStep *steps, int count) {
  const uint64_t now = ui_anim_now_us();
  if (step != s_last_step) {
    s_last_step = step;
    s_step_us = now;
  }
  const float t_s = (float)(now % 100000000ULL) / 1000000.0f;
  ui_bg_mesh_reset(&s_mesh, 0.5f);

  draw_tile(host);
  const int x = UI_CN_TEXT_X;
  if (s_name[0])
    ui_text_draw_face_centered_v(UI_FACE_T28, x, UI_CN_NAME_Y, 32, UI_TEXT, s_name);
  ui_text_draw_face_centered_v(UI_FACE_T14, x, UI_CN_NAME_Y + 40, 24, UI_TEXT_2,
                               ui_connecting_flow_title(flow, step));

  /* Rows UI_CN_STEP_PITCH apart from UI_CN_STEPS_Y, 24 high; the icon is centred in its 20 px
   * column, the title after it, and the current step's detail and seconds at the right edge. */
  for (int i = 0; i < count; i++) {
    const int y = UI_CN_STEPS_Y + i * UI_CN_STEP_PITCH;
    const int state = i < step ? -1 : (i == step ? 0 : 1);
    draw_step_icon(x + 10, y + 12, state);
    ui_text_draw_face_centered_v(UI_FACE_T16, x + 32, y, 24, state > 0 ? UI_TEXT_3 : UI_TEXT,
                                 steps[i].title);
    if (state == 0) {
      char right[64];
      const int secs = (int)((now - s_step_us) / 1000000ULL);
      if (steps[i].detail && steps[i].detail[0])
        snprintf(right, sizeof(right), secs >= 2 ? "%s \xC2\xB7 %d s" : "%s", steps[i].detail,
                 secs);
      else
        snprintf(right, sizeof(right), secs >= 2 ? "%d s" : "", secs);
      if (right[0]) {
        const int w = ui_text_face_width(UI_FACE_T14, right);
        ui_text_draw_face_centered_v(UI_FACE_T14, x + UI_CN_BAR_W - w, y, 24, UI_TEXT_3, right);
      }
    }
  }

  /* Progress: the steps done, plus a part of the current one that grows slowly towards 90 %. */
  const float in_step = 1.0f - expf(-(float)(now - s_step_us) / 1500000.0f);
  float p = count > 0 ? ((float)step + 0.9f * in_step) / (float)count : 0.0f;
  if (p > 1.0f)
    p = 1.0f;
  /* Mock-up 12: 4 px, 16 px under the last row (296 with three steps), the note 16 px under it. */
  const int bar_y = UI_CN_STEPS_Y + count * UI_CN_STEP_PITCH + 8;
  const UiRgb acc = ui_theme_current()->accent;
  const uint8_t accent[3] = {acc.r, acc.g, acc.b};
  static const uint8_t WHITE_RGB[3] = {255, 255, 255};
  ui_bg_rect(&s_mesh, (float)x, (float)bar_y, (float)UI_CN_BAR_W, 4.0f, WHITE_RGB, 0.10f);
  ui_bg_rect(&s_mesh, (float)x, (float)bar_y, UI_CN_BAR_W * p, 4.0f, accent, 1.0f);
  const float phase = fmodf(t_s / 1.2f, 1.0f);
  if (p > 0.05f)
    ui_bg_light_bar(&s_mesh, (float)x, (float)bar_y, UI_CN_BAR_W * p, 4.0f, phase, accent, 0.9f);
  ui_bg_mesh_draw(&s_mesh, 1.0f);

  char footer[96];
  const bool internet = flow == UI_FLOW_INTERNET || flow == UI_FLOW_INTERNET_STANDBY;
  if (internet)
    snprintf(footer, sizeof(footer), "%s", NOTE_INTERNET);
  else
    footer_text(footer, sizeof(footer));
  ui_text_draw_face_centered_v(UI_FACE_T14, x, bar_y + 4 + 12, 20, UI_TEXT_3, footer);
}

bool ui_connecting_frame(void) {
  /* A tapped hint acts as that button pressed and released in one frame. */
  UiInput in = *ui_input_snapshot();
  const uint32_t tapped = ui_hint_row_tap(&s_hints, &in);
  if (tapped) {
    in.pressed |= tapped;
    in.touch.pressed = false;
    in.touch.released = false;
    in.touch.down = false;
  }
  const bool cancel = (in.pressed & UI_BTN_CANCEL) != 0;

  const VitaChiakiHost *host = context.active_host;
  const UiConnectingFlow flow = ui_connection_get_flow();
  const int step = current_step(flow);
  update_name(host_name(host));

  UiStep steps[UI_STEPS_MAX];
  const int step_count = build_steps(flow, steps);

  ui_top_bar_draw(NULL);
  draw_connecting(host, flow, step, steps, step_count);

  const UiHintItem hint = {.action = UI_BTN_CANCEL, .label = CANCEL_LABEL};
  ui_hint_row_layout(&s_hints, &hint, 1);
  ui_hint_row_draw(&s_hints);

  return cancel;
}
