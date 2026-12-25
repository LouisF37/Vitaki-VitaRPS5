/**
 * @file ui_popup.c
 * @brief C11 Popup (SPEC.md C11)
 */

#include "ui/ui_popup.h"

#include <string.h>

#include <vita2d.h>

#include "ui/ui_animation.h"
#include "ui/ui_chrome_layout.h"
#include "ui/ui_constants.h"
#include "ui/ui_freeze.h"
#include "ui/ui_kit.h"
#include "ui/ui_motion.h"
#include "ui/ui_shapes.h"
#include "ui/ui_text.h"
#include "ui/ui_theme.h"

static const char DEFAULT_CANCEL_LABEL[] = "Cancel";
static const char DEFAULT_CONFIRM_LABEL[] = "Select";

/** Placement of a popup size: the card's top edge and height. */
typedef struct size_spec_t {
  int y;
  int h;
} SizeSpec;

static const SizeSpec SIZE_SPECS[] = {
    [UI_POPUP_SIZE_S] = {UI_POPUP_S_Y, UI_POPUP_S_H},
    [UI_POPUP_SIZE_M] = {UI_POPUP_M_Y, UI_POPUP_M_H},
    [UI_POPUP_SIZE_L] = {UI_POPUP_L_Y, UI_POPUP_L_H},
    [UI_POPUP_SIZE_FIT] = {0, 0}, /* measured in ui_popup_open() */
};

static int measure_t20(const char *s, void *ctx) {
  (void)ctx;
  return ui_text_face_width(UI_FACE_T20, s);
}

static int measure_t14(const char *s, void *ctx) {
  (void)ctx;
  return ui_text_face_width(UI_FACE_T14, s);
}

/** Place the buttons, UI_POPUP_BUTTON_MAX_W each (narrower when they do not fit), right-aligned
 * in the bar at @bar_y. */
static void layout_buttons(UiPopup *p, const UiPopupSpec *spec, int card_x, int card_w, int bar_y) {
  const int inner_w = card_w - 2 * UI_POPUP_PAD;
  const int right = card_x + card_w - UI_POPUP_PAD;
  int w = (inner_w - UI_POPUP_BUTTON_GAP * (spec->button_count - 1)) / spec->button_count;
  if (w > UI_POPUP_BUTTON_MAX_W)
    w = UI_POPUP_BUTTON_MAX_W;
  for (int i = 0; i < spec->button_count; i++) {
    const int x =
        right - (spec->button_count - i) * w - (spec->button_count - 1 - i) * UI_POPUP_BUTTON_GAP;
    p->buttons[i].label = spec->buttons[i];
    p->buttons[i].rect = (UiRect){x, bar_y, w, UI_HM_BTN_H};
  }
}

