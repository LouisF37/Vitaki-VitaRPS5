// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* The Vita's keyboard for the PS5 (see stream_keyboard.h). */

#include "stream_keyboard.h"

#include <stdatomic.h>
#include <stdio.h>

#include <vita2d.h>

#include <chiaki/session.h>

#include "context.h"
#include "ui/ui_keyboard.h"

typedef enum { ASK_NONE = 0, ASK_OPEN, ASK_CLOSE } Ask;

/* Written by the control thread, then s_ask; the UI thread takes s_ask, then reads it. A second
 * message before the first is taken replaces it, as the newest state of the console's field. */
static char s_text[UI_KEYBOARD_MAX_BYTES];
static _Atomic int s_ask = ASK_NONE;
static bool s_open = false;

void stream_keyboard_note_open(const char *text) {
  if (atomic_load(&s_ask) == ASK_OPEN)
    return;
  snprintf(s_text, sizeof(s_text), "%s", text ? text : "");
  atomic_store(&s_ask, ASK_OPEN);
}

void stream_keyboard_note_close(void) {
  atomic_store(&s_ask, ASK_CLOSE);
}

static void set_open(bool open) {
  s_open = open;
  context.stream.keyboard_open = open;
}

void stream_keyboard_tick(void) {
  const int ask = atomic_exchange(&s_ask, ASK_NONE);
  if (ask == ASK_CLOSE && s_open) {
    LOGD("KEYBOARD/CLOSED by the console");
    ui_keyboard_abort();
    set_open(false);
  } else if (ask == ASK_OPEN && !s_open && context.config.console_keyboard) {
    /* When it cannot open, the console's own keyboard stays usable with the buttons. */
    const bool opened = ui_keyboard_open(UI_KEYBOARD_TEXT, "Text for the PS5", s_text, 0);
    LOGD("KEYBOARD/OPEN result=%d", opened);
    set_open(opened);
  }
  if (!s_open)
    return;
  static char typed[UI_KEYBOARD_MAX_BYTES];
  const UiKeyboardResult result = ui_keyboard_poll(typed, sizeof(typed));
  if (result == UI_KEYBOARD_OPEN)
    return;
  set_open(false);
  if (!context.stream.session_init || context.stream.stop_requested)
    return;
  ChiakiSession *session = &context.stream.session;
  ChiakiErrorCode err;
  if (result == UI_KEYBOARD_DONE) {
    err = chiaki_session_keyboard_set_text(session, typed);
    if (err == CHIAKI_ERR_SUCCESS)
      err = chiaki_session_keyboard_accept(session);
  } else {
    err = chiaki_session_keyboard_reject(session);
  }
  LOGD("KEYBOARD/ANSWER done=%d result=%d", result == UI_KEYBOARD_DONE, (int)err);
}

void stream_keyboard_stop(void) {
  atomic_store(&s_ask, ASK_NONE);
  if (!s_open)
    return;
  ui_keyboard_abort();
  set_open(false);
}

void stream_keyboard_before_swap(void) {
  if (ui_keyboard_running())
    vita2d_common_dialog_update();
}
