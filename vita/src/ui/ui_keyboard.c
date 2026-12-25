/**
 * @file ui_keyboard.c
 * @brief The Vita's system keyboard for one line of text (see ui_keyboard.h)
 */

#include "ui/ui_keyboard.h"

#include <string.h>

#include <psp2/common_dialog.h>
#include <psp2/ime_dialog.h>

#include "context.h"
#include "ui/ui_utf16.h"

#define TITLE_UNITS 64

static bool s_running = false;
static bool s_aborted = false;
static SceWChar16 s_input[UI_KEYBOARD_MAX_CHARS + 1];
static SceWChar16 s_initial[UI_KEYBOARD_MAX_CHARS + 1];
static SceWChar16 s_title[TITLE_UNITS];

bool ui_keyboard_open(UiKeyboardKind kind, const char *title, const char *initial, int max_chars) {
  if (s_running)
    return false;
  if (max_chars < 1 || max_chars > UI_KEYBOARD_MAX_CHARS)
    max_chars = UI_KEYBOARD_MAX_CHARS;
  memset(s_input, 0, sizeof(s_input));
  ui_utf8_to_utf16(initial ? initial : "", s_initial, (size_t)max_chars + 1);
  ui_utf8_to_utf16(title, s_title, TITLE_UNITS);

  SceImeDialogParam param;
  sceImeDialogParamInit(&param);
  param.supportedLanguages = 0; /* every language of the Vita */
  param.languagesForced = SCE_FALSE;
  param.type = kind == UI_KEYBOARD_NUMBER    ? SCE_IME_TYPE_NUMBER
               : kind == UI_KEYBOARD_ADDRESS ? SCE_IME_TYPE_URL
                                             : SCE_IME_TYPE_DEFAULT;
  param.option = 0;
  param.textBoxMode = SCE_IME_DIALOG_TEXTBOX_MODE_DEFAULT;
  param.maxTextLength = (SceUInt32)max_chars;
  param.title = s_title;
  param.initialText = s_initial;
  param.inputTextBuffer = s_input;

  const int ret = sceImeDialogInit(&param);
  if (ret < 0) {
    LOGE("Keyboard failed to open: 0x%08x", (unsigned int)ret);
    return false;
  }
  s_running = true;
  s_aborted = false;
  return true;
}

bool ui_keyboard_running(void) {
  return s_running;
}

UiKeyboardResult ui_keyboard_poll(char *text, size_t size) {
  if (!s_running || s_aborted)
    return UI_KEYBOARD_IDLE;
  if (sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED)
    return UI_KEYBOARD_OPEN;

  SceImeDialogResult result;
  memset(&result, 0, sizeof(result));
  sceImeDialogGetResult(&result);
  sceImeDialogTerm();
  s_running = false;

  if (result.button != SCE_IME_DIALOG_BUTTON_ENTER)
    return UI_KEYBOARD_CANCEL;
  ui_utf16_to_utf8(s_input, UI_KEYBOARD_MAX_CHARS + 1, text, size);
  return UI_KEYBOARD_DONE;
}

void ui_keyboard_abort(void) {
  if (!s_running || s_aborted)
    return;
  s_aborted = true;
  sceImeDialogAbort();
}

void ui_keyboard_tick(void) {
  if (!s_running || !s_aborted || sceImeDialogGetStatus() != SCE_COMMON_DIALOG_STATUS_FINISHED)
    return;
  sceImeDialogTerm();
  s_running = false;
}