void ui_popup_open(UiPopup *p, const UiPopupSpec *spec) {
  memset(p, 0, sizeof(*p));
  const int card_w = spec->wide ? UI_POPUP_WIDE_W : UI_POPUP_W;
  const int card_x = (VITA_WIDTH - card_w) / 2;
  const int inner_x = card_x + UI_POPUP_PAD;
  const int inner_w = card_w - 2 * UI_POPUP_PAD;

  p->open = true;
  p->size = spec->size;
  p->icon = spec->icon;
  p->icon_color = spec->icon_color ? spec->icon_color : UI_TEXT;
  p->button_count = spec->button_count;
  p->focus = spec->default_focus;
  p->cancel_button = spec->cancel_button;
  p->cancel_label = spec->cancel_label ? spec->cancel_label : DEFAULT_CANCEL_LABEL;
  p->confirm_label = spec->confirm_label ? spec->confirm_label : DEFAULT_CONFIRM_LABEL;

  /* Header: the icon and the title share the first line; the subtitle and the body follow under
   * the title, indented with it. Laid out from 0, then moved to the card's top. */
  const int icon_w = spec->icon ? UI_POPUP_ICON + UI_POPUP_ICON_GAP : 0;
  const int text_x = inner_x + icon_w;
  const int text_w = inner_w - icon_w;
  p->left_x = inner_x;
  p->title_x = text_x;
  int y = UI_POPUP_PAD;
  p->title_y = y;
  ui_ellipsize_to_fit(spec->title, text_w, measure_t20, NULL, p->title, sizeof(p->title));
  y += UI_POPUP_TITLE_LINE;
  if (spec->subtitle) {
    ui_ellipsize_to_fit(spec->subtitle, text_w, measure_t14, NULL, p->subtitle,
                        sizeof(p->subtitle));
    p->subtitle_y = y;
    y += UI_POPUP_LINE;
  }
  if (spec->body) {
    ui_text_wrap_lines(spec->body, text_w,
                       spec->long_body ? UI_POPUP_LONG_LINES : UI_WRAP_MAX_LINES, measure_t14, NULL,
                       &p->body);
    p->body_y = y + UI_POPUP_BODY_GAP;
    y = p->body_y + p->body.count * UI_POPUP_LINE;
  }
  if (spec->row_count > 0) {
    p->row_count = spec->row_count > UI_POPUP_MAX_ROWS ? UI_POPUP_MAX_ROWS : spec->row_count;
    for (int i = 0; i < p->row_count; i++) {
      p->row_labels[i] = spec->row_labels[i];
      p->row_values[i] = spec->row_values[i];
    }
    p->rows_y = y + UI_POPUP_PAD;
    y = p->rows_y + p->row_count * UI_POPUP_ROW_H;
  }
  if (spec->after) {
    ui_text_wrap(spec->after, text_w, measure_t14, NULL, &p->after);
    p->after_y = y + UI_POPUP_PAD;
    y = p->after_y + p->after.count * UI_POPUP_LINE;
  }

  SizeSpec size = SIZE_SPECS[spec->size];
  if (spec->size == UI_POPUP_SIZE_FIT) {
    size.h = y + (spec->button_count > 0 ? UI_POPUP_FIT_GAP + UI_HM_BTN_H : 0) + UI_POPUP_PAD;
    size.y = (VITA_HEIGHT - size.h) / 2;
  }
  p->title_y += size.y;
  if (p->subtitle_y)
    p->subtitle_y += size.y;
  if (spec->body)
    p->body_y += size.y;
  p->rows_y += size.y;
  p->after_y += size.y;
  y += size.y;
  p->visible = (UiRect){card_x, size.y, card_w, size.h};

  const int bottom = size.y + size.h - UI_POPUP_PAD;
  const int bar_y = bottom - UI_HM_BTN_H;
  if (spec->button_count > 0)
    layout_buttons(p, spec, card_x, card_w, bar_y);
  p->content = (UiRect){inner_x, y, inner_w, (spec->button_count > 0 ? bar_y : bottom) - y};

  ui_freeze_request();
}

void ui_popup_close(UiPopup *p) {
  if (!p->open)
    return;
  p->open = false;
  ui_freeze_release();
}

void ui_popup_enter(const UiPopup *p, int *dy, float *alpha) {
  float e = 0.0f;
  if (p->enter_start_us != 0) {
    e = UI_EASE_OUT(
        ui_motion_progress(ui_anim_elapsed_ms(p->enter_start_us), 0.0f, (float)UI_POPUP_ENTER_MS));
  }
  *dy = (int)((1.0f - e) * (float)UI_RISE_PX + 0.5f);
  *alpha = e;
}

