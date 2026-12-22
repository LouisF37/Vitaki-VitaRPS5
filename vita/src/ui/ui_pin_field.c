/**
 * @file ui_pin_field.c
 * @brief C17 PinField (see ui_pin_field.h)
 */

#include "ui/ui_pin_field.h"

#include <stdbool.h>

#include <vita2d.h>

#include "ui/ui_animation.h"
#include "ui/ui_constants.h"
#include "ui/ui_graphics.h"
#include "ui/ui_kit.h"
#include "ui/ui_text.h"

/** Digits 0 to 9 as strings, for drawing without formatting. */
#define DIGIT_VALUES 10
static const char *const DIGIT_TEXT[DIGIT_VALUES] = {"0", "1", "2", "3", "4",
                                                     "5", "6", "7", "8", "9"};

static const char LABEL_PAIR[] = "Pair";
static const char LABEL_PAIRING[] = "Pairing...";
static const char LABEL_BACK[] = "Back";
static const char LABEL_CANCEL[] = "Cancel";
static const char HINT_TYPE[] = "Type";
static const char HINT_DELETE[] = "Delete";
static const char HINT_CHANGE[] = "Change";

/** Width of each digit in the T20 face, measured in ui_pin_field_init(). */
static int s_digit_w[DIGIT_VALUES];

/** True when box @i is focused: the digits zone, and not while locked. */
static bool box_focused(const UiPinField *f, int i) {
  return f->zone == UI_PIN_ZONE_DIGITS && !f->locked && i == f->cur;
}

/** True when any box holds a digit. */
static bool has_digits(const UiPinField *f) {
  for (int i = 0; i < UI_PIN_DIGITS; i++)
    if (f->digit[i] != UI_PIN_EMPTY)
      return true;
  return false;
}

/** Restart the cursor blink so it is on right after a move or an edit. */
static void restart_blink(UiPinField *f) {
  f->blink_start_us = ui_anim_now_us();
}

void ui_pin_field_init(UiPinField *f) {
  for (int d = 0; d < DIGIT_VALUES; d++)
    s_digit_w[d] = ui_text_face_width(UI_FACE_T20, DIGIT_TEXT[d]);

  *f = (UiPinField){0};
  for (int i = 0; i < UI_PIN_DIGITS; i++) {
    f->digit[i] = UI_PIN_EMPTY;
    f->box[i] =
        (UiRect){UI_HM_CONTENT_X + i * UI_PIN_PITCH, UI_PIN_ROW_Y, UI_PIN_BOX_W, UI_PIN_BOX_H};
  }
  for (int i = 0; i < UI_PIN_BUTTON_COUNT; i++)
    f->button_rect[i] = (UiRect){UI_HM_CONTENT_X + i * (UI_PIN_BTN_W + UI_PIN_BTN_GAP),
                                 UI_PIN_BTN_Y, UI_PIN_BTN_W, UI_HM_BTN_H};
  f->zone = UI_PIN_ZONE_DIGITS;
  f->button = UI_PIN_BUTTON_PAIR;
  restart_blink(f);
}

void ui_pin_field_set_locked(UiPinField *f, bool locked) {
  f->locked = locked;
  if (locked) {
    f->zone = UI_PIN_ZONE_BUTTONS;
    f->button = UI_PIN_BUTTON_BACK;
  }
}

bool ui_pin_field_is_full(const UiPinField *f) {
  return ui_pin_digits_full(f->digit);
}

int ui_pin_field_value(const UiPinField *f) {
  return ui_pin_digits_value(f->digit);
}

bool ui_pin_field_take_keyboard(UiPinField *f) {
  const bool want = f->want_keyboard;
  f->want_keyboard = false;
  return want;
}

void ui_pin_field_set_text(UiPinField *f, const char *text) {
  for (int i = 0; i < UI_PIN_DIGITS; i++)
    f->digit[i] = UI_PIN_EMPTY;
  int n = 0;
  for (const char *c = text; c && *c && n < UI_PIN_DIGITS; c++)
    if (*c >= '0' && *c <= '9')
      f->digit[n++] = (int8_t)(*c - '0');
  if (n == UI_PIN_DIGITS) {
    f->zone = UI_PIN_ZONE_BUTTONS;
    f->button = UI_PIN_BUTTON_PAIR;
    f->cur = UI_PIN_DIGITS - 1;
  } else {
    f->zone = UI_PIN_ZONE_DIGITS;
    f->cur = n;
  }
  restart_blink(f);
}

