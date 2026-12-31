/**
 * @file ui_update.c
 * @brief A newer VitaPlay is announced, then downloaded (see ui_update.h)
 */

#include "ui/ui_update.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include <psp2/kernel/processmgr.h>

#include "context.h"
#include "ui/ui_popup.h"
#include "ui/ui_settings_actions.h"
#include "ui/ui_sound.h"
#include "ui/ui_theme.h"
#include "ui/ui_toast.h"
#include "update_check.h"
#include "version.h"

/* Home is left alone this long before the daily look: the network has better to do first. */
#define IDLE_BEFORE_LOOK_US (6 * 1000 * 1000ULL)
#define DAY_S 86400

typedef enum { POPUP_NONE = 0, POPUP_READY, POPUP_NOTES, POPUP_DOWNLOAD, POPUP_DONE } Popup;
enum { READY_LATER = 0, READY_NOTES = 1, READY_DOWNLOAD = 2 };

static UiPopup s_popup;
static Popup s_which = POPUP_NONE;
static bool s_asked = false; /* the player pressed Check for updates: answer in any case */
static bool s_looked = false;
static uint64_t s_idle_since_us = 0;

static void close_popup(void) {
  ui_popup_close(&s_popup);
  s_which = POPUP_NONE;
}

static void remember_seen(const char *version) {
  if (strcmp(context.config.update_seen, version) == 0)
    return;
  snprintf(context.config.update_seen, sizeof(context.config.update_seen), "%s", version);
  ui_settings_persist_config();
}

static void open_ready(void) {
  const UpdateInfo *info = update_check_info();
  if (!info)
    return;
  char title[UI_POPUP_TEXT_MAX], subtitle[UI_POPUP_TEXT_MAX];
  snprintf(title, sizeof(title), "VitaPlay %s is ready", info->version);
  if (info->bytes > 0)
    snprintf(subtitle, sizeof(subtitle), "You have %s \xC2\xB7 %u.%u MB to download",
             VITAKI_FORK_VERSION_STRING, (unsigned)(info->bytes / 1000000u),
             (unsigned)(info->bytes % 1000000u / 100000u));
  else
    snprintf(subtitle, sizeof(subtitle), "You have %s", VITAKI_FORK_VERSION_STRING);
  const bool notes = info->notes[0] != '\0';
  UiPopupSpec spec = {
      .size = UI_POPUP_SIZE_FIT,
      .title = title,
      .subtitle = subtitle,
      .body = "Then open it in VitaShell to install it. Your consoles and settings stay.",
      .buttons = {"Later", "What's new", "Download"},
      .button_count = 3,
      .default_focus = READY_DOWNLOAD,
      .cancel_button = READY_LATER,
  };
  if (!notes) {
    spec.buttons[1] = "Download";
    spec.button_count = 2;
    spec.default_focus = 1;
  }
  ui_popup_open(&s_popup, &spec);
  s_which = POPUP_READY;
  remember_seen(info->version);
}

static void open_notes(void) {
  const UpdateInfo *info = update_check_info();
  if (!info)
    return;
  char title[UI_POPUP_TEXT_MAX];
  snprintf(title, sizeof(title), "What's new in %s", info->version);
  ui_popup_open(&s_popup, &(UiPopupSpec){
                              .size = UI_POPUP_SIZE_FIT,
                              .wide = true,
                              .title = title,
                              .body = info->notes,
                              .long_body = true,
                              .buttons = {"Back", "Download"},
                              .button_count = 2,
                              .default_focus = 1,
                              .cancel_button = 0,
                          });
  s_which = POPUP_NOTES;
}

static void start_download(void) {
  if (!update_check_download()) {
    ui_toast_show("The download could not start. Try again.", UI_TOAST_ERR);
    close_popup();
    return;
  }
  char title[UI_POPUP_TEXT_MAX];
  snprintf(title, sizeof(title), "Downloading VitaPlay %s", update_check_info()->version);
  ui_popup_open(&s_popup, &(UiPopupSpec){
                              .size = UI_POPUP_SIZE_FIT,
                              .title = title,
                              .subtitle = "0 %",
                              .body = "Keep VitaPlay open until it ends.",
                              .buttons = {"Cancel"},
                              .button_count = 1,
                              .cancel_button = 0,
                          });
  s_which = POPUP_DOWNLOAD;
}

static void open_done(void) {
  char body[200];
  const UpdateInfo *info = update_check_info();
  snprintf(body, sizeof(body),
           "To install it: close VitaPlay, open VitaShell, go to %s and press Cross on "
           "VitaPlay-%s.vpk.",
           update_check_folder(), info ? info->version : "");
  ui_popup_open(&s_popup, &(UiPopupSpec){
                              .size = UI_POPUP_SIZE_FIT,
                              .wide = true,
                              .title = "Downloaded",
                              .body = body,
                              .buttons = {"OK"},
                              .button_count = 1,
                              .cancel_button = 0,
                          });
  s_which = POPUP_DONE;
}

