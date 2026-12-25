/**
 * @file ui_passcode.c
 * @brief The passcode of a protected PS5 profile (see ui_passcode.h)
 */

#include "ui/ui_passcode.h"

#include <string.h>

#include <vita2d.h>

#include <chiaki/session.h>

#include "context.h"
#include "ui/ui_component.h"
#include "ui/ui_graphics.h"
#include "ui/ui_hint_row.h"
#include "ui/ui_input.h"
#include "ui/ui_keyboard.h"
#include "ui/ui_kit.h"
#include "ui/ui_pin_digits.h"
#include "ui/ui_shapes.h"
#include "ui/ui_sound.h"
#include "ui/ui_text.h"
#include "ui/ui_theme.h"
#include "ui/ui_toast.h"

#define DIGITS 4

static const char TITLE[] = "PS5 passcode";
static const char LINE_1[] = "This PS5 profile is protected. Type its four";
static const char LINE_2[] = "digits; VitaPlay forgets them after the game.";
static const char WRONG_1[] = "The PS5 did not accept these digits.";
static const char WRONG_2[] = "Type the passcode of your PS5 profile.";
static const char KEYBOARD_TITLE[] = "PS5 passcode";

static bool s_open = false;
static bool s_wrong = false;
static int8_t s_digit[DIGITS];
static int s_cur = 0;
/* The digits of this game; erased on Home. */
static uint8_t s_known[DIGITS];
static bool s_known_set = false;
static UiHintLayout s_hints;
static UiRect s_box_hit[DIGITS];
static UiRect s_button_hit[2]; /* Cancel, OK */

static bool full(void) {
  for (int i = 0; i < DIGITS; i++)
    if (s_digit[i] == UI_PIN_EMPTY)
      return false;
  return true;
}

static void clear_digits(void) {
  memset(s_digit, UI_PIN_EMPTY, sizeof(s_digit));
  s_cur = 0;
}

static void close_card(void) {
  if (!s_open)
    return;
  s_open = false;
  clear_digits();
  ui_keyboard_abort();
}

static void open_keyboard(void) {
  ui_keyboard_open(UI_KEYBOARD_NUMBER, KEYBOARD_TITLE, "", DIGITS);
}

static void send_digits(const uint8_t digits[DIGITS]) {
  context.stream.passcode_wanted = false;
  const ChiakiErrorCode err = chiaki_session_set_login_pin(&context.stream.session, digits, DIGITS);
  LOGD("PASSCODE/SENT result=%d", (int)err);
}

static void send_typed(void) {
  if (!full())
    return;
  for (int i = 0; i < DIGITS; i++)
    s_known[i] = (uint8_t)('0' + s_digit[i]);
  s_known_set = true;
  close_card();
  send_digits(s_known);
}

void ui_passcode_forget(void) {
  memset(s_known, 0, sizeof(s_known));
  s_known_set = false;
}

void ui_passcode_tick(void) {
  if (!context.stream.passcode_wanted) {
    close_card();
    return;
  }
  if (s_open)
    return;
  if (context.stream.passcode_wrong)
    ui_passcode_forget();
  if (s_known_set) {
    LOGD("PASSCODE/ASKED answered from this game's");
    send_digits(s_known);
    return;
  }
  LOGD("PASSCODE/ASKED again=%d", context.stream.passcode_wrong);
  s_open = true;
  s_wrong = context.stream.passcode_wrong;
  clear_digits();
  open_keyboard();
}

bool ui_passcode_is_open(void) {
  return s_open;
}