/* ============================================================================
 * Draw
 * ============================================================================ */

/** Draw box @i: a card, its digit or the blinking cursor of the focused empty box. */
static void draw_box(const UiPinField *f, int i, float k) {
  const UiRect b = f->box[i];
  const bool focused = box_focused(f, i);
  ui_kit_card(b, focused);
  const int digit = f->digit[i];
  if (digit != UI_PIN_EMPTY) {
    ui_text_draw_face_centered_v(UI_FACE_T20, b.x + (b.w - s_digit_w[digit]) / 2, b.y, b.h,
                                 ui_color_scale_alpha(UI_TEXT, k), DIGIT_TEXT[digit]);
  } else if (focused) {
    const bool on =
        (int)ui_anim_elapsed_ms(f->blink_start_us) % UI_PIN_BLINK_MS < UI_PIN_BLINK_MS / 2;
    vita2d_draw_rectangle(
        (float)(b.x + (b.w - UI_PIN_CURSOR_W) / 2), (float)(b.y + (b.h - UI_PIN_CURSOR_H) / 2),
        (float)UI_PIN_CURSOR_W, (float)UI_PIN_CURSOR_H,
        ui_layer_color(on ? UI_TEXT
                          : ui_color_scale_alpha(UI_TEXT, (float)UI_PIN_CURSOR_LOW_PCT / 100.0f)));
  }
}

void ui_pin_field_draw(const UiPinField *f) {
  const float k = f->locked ? (float)UI_PIN_LOCKED_PCT / 100.0f : 1.0f;
  for (int i = 0; i < UI_PIN_DIGITS; i++)
    draw_box(f, i, k);
  const bool buttons = f->zone == UI_PIN_ZONE_BUTTONS;
  ui_kit_button(f->button_rect[UI_PIN_BUTTON_PAIR], f->locked ? LABEL_PAIRING : LABEL_PAIR, true,
                buttons && f->button == UI_PIN_BUTTON_PAIR, f->locked || !ui_pin_field_is_full(f));
  ui_kit_button(f->button_rect[UI_PIN_BUTTON_BACK], f->locked ? LABEL_CANCEL : LABEL_BACK, false,
                buttons && f->button == UI_PIN_BUTTON_BACK, false);
}

/* ============================================================================
 * Input
 * ============================================================================ */

/** Step the focused digit up or down. */
static void step_digit(UiPinField *f, bool upward) {
  f->digit[f->cur] = (int8_t)ui_pin_digit_step(f->digit[f->cur], upward);
}

/**
 * delete_digit() - The Cancel key as a backspace: clear the focused box, or the one before it when
 * it is empty, and focus the cleared box. Returns false when there was nothing to delete.
 */
static bool delete_digit(UiPinField *f) {
  if (!has_digits(f))
    return false;
  if (f->zone == UI_PIN_ZONE_BUTTONS) {
    f->zone = UI_PIN_ZONE_DIGITS;
    f->cur = UI_PIN_DIGITS - 1;
  }
  if (f->digit[f->cur] == UI_PIN_EMPTY && f->cur > 0)
    f->cur--;
  f->digit[f->cur] = UI_PIN_EMPTY;
  return true;
}

/** Press button @which: Pair only with every digit typed. */
static UiEvent press_button(const UiPinField *f, UiPinButton which) {
  if (which == UI_PIN_BUTTON_BACK)
    return UI_EVENT_CANCELLED;
  return ui_pin_field_is_full(f) && !f->locked ? UI_EVENT_ACTIVATED : UI_EVENT_NONE;
}