/* What the thread published since the last frame. */
static void follow(bool idle) {
  static UpdateState last = UPDATE_IDLE;
  const UpdateState state = update_check_state();
  if (state == UPDATE_DOWNLOADING && s_which == POPUP_DOWNLOAD)
    snprintf(s_popup.subtitle, sizeof(s_popup.subtitle), "%d %%", update_check_percent());
  if (state == last)
    return;
  /* The answer of a look waits until Home can show it. */
  if (state == UPDATE_READY && last == UPDATE_CHECKING) {
    const bool wanted =
        s_asked || strcmp(context.config.update_seen, update_check_info()->version) != 0;
    if (wanted && !idle && !s_asked)
      return;
    if (wanted)
      open_ready();
    s_asked = false;
  } else if (state == UPDATE_NONE && s_asked) {
    ui_toast_show("VitaPlay is up to date", UI_TOAST_OK);
    s_asked = false;
  } else if (state == UPDATE_DOWNLOADED) {
    open_done();
  } else if (state == UPDATE_FAILED) {
    LOGW("UPDATE/FAILED %s", update_check_error());
    if (s_which == POPUP_DOWNLOAD)
      close_popup();
    if (s_asked || last == UPDATE_DOWNLOADING)
      ui_toast_show(update_check_error(), UI_TOAST_ERR);
    s_asked = false;
  }
  if (state == UPDATE_READY || state == UPDATE_NONE) {
    context.config.update_checked_day = (int)(time(NULL) / DAY_S);
    ui_settings_persist_config();
  }
  last = state;
}

void ui_update_tick(bool idle) {
  follow(idle);
  const uint64_t now = sceKernelGetProcessTimeWide();
  if (!idle) {
    s_idle_since_us = now;
    return;
  }
  if (s_idle_since_us == 0)
    s_idle_since_us = now;
  if (s_looked || now - s_idle_since_us < IDLE_BEFORE_LOOK_US)
    return;
  s_looked = true;
  if ((int)(time(NULL) / DAY_S) != context.config.update_checked_day)
    update_check_begin();
}

void ui_update_check_now(void) {
  const UpdateState state = update_check_state();
  if (state == UPDATE_READY) {
    open_ready();
  } else if (state == UPDATE_DOWNLOADED) {
    open_done();
  } else {
    s_asked = true;
    s_looked = true;
    if (state != UPDATE_CHECKING && !update_check_begin()) {
      s_asked = false;
      ui_toast_show("Could not look for an update. Try again.", UI_TOAST_ERR);
    }
  }
}

const char *ui_update_state_text(void) {
  static char text[40];
  const UpdateInfo *info = update_check_info();
  switch (update_check_state()) {
    case UPDATE_CHECKING:
      return "Looking...";
    case UPDATE_DOWNLOADING:
      snprintf(text, sizeof(text), "%d %%", update_check_percent());
      return text;
    case UPDATE_READY:
    case UPDATE_DOWNLOADED:
      snprintf(text, sizeof(text), "%s is ready", info ? info->version : "");
      return text;
    default:
      return VITAKI_FORK_VERSION_STRING;
  }
}

const char *ui_update_notice(void) {
  static char text[64];
  const UpdateInfo *info = update_check_info();
  if (update_check_state() != UPDATE_READY || !info)
    return NULL;
  snprintf(text, sizeof(text), "VitaPlay %s is ready: Settings, Advanced", info->version);
  return text;
}

bool ui_update_popup_open(void) {
  return ui_popup_is_open(&s_popup);
}

void ui_update_input(const UiInput *in) {
  const UiEvent event = ui_popup_input(&s_popup, in);
  if (event == UI_EVENT_MOVED)
    ui_sound_play(UI_SOUND_MOVE);
  if (event != UI_EVENT_ACTIVATED && event != UI_EVENT_CANCELLED)
    return;
  const bool cancel = event == UI_EVENT_CANCELLED || s_popup.activated == s_popup.cancel_button;
  ui_sound_play(cancel ? UI_SOUND_BACK : UI_SOUND_OPEN);
  switch (s_which) {
    case POPUP_READY:
      if (cancel)
        close_popup();
      else if (s_popup.button_count == 3 && s_popup.activated == READY_NOTES)
        open_notes();
      else
        start_download();
      break;
    case POPUP_NOTES:
      if (cancel)
        open_ready();
      else
        start_download();
      break;
    case POPUP_DOWNLOAD:
      update_check_cancel();
      close_popup();
      break;
    default:
      close_popup();
      break;
  }
}

void ui_update_draw(void) {
  if (ui_popup_is_open(&s_popup))
    ui_popup_draw(&s_popup);
}

int ui_update_hints(UiHintItem out[UI_HINT_MAX_ITEMS]) {
  return ui_popup_hints(&s_popup, out);
}
