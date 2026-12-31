/**
 * @file ui_home_notice.c
 * @brief What Home has to say after a game (see ui_home_notice.h)
 */

#include "ui/ui_home_notice.h"

#include <stdio.h>

#include <psp2/net/netctl.h>

#include "app_paths.h"
#include "auto_test_run.h"
#include "context.h"
#include "latency_policy.h"
#include "stream_marker.h"
#include "test_options.h"
#include "ui/ui_internal.h"
#include "ui/ui_popup.h"
#include "ui/ui_settings_actions.h"
#include "ui/ui_sound.h"
#include "ui/ui_theme.h"
#include "ui/ui_toast.h"

typedef enum {
  NOTICE_NONE = 0,
  NOTICE_STOPPED,
  NOTICE_TEST,
  NOTICE_WEAK_WIFI,
  NOTICE_DELETE
} Notice;

static UiPopup s_popup;
static Notice s_which = NOTICE_NONE;
static bool s_stopped_said = false;
static int s_option = AUTO_TEST_NONE;

/* The rows' texts, borrowed by the popup. */
static char s_values[4][40];

/* VitaPlay 0.1.35: the question before a connection the Wi-Fi may not carry. Far from the box, the
 * stream stopped about once in ten minutes under 4 Mbit/s received and thirteen times above 6
 * (30/12/2026, signal under 45 %). */
#define WEAK_WIFI_PERCENT 45
#define WEAK_WIFI_KBPS 5000
#define VERY_WEAK_WIFI_PERCENT 20
#define VERY_WEAK_WIFI_KBPS 3000
static char s_keep_label[24], s_lower_label[24];
static uint32_t s_lower_kbps = 0;
static bool s_weak_kept = false; /* the player kept his bitrate once: not asked again */
static bool s_weak_answered = false;

static SessionRecord s_to_delete;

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
  const bool was_held = auto_test_run_held();
  if (auto_test_run_take_result(&option, &result))
    open_result(option, &result);
  else if (auto_test_run_held() && !was_held)
    ui_toast_show("Automatic test: it goes on when you connect again", UI_TOAST_PLAIN);
}

static void rate_text(char *out, size_t size, const char *verb, uint32_t kbps) {
  if (kbps % 1000u == 0)
    snprintf(out, size, "%s %u Mbit/s", verb, (unsigned)(kbps / 1000u));
  else
    snprintf(out, size, "%s %u.%u Mbit/s", verb, (unsigned)(kbps / 1000u),
             (unsigned)(kbps % 1000u / 100u));
}

bool ui_home_notice_weak_wifi(uint32_t kbps) {
  if (s_weak_kept)
    return false;
  SceNetCtlInfo info;
  if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_RSSI_PERCENTAGE, &info) < 0)
    return false;
  const int percent = (int)info.rssi_percentage;
  if (percent <= 0 || percent >= WEAK_WIFI_PERCENT)
    return false;
  s_lower_kbps = percent < VERY_WEAK_WIFI_PERCENT ? VERY_WEAK_WIFI_KBPS : WEAK_WIFI_KBPS;
  if (kbps * 2u < s_lower_kbps * 3u) /* too near to it for the question to be worth asking */
    return false;
  rate_text(s_keep_label, sizeof(s_keep_label), "Keep", kbps);
  rate_text(s_lower_label, sizeof(s_lower_label), "Use", s_lower_kbps);
  char body[200];
  snprintf(body, sizeof(body),
           "Signal %d %%. At %s the picture and the sound may stop now and then. Come closer "
           "to the box, or play at a lower bitrate this time.",
           percent, s_keep_label + sizeof("Keep"));
  ui_popup_open(&s_popup, &(UiPopupSpec){
                              .size = UI_POPUP_SIZE_FIT,
                              .title = "Weak Wi-Fi",
                              .body = body,
                              .long_body = true,
                              .buttons = {s_keep_label, s_lower_label},
                              .button_count = 2,
                              .default_focus = 1,
                              .cancel_button = -1,
                          });
  s_which = NOTICE_WEAK_WIFI;
  s_weak_answered = false;
  LOGD("HOME/WEAK_WIFI signal=%d kbps=%u offered=%u", percent, (unsigned)kbps,
       (unsigned)s_lower_kbps);
  return true;
}

bool ui_home_notice_take_connect(void) {
  const bool answered = s_weak_answered;
  s_weak_answered = false;
  return answered;
}

void ui_home_notice_delete_session(const SessionRecord *s, const char *when) {
  s_to_delete = *s;
  char body[160];
  snprintf(body, sizeof(body),
           "%s, %d min. It leaves this page and its averages. Its log file stays.", when,
           s->minutes);
  ui_popup_open(&s_popup, &(UiPopupSpec){
                              .size = UI_POPUP_SIZE_FIT,
                              .title = "Delete this session?",
                              .body = body,
                              .long_body = true,
                              .buttons = {"Keep", "Delete"},
                              .button_count = 2,
                              .default_focus = 0,
                              .cancel_button = 0,
                          });
  s_which = NOTICE_DELETE;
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
  } else if (s_which == NOTICE_WEAK_WIFI && !cancel) {
    s_weak_kept = s_popup.activated == 0;
    if (!s_weak_kept)
      context.stream.held_kbps = s_lower_kbps;
    s_weak_answered = true;
  } else if (s_which == NOTICE_DELETE && !cancel && s_popup.activated == 1) {
    const bool gone = session_history_remove(VITAPLAY_SESSIONS_FILE, &s_to_delete);
    ui_toast_show(gone ? "Session deleted" : "The session could not be deleted",
                  gone ? UI_TOAST_OK : UI_TOAST_PLAIN);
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