/** A tap: a button presses it; a box focuses it and asks for the keypad. */
static UiEvent tap(UiPinField *f, float x, float y) {
  for (int i = 0; i < UI_PIN_BUTTON_COUNT; i++)
    if (ui_rect_contains(f->button_rect[i], x, y))
      return press_button(f, (UiPinButton)i);
  if (f->locked)
    return UI_EVENT_NONE;
  for (int i = 0; i < UI_PIN_DIGITS; i++) {
    if (ui_rect_contains(f->box[i], x, y)) {
      f->cur = i;
      f->zone = UI_PIN_ZONE_DIGITS;
      f->want_keyboard = true;
      return UI_EVENT_MOVED;
    }
  }
  return UI_EVENT_NONE;
}

/** D-pad and Confirm in the digits zone. */
static UiEvent keys_in_digits(UiPinField *f, const UiInput *in) {
  if (in->repeat & UI_BTN_LEFT) {
    if (f->cur > 0)
      f->cur--;
  } else if (in->repeat & UI_BTN_RIGHT) {
    if (f->cur < UI_PIN_DIGITS - 1) {
      f->cur++;
    } else {
      f->zone = UI_PIN_ZONE_BUTTONS;
      f->button = ui_pin_field_is_full(f) ? UI_PIN_BUTTON_PAIR : UI_PIN_BUTTON_BACK;
    }
  } else if (in->repeat & UI_BTN_UP) {
    step_digit(f, true);
  } else if (in->repeat & UI_BTN_DOWN) {
    step_digit(f, false);
  } else if (in->pressed & UI_BTN_CONFIRM) {
    if (ui_pin_field_is_full(f))
      return UI_EVENT_ACTIVATED;
    f->want_keyboard = true;
  } else {
    return UI_EVENT_NONE;
  }
  return UI_EVENT_MOVED;
}

/** D-pad and Confirm in the buttons zone. */
static UiEvent keys_in_buttons(UiPinField *f, const UiInput *in) {
  if (in->pressed & UI_BTN_CONFIRM)
    return press_button(f, f->button);
  if (f->locked)
    return UI_EVENT_NONE;
  if ((in->repeat & UI_BTN_LEFT) && f->button == UI_PIN_BUTTON_BACK && ui_pin_field_is_full(f)) {
    f->button = UI_PIN_BUTTON_PAIR;
  } else if ((in->repeat & UI_BTN_RIGHT) && f->button == UI_PIN_BUTTON_PAIR) {
    f->button = UI_PIN_BUTTON_BACK;
  } else if (in->repeat & (UI_BTN_UP | UI_BTN_LEFT)) {
    f->zone = UI_PIN_ZONE_DIGITS;
    f->cur = UI_PIN_DIGITS - 1;
  } else {
    return UI_EVENT_NONE;
  }
  return UI_EVENT_MOVED;
}

UiEvent ui_pin_field_input(UiPinField *f, const UiInput *in) {
  UiEvent ev = UI_EVENT_NONE;
  if (in->pressed & UI_BTN_CANCEL) {
    if (f->locked || !delete_digit(f))
      return UI_EVENT_CANCELLED;
    ev = UI_EVENT_MOVED;
  } else if (ui_touch_tap(in)) {
    ev = tap(f, in->touch.x, in->touch.y);
  } else if (f->zone == UI_PIN_ZONE_BUTTONS) {
    ev = keys_in_buttons(f, in);
  } else if (!f->locked) {
    ev = keys_in_digits(f, in);
  }
  if (ev == UI_EVENT_MOVED)
    restart_blink(f);
  return ev;
}

int ui_pin_field_hints(const UiPinField *f, UiHintItem out[UI_HINT_MAX_ITEMS]) {
  int n = 0;
  if (f->locked) {
    out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = LABEL_CANCEL};
    return n;
  }
  const bool full = ui_pin_field_is_full(f);
  if (f->zone == UI_PIN_ZONE_BUTTONS)
    out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM,
                            .label = f->button == UI_PIN_BUTTON_PAIR ? LABEL_PAIR : LABEL_BACK};
  else
    out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = full ? LABEL_PAIR : HINT_TYPE};
  out[n++] =
      (UiHintItem){.action = UI_BTN_CANCEL, .label = has_digits(f) ? HINT_DELETE : LABEL_BACK};
  if (f->zone == UI_PIN_ZONE_DIGITS)
    out[n++] =
        (UiHintItem){.action = UI_BTN_UP | UI_BTN_DOWN, .label = HINT_CHANGE, .low_priority = true};
  return n;
}
