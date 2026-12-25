/**
 * @file ui_connecting.c
 * @brief Connecting screen (VitaPlay 0.1.29, mock-up 03)
 *
 * The console's tile on the left (its edge takes the warning or error colour while the console says
 * it is retrying or failing), its name and the way VitaPlay takes to it, then the three steps a
 * player reads (done: a green check; current: the small spinner, with the route and the seconds at
 * the right; to come: a grey ring), a 4 px progress bar with a light running along the part done,
 * and a tip to read meanwhile. Circle, or a tap on its hint, cancels. When the PS5 profile has a
 * passcode, its card (ui_passcode.h) comes over the screen.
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
#include "ui/ui_hint_row.h"
#include "ui/ui_input.h"
#include "ui/ui_internal.h"
#include "ui/ui_kit.h"
#include "ui/ui_page_frame.h"
#include "ui/ui_passcode.h"
#include "ui/ui_spinner.h"
#include "ui/ui_state.h"
#include "ui/ui_text.h"
#include "ui/ui_theme.h"
#include "ui/ui_top_bar.h"
#include "ui/ui_type_logo.h"

/** Longest console name kept (display_name is shorter); the name is ellipsized to the art box. */
#define NAME_MAX 96

static UiHintLayout s_hints;
static const char CANCEL_LABEL[] = "Cancel";

static const char TIP_TITLE[] = "While you wait";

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

/** Refresh the cached name and its width when the console changed. */
static void update_name(const char *name) {
  if (strcmp(name, s_name_source) == 0)
    return;
  snprintf(s_name_source, sizeof(s_name_source), "%s", name);
  ui_ellipsize_to_fit(name, UI_CN_NAME_W, measure_name, NULL, s_name, sizeof(s_name));
  s_name_w = ui_text_face_width(UI_FACE_T28, s_name);
}

static UiBgMesh s_mesh;
/* The step shown, the route and the connection it belongs to, and since when: a new route begins
 * the seconds again. */
static int s_last_step = -1;
static HostRoute s_last_route = HOST_ROUTE_AUTO;
static uint32_t s_last_serial = 0;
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
  ui_type_logo_draw(ps5 ? UI_TYPE_LOGO_PS5 : UI_TYPE_LOGO_PS4, r, UI_TEXT);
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