static void draw_card(void) {
  vita2d_draw_rectangle(0, 0, VITA_WIDTH, VITA_HEIGHT, ui_layer_color(UI_MSG_SCRIM));
  const UiRect card = {UI_PC_X, UI_PC_Y, UI_PC_W, UI_PC_H};
  ui_shape9_draw(UI_SHAPE9_LG, card, UI_ST_PICK_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, card, UI_HM_CARD_BORDER);
  ui_toast_draw_icon(UI_TOAST_LOCK, UI_PC_X + 24, UI_PC_Y + 24, 32, UI_TEXT);
  ui_text_draw_face_centered_v(UI_FACE_T20, UI_PC_TEXT_X, UI_PC_Y + 24, 32, UI_TEXT, TITLE);
  const uint32_t tone = s_wrong ? UI_WARN : UI_TEXT_2;
  ui_text_draw_face_centered_v(UI_FACE_T14, UI_PC_TEXT_X, UI_PC_Y + 60, 20, tone,
                               s_wrong ? WRONG_1 : LINE_1);
  ui_text_draw_face_centered_v(UI_FACE_T14, UI_PC_TEXT_X, UI_PC_Y + 80, 20, UI_TEXT_2,
                               s_wrong ? WRONG_2 : LINE_2);
  for (int i = 0; i < DIGITS; i++) {
    const UiRect box = {UI_PC_TEXT_X + i * UI_PC_BOX_PITCH, UI_PC_BOX_Y, UI_PC_BOX_W, UI_PC_BOX_H};
    ui_kit_card(box, i == s_cur);
    s_box_hit[i] = box;
    if (s_digit[i] == UI_PIN_EMPTY)
      continue;
    if (i == s_cur) {
      /* The digit being chosen with Up and Down is shown, the others are dots. */
      const char text[2] = {(char)('0' + s_digit[i]), '\0'};
      const int w = ui_text_face_width(UI_FACE_T20, text);
      ui_text_draw_face_centered_v(UI_FACE_T20, box.x + (box.w - w) / 2, box.y, box.h, UI_TEXT,
                                   text);
    } else {
      ui_draw_circle(box.x + box.w / 2, box.y + box.h / 2, 5, UI_TEXT);
    }
  }
  const int right = UI_PC_X + UI_PC_W - 24;
  s_button_hit[1] = (UiRect){right - UI_PC_BTN_W, UI_PC_BTN_Y, UI_PC_BTN_W, UI_HM_BTN_H};
  s_button_hit[0] = (UiRect){s_button_hit[1].x - UI_HM_BTN_GAP - UI_PC_BTN_W, UI_PC_BTN_Y,
                             UI_PC_BTN_W, UI_HM_BTN_H};
  ui_kit_button(s_button_hit[0], "Cancel", false, false, false);
  ui_kit_button(s_button_hit[1], "OK", true, false, !full());
}

static int build_hints(UiHintItem out[UI_HINT_MAX_ITEMS]) {
  int n = 0;
  out[n++] = (UiHintItem){.action = UI_BTN_CONFIRM, .label = full() ? "OK" : "Number pad"};
  out[n++] = (UiHintItem){.action = UI_BTN_CLEAR, .label = "Delete"};
  out[n++] = (UiHintItem){.action = UI_BTN_CANCEL, .label = "Cancel"};
  return n;
}

bool ui_passcode_frame(void) {
  if (!s_open)
    return false;
  bool cancel = false;
  if (ui_keyboard_running()) {
    char text[UI_KEYBOARD_MAX_BYTES];
    if (ui_keyboard_poll(text, sizeof(text)) == UI_KEYBOARD_DONE) {
      clear_digits();
      for (const char *c = text; *c && s_cur < DIGITS; c++)
        if (*c >= '0' && *c <= '9')
          s_digit[s_cur++] = (int8_t)(*c - '0');
      if (s_cur >= DIGITS)
        s_cur = DIGITS - 1;
      memset(text, 0, sizeof(text));
      if (full()) {
        send_typed();
        return false;
      }
    }
  } else {
    UiInput in = *ui_input_snapshot();
    in.pressed |= ui_hint_row_tap(&s_hints, &in);
    if (ui_touch_tap(&in)) {
      if (ui_rect_contains(s_button_hit[0], in.touch.x, in.touch.y))
        cancel = true;
      else if (ui_rect_contains(s_button_hit[1], in.touch.x, in.touch.y) && full())
        in.pressed |= UI_BTN_CONFIRM;
      for (int i = 0; i < DIGITS; i++)
        if (ui_rect_contains(s_box_hit[i], in.touch.x, in.touch.y))
          open_keyboard();
    }
    if ((in.repeat & UI_BTN_LEFT) && s_cur > 0)
      s_cur--;
    if ((in.repeat & UI_BTN_RIGHT) && s_cur < DIGITS - 1)
      s_cur++;
    if (in.repeat & (UI_BTN_UP | UI_BTN_DOWN))
      s_digit[s_cur] = (int8_t)ui_pin_digit_step(s_digit[s_cur], (in.repeat & UI_BTN_UP) != 0);
    if (in.pressed & UI_BTN_CLEAR) {
      if (s_digit[s_cur] == UI_PIN_EMPTY && s_cur > 0)
        s_cur--;
      s_digit[s_cur] = UI_PIN_EMPTY;
    }
    if (in.pressed & UI_BTN_CANCEL)
      cancel = true;
    if (in.pressed & UI_BTN_CONFIRM) {
      ui_sound_play(UI_SOUND_OPEN);
      if (full()) {
        send_typed();
        return false;
      }
      open_keyboard();
    }
  }
  draw_card();
  UiHintItem hints[UI_HINT_MAX_ITEMS];
  const int hint_count = build_hints(hints);
  ui_hint_row_layout(&s_hints, hints, hint_count);
  ui_hint_row_draw(&s_hints);
  if (cancel) {
    ui_sound_play(UI_SOUND_BACK);
    context.stream.passcode_wanted = false;
    close_card();
  }
  return cancel;
}
