/**
 * @file ui_home_notice.c
 * @brief What Home has to say after a game (see ui_home_notice.h)
 */

#include "ui/ui_home_notice.h"

#include <stdio.h>

#include "auto_test_run.h"
#include "context.h"
#include "stream_marker.h"
#include "test_options.h"
#include "ui/ui_internal.h"
#include "ui/ui_popup.h"
#include "ui/ui_settings_actions.h"
#include "ui/ui_sound.h"
#include "ui/ui_theme.h"
#include "ui/ui_toast.h"

typedef enum { NOTICE_NONE = 0, NOTICE_STOPPED, NOTICE_TEST } Notice;

static UiPopup s_popup;
static Notice s_which = NOTICE_NONE;
static bool s_stopped_said = false;
static int s_option = AUTO_TEST_NONE;

/* The rows' texts, borrowed by the popup. */
static char s_values[4][40];

static void open_stopped(void) {
  char names[140], body[320];
  if (test_options_changed(names, sizeof(names)) == 0)
    return;
  snprintf(body, sizeof(body),
           "VitaPlay closed during it. On trial at that moment: %s. Put everything back to its "
           "usual value to play safe?",
           names);
  ui_popup_open(&s_popup, &(UiPopupSpec){
                              .size = UI_POPUP_SIZE_FIT,
                              .wide = true,
                              .title = "The last game stopped suddenly",
                              .body = body,
                              .long_body = true,
                              .buttons = {"Leave as is", "Put back"},
                              .button_count = 2,
                              .default_focus = 1,
                              .cancel_button = 0,
                          });
  s_which = NOTICE_STOPPED;
}

static const char *verdict_text(int option, AutoTestVerdict verdict) {
  switch (verdict) {
    case AUTO_TEST_IDLE:
      return auto_test_option_idle_text(option);
    case AUTO_TEST_BETTER:
      return "Better on: keep it.";
    case AUTO_TEST_WORSE:
      return "Better off.";
    case AUTO_TEST_MIXED:
      return "On, one thing gets better and another gets worse: your choice.";
    default:
      return "No real difference in this game.";
  }
}

static void tenths(char *out, size_t size, int off, int on) {
  snprintf(out, size, "%d.%d \xE2\x86\x92 %d.%d", off / 10, off % 10, on / 10, on % 10);
}

static void open_result(int option, const AutoTestResult *r) {
  if (r->verdict == AUTO_TEST_TOO_SHORT) {
    ui_toast_show("Automatic test: too short. Play at least 10 minutes.", UI_TOAST_PLAIN);
    return;
  }
  s_option = option;
  char subtitle[UI_POPUP_TEXT_MAX];
  snprintf(subtitle, sizeof(subtitle), "Off for %d min \xE2\x86\x92 on for %d min", r->off.minutes,
           r->on.minutes);
  snprintf(s_values[0], sizeof(s_values[0]), "%d \xE2\x86\x92 %d ms", r->off.delay_ms,
           r->on.delay_ms);
  tenths(s_values[1], sizeof(s_values[1]), r->off.shown_x10, r->on.shown_x10);
  tenths(s_values[2], sizeof(s_values[2]), r->off.uneven_x10, r->on.uneven_x10);
  tenths(s_values[3], sizeof(s_values[3]), r->off.freezes_x10, r->on.freezes_x10);
  ui_popup_open(&s_popup, &(UiPopupSpec){
                              .size = UI_POPUP_SIZE_FIT,
                              .wide = true,
                              .title = auto_test_option_label(option),
                              .subtitle = subtitle,
                              .row_labels = {"Delay on the Vita", "Pictures a second",
                                             "Uneven seconds in 10 min", "Freezes in 10 min"},
                              .row_values = {s_values[0], s_values[1], s_values[2], s_values[3]},
                              .row_count = 4,
                              .after = verdict_text(option, r->verdict),
                              .buttons = {"Off", "On"},
                              .button_count = 2,
                              .default_focus =
                                  r->verdict == AUTO_TEST_BETTER ||
                                  (r->verdict != AUTO_TEST_WORSE && auto_test_option_get(option)),
                              .cancel_button = -1,
                              .cancel_label = "Close",
                          });
  s_which = NOTICE_TEST;
}

void ui_home_notice_tick(bool idle) {
  /* Once Home has finished appearing: a popup keeps the picture it opens over. */
  static uint64_t idle_since_us = 0;
  const uint64_t now = ui_anim_now_us();
  if (!idle || idle_since_us == 0)
    idle_since_us = now;
  if (!idle || now - idle_since_us < 700000)
    return;
  if (!s_stopped_said) {
    s_stopped_said = true;
    if (stream_marker_last_game_stopped()) {
      open_stopped();
      return;
    }
  }
  int option;
  AutoTestResult result;
  if (auto_test_run_take_result(&option, &result))
    open_result(option, &result);
}

bool ui_home_notice_open(void) {
  return ui_popup_is_open(&s_popup);
}

void ui_home_notice_input(const UiInput *in) {
  const UiEvent event = ui_popup_input(&s_popup, in);
  if (event == UI_EVENT_MOVED)
    ui_sound_play(UI_SOUND_MOVE);
  if (event != UI_EVENT_ACTIVATED && event != UI_EVENT_CANCELLED)
    return;
  const bool cancel = event == UI_EVENT_CANCELLED;
  ui_sound_play(cancel ? UI_SOUND_BACK : UI_SOUND_OPEN);
  if (s_which == NOTICE_STOPPED && !cancel && s_popup.activated == 1) {
    test_options_reset();
    ui_toast_show("The options on trial are back to their usual values", UI_TOAST_OK);
  } else if (s_which == NOTICE_TEST && !cancel) {
    const bool on = s_popup.activated == 1;
    auto_test_option_set(s_option, on);
    if (on) {
      bool before[AUTO_TEST_NEEDS_MAX];
      auto_test_needs_take(s_option, before);
    }
    ui_settings_persist_config();
  }
  ui_popup_close(&s_popup);
  s_which = NOTICE_NONE;
}

void ui_home_notice_draw(void) {
  if (ui_popup_is_open(&s_popup))
    ui_popup_draw(&s_popup);
}

int ui_home_notice_hints(UiHintItem out[UI_HINT_MAX_ITEMS]) {
  return ui_popup_hints(&s_popup, out);
}