static void draw_connecting(const VitaChiakiHost *host) {
  const uint64_t now = ui_anim_now_us();
  const UIConnectionStage stage = ui_connection_stage();
  const HostRoute route = ui_connection_get_route();
  const uint32_t serial = ui_connection_get_serial();
  const bool ps5 = !host || chiaki_target_is_ps5(host->target);
  const int step = ui_connecting_step(stage);
  if (step != s_last_step || route != s_last_route || serial != s_last_serial) {
    s_last_step = step;
    s_last_route = route;
    s_last_serial = serial;
    s_step_us = now;
  }
  const float t_s = (float)(now % 100000000ULL) / 1000000.0f;
  ui_bg_mesh_reset(&s_mesh, 0.5f);

  draw_tile(host);
  const int x = UI_CN_TEXT_X;
  if (s_name[0])
    ui_text_draw_face_centered_v(UI_FACE_T28, x, UI_CN_NAME_Y, 32, UI_TEXT, s_name);
  ui_text_draw_face_centered_v(
      UI_FACE_T14, x, UI_CN_NAME_Y + 40, 24, UI_TEXT_2,
      ui_connecting_route_line(route, stage == UI_CONNECTION_STAGE_WAKING));

  /* Rows UI_CN_STEP_PITCH apart from UI_CN_STEPS_Y, 24 high; the icon is centred in its 20 px
   * column, the title after it, and the current step's detail and seconds at the right edge. */
  for (int i = 0; i < UI_CONNECTING_STEPS; i++) {
    const int y = UI_CN_STEPS_Y + i * UI_CN_STEP_PITCH;
    const int state = i < step ? -1 : (i == step ? 0 : 1);
    draw_step_icon(x + 10, y + 12, state);
    ui_text_draw_face_centered_v(UI_FACE_T16, x + 32, y, 24, state > 0 ? UI_TEXT_3 : UI_TEXT,
                                 ui_connecting_step_title(i, ps5));
    if (state == 0) {
      char right[64];
      const int secs = (int)((now - s_step_us) / 1000000ULL);
      const char *detail = ui_passcode_is_open() ? "Waiting for the passcode"
                                                 : ui_connecting_step_detail(stage, route);
      if (secs >= 2 && !ui_passcode_is_open())
        snprintf(right, sizeof(right), "%s \xC2\xB7 %d s", detail, secs);
      else
        snprintf(right, sizeof(right), "%s", detail);
      const int w = ui_text_face_width(UI_FACE_T14, right);
      ui_text_draw_face_centered_v(UI_FACE_T14, x + UI_CN_BAR_W - w, y, 24, UI_TEXT_3, right);
    }
  }

  /* Progress: the steps done, plus a part of the current one that grows slowly towards 90 %. */
  const float in_step = 1.0f - expf(-(float)(now - s_step_us) / 1500000.0f);
  float p = ((float)step + 0.9f * in_step) / (float)UI_CONNECTING_STEPS;
  if (p > 1.0f)
    p = 1.0f;
  const int bar_y = UI_CN_STEPS_Y + UI_CONNECTING_STEPS * UI_CN_STEP_PITCH + 8;
  const UiRgb acc = ui_theme_current()->accent;
  const uint8_t accent[3] = {acc.r, acc.g, acc.b};
  static const uint8_t WHITE_RGB[3] = {255, 255, 255};
  ui_bg_rect(&s_mesh, (float)x, (float)bar_y, (float)UI_CN_BAR_W, 4.0f, WHITE_RGB, 0.10f);
  ui_bg_rect(&s_mesh, (float)x, (float)bar_y, UI_CN_BAR_W * p, 4.0f, accent, 1.0f);
  const float phase = fmodf(t_s / 1.2f, 1.0f);
  if (p > 0.05f)
    ui_bg_light_bar(&s_mesh, (float)x, (float)bar_y, UI_CN_BAR_W * p, 4.0f, phase, accent, 0.9f);
  ui_bg_mesh_draw(&s_mesh, 1.0f);

  /* The tip: one per connection. */
  const UiRect tip = {UI_CN_TILE_X, UI_CN_TIP_Y, UI_HM_CONTENT_W, UI_CN_TIP_H};
  ui_kit_card(tip, false);
  ui_text_draw_face_centered_v(UI_FACE_T14, tip.x + UI_S2, tip.y + 12, 24, UI_TEXT_3, TIP_TITLE);
  ui_text_draw_face_centered_v(UI_FACE_T16, tip.x + UI_S2, tip.y + 36, 24, UI_TEXT_2,
                               ui_connecting_tip(serial));
}

bool ui_connecting_frame(void) {
  /* The passcode's card takes every button while it is open. */
  const bool passcode = ui_passcode_is_open();
  /* A tapped hint acts as that button pressed and released in one frame. */
  UiInput in = {0};
  if (!passcode) {
    in = *ui_input_snapshot();
    in.pressed |= ui_hint_row_tap(&s_hints, &in);
  }
  bool cancel = (in.pressed & UI_BTN_CANCEL) != 0;

  const VitaChiakiHost *host = context.active_host;
  update_name(host ? host_label(host) : "");

  ui_top_bar_draw(NULL);
  draw_connecting(host);

  if (passcode) {
    if (ui_passcode_frame())
      cancel = true;
  } else {
    const UiHintItem hint = {.action = UI_BTN_CANCEL, .label = CANCEL_LABEL};
    ui_hint_row_layout(&s_hints, &hint, 1);
    ui_hint_row_draw(&s_hints);
  }
  return cancel;
}
