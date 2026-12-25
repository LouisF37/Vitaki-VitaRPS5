/**
 * @file ui_keyboard.h
 * @brief The Vita's system keyboard for one line of text (VitaPlay 0.1.29): a console's name, its
 *        Internet address, the PS5's passcode, the text a PS5 game asks for
 *
 * One keyboard at a time. The caller opens it, polls it every frame, and takes the text on Done.
 * The frames under it must call vita2d_common_dialog_update() (ui.c does in the menus, video.c
 * during a stream). UI thread only.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef enum ui_keyboard_kind_t {
  UI_KEYBOARD_TEXT = 0,
  UI_KEYBOARD_ADDRESS, /**< letters, digits, dot and hyphen at hand */
  UI_KEYBOARD_NUMBER,  /**< the number pad */
} UiKeyboardKind;

typedef enum ui_keyboard_result_t {
  UI_KEYBOARD_IDLE = 0, /**< not open */
  UI_KEYBOARD_OPEN,     /**< still open */
  UI_KEYBOARD_DONE,     /**< Done: the text was written, it may be empty */
  UI_KEYBOARD_CANCEL,   /**< closed without Done: nothing was written */
} UiKeyboardResult;

/** Longest text, in characters and in UTF-8 bytes. */
#define UI_KEYBOARD_MAX_CHARS 256
#define UI_KEYBOARD_MAX_BYTES (4 * UI_KEYBOARD_MAX_CHARS + 1)

/**
 * ui_keyboard_open() - Open it with @title (ASCII) and @initial prefilled (UTF-8), for at most
 * @max_chars characters. False when one is already open or the system refuses (logged).
 */
bool ui_keyboard_open(UiKeyboardKind kind, const char *title, const char *initial, int max_chars);

bool ui_keyboard_running(void);

/** ui_keyboard_poll() - Every frame while it is open; @text receives the UTF-8 text on Done. */
UiKeyboardResult ui_keyboard_poll(char *text, size_t size);

/** ui_keyboard_abort() - Close it now, without a result: whoever opened it must not poll it again.
 */
void ui_keyboard_abort(void);

/** ui_keyboard_tick() - Once per frame, whatever the screen: frees an aborted keyboard once the
 * system has closed it. */
void ui_keyboard_tick(void);
