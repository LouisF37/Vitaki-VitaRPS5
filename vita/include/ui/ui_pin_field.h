/**
 * @file ui_pin_field.h
 * @brief C17 PinField: eight digit boxes and the Pair and Back buttons (Beta 3, mock-up 5)
 *
 * Interactive component (SPEC 2.0): a struct plus init, draw and input. One focus only, in one of
 * two zones: the digit boxes, or the buttons below them. An empty focused box shows a blinking
 * cursor. The field reports what the screen must do: UI_EVENT_ACTIVATED means Pair with all digits
 * filled, UI_EVENT_CANCELLED means Back (the button, or the Cancel key on an empty field). The
 * Cancel key deletes a digit first, like a backspace. Confirm on the digits of a field that is not
 * full asks for the system number keypad: the screen opens it (ui_pin_field_take_keyboard()) and
 * hands back what was typed (ui_pin_field_set_text()). The D-pad still types without it: Left and
 * Right choose a box, Up and Down change its digit.
 *
 * While the screen waits for the console the field is locked: digits and Pair are dimmed and ignore
 * input, and only Back (which cancels the attempt) stays live.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "ui/ui_component.h"
#include "ui/ui_hint_row.h"
#include "ui/ui_pin_digits.h"
#include "ui/ui_theme.h"

/** The two focus zones. */
typedef enum ui_pin_zone_t {
  UI_PIN_ZONE_DIGITS = 0,
  UI_PIN_ZONE_BUTTONS,
} UiPinZone;

/** The buttons, left to right. */
typedef enum ui_pin_button_t {
  UI_PIN_BUTTON_PAIR = 0,
  UI_PIN_BUTTON_BACK,
  UI_PIN_BUTTON_COUNT
} UiPinButton;

typedef struct ui_pin_field_t {
  int8_t digit[UI_PIN_DIGITS];  ///< 0 to 9, or UI_PIN_EMPTY
  int cur;                      ///< focused box (shown only in the digits zone)
  UiPinZone zone;
  UiPinButton button;  ///< focused button (in the buttons zone)
  bool locked;
  bool want_keyboard;       ///< Confirm or a tap asked for the number keypad
  uint64_t blink_start_us;  ///< the cursor is on at this moment and every UI_PIN_BLINK_MS after

  UiRect box[UI_PIN_DIGITS];                ///< digit boxes (visible and hit)
  UiRect button_rect[UI_PIN_BUTTON_COUNT];  ///< Pair and Back (visible and hit)
} UiPinField;

/** ui_pin_field_init() - Empty boxes, the first one focused, laid out from UI_HM_CONTENT_X. */
void ui_pin_field_init(UiPinField *field);

/**
 * ui_pin_field_set_locked() - Lock the field while the console is asked (the focus goes to Back,
 * which then cancels), or unlock it.
 */
void ui_pin_field_set_locked(UiPinField *field, bool locked);

/** ui_pin_field_is_full() - True when every box holds a digit (Pair is available). */
bool ui_pin_field_is_full(const UiPinField *field);

/** ui_pin_field_value() - The PIN as a number (ui_pin_digits_value()), UI_PIN_EMPTY if not full. */
int ui_pin_field_value(const UiPinField *field);

/**
 * ui_pin_field_take_keyboard() - True once after Confirm or a tap asked for the number keypad.
 */
bool ui_pin_field_take_keyboard(UiPinField *field);

/**
 * ui_pin_field_set_text() - Fill the boxes from the first box with the digits of @text (anything
 * else is skipped, extra digits are dropped). A full field moves the focus to Pair.
 */
void ui_pin_field_set_text(UiPinField *field, const char *text);

/** ui_pin_field_draw() - Draw the boxes, the focused box's cursor, and the buttons. */
void ui_pin_field_draw(const UiPinField *field);

/**
 * ui_pin_field_input() - Move focus, change digits and press buttons.
 * @return UI_EVENT_ACTIVATED (Pair), UI_EVENT_CANCELLED (Back), UI_EVENT_MOVED (something
 *         changed), or UI_EVENT_NONE
 */
UiEvent ui_pin_field_input(UiPinField *field, const UiInput *in);

/**
 * ui_pin_field_hints() - Fill @out with the hint row for the field's state and return how many.
 * Locked: Cancel only. Labels are string literals.
 */
int ui_pin_field_hints(const UiPinField *field, UiHintItem out[UI_HINT_MAX_ITEMS]);