void ui_popup_draw(const UiPopup *p) {
  if (!p->open || p->enter_start_us == 0)
    return;

  int dy;
  float k;
  ui_popup_enter(p, &dy, &k);

  vita2d_draw_rectangle(0.0f, 0.0f, (float)VITA_WIDTH, (float)VITA_HEIGHT,
                        ui_color_scale_alpha(UI_MSG_SCRIM, k));

  ui_layer_set_alpha(k);
  UiRect card = p->visible;
  card.y += dy;
  /* Beta 3: the message card of mock-up 6, opaque, with a faint border. */
  ui_shape9_draw(UI_SHAPE9_LG, card, UI_MSG_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, card, UI_MSG_BORDER);

  if (p->icon) {
    const float scale = (float)UI_POPUP_ICON / (float)vita2d_texture_get_height(p->icon);
    vita2d_draw_texture_tint_scale(p->icon, (float)p->left_x, (float)(p->title_y + dy), scale,
                                   scale, ui_layer_color(p->icon_color));
  }
  ui_text_draw_face_centered_v(UI_FACE_T20, p->title_x, p->title_y + dy, UI_POPUP_TITLE_LINE,
                               UI_TEXT, p->title);
  if (p->subtitle_y != 0) {
    ui_text_draw_face_centered_v(UI_FACE_T14, p->title_x, p->subtitle_y + dy, UI_POPUP_LINE,
                                 UI_TEXT_2, p->subtitle);
  }
  for (int i = 0; i < p->body.count; i++) {
    ui_text_draw_face_centered_v(UI_FACE_T14, p->title_x, p->body_y + i * UI_POPUP_LINE + dy,
                                 UI_POPUP_LINE, UI_TEXT_2, p->body.lines[i]);
  }
  /* The table: a rule above each row and under the last, the value right-aligned. */
  const int row_right = card.x + card.w - UI_POPUP_PAD;
  for (int i = 0; i < p->row_count; i++) {
    const int ry = p->rows_y + i * UI_POPUP_ROW_H + dy;
    ui_kit_rule(p->title_x, ry, row_right - p->title_x);
    ui_text_draw_face_centered_v(UI_FACE_T14, p->title_x, ry, UI_POPUP_ROW_H, UI_TEXT,
                                 p->row_labels[i]);
    const int vw = ui_text_face_width(UI_FACE_T14, p->row_values[i]);
    ui_text_draw_face_centered_v(UI_FACE_T14, row_right - vw, ry, UI_POPUP_ROW_H, UI_TEXT_2,
                                 p->row_values[i]);
    if (i == p->row_count - 1)
      ui_kit_rule(p->title_x, ry + UI_POPUP_ROW_H, row_right - p->title_x);
  }
  for (int i = 0; i < p->after.count; i++) {
    ui_text_draw_face_centered_v(UI_FACE_T14, p->title_x, p->after_y + i * UI_POPUP_LINE + dy,
                                 UI_POPUP_LINE, UI_TEXT_2, p->after.lines[i]);
  }
  for (int i = 0; i < p->button_count; i++) {
    UiRect r = p->buttons[i].rect;
    r.y += dy;
    ui_kit_button(r, p->buttons[i].label, i == p->button_count - 1, i == p->focus, false);
  }
  ui_layer_set_alpha(1.0f);
}

UiEvent ui_popup_input(UiPopup *p, const UiInput *in) {
  if (!p->open)
    return UI_EVENT_NONE;
  if (p->enter_start_us == 0)
    p->enter_start_us = ui_anim_now_us();

  if (in->pressed & UI_BTN_CANCEL)
    return UI_EVENT_CANCELLED;
  if ((in->repeat & UI_BTN_LEFT) && p->focus > 0) {
    p->focus--;
    return UI_EVENT_MOVED;
  }
  if ((in->repeat & UI_BTN_RIGHT) && p->focus < p->button_count - 1) {
    p->focus++;
    return UI_EVENT_MOVED;
  }
  if ((in->pressed & UI_BTN_CONFIRM) && p->button_count > 0) {
    p->activated = p->focus;
    return UI_EVENT_ACTIVATED;
  }
  if (ui_touch_tap(in)) {
    for (int i = 0; i < p->button_count; i++) {
      if (ui_rect_contains(p->buttons[i].rect, in->touch.x, in->touch.y)) {
        p->focus = i;
        p->activated = i;
        return UI_EVENT_ACTIVATED;
      }
    }
    if (!ui_rect_contains(p->visible, in->touch.x, in->touch.y))
      return UI_EVENT_CANCELLED;
  }
  return UI_EVENT_NONE;
}

int ui_popup_hints(const UiPopup *p, UiHintItem out[UI_HINT_MAX_ITEMS]) {
  const char *cancel_label =
      p->cancel_button >= 0 ? p->buttons[p->cancel_button].label : p->cancel_label;
  int n = 0;

  if (p->button_count == 0) {
    out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = p->confirm_label};
    out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = cancel_label};
    return n;
  }
  out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = p->buttons[p->focus].label};
  if (p->button_count > 1 && p->focus != p->cancel_button)
    out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = cancel_label};
  return n;
}
