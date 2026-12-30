// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "auto_test_run.h"

#include <stdio.h>

#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>

#include "context.h"
#include "logging.h"
#include "test_options.h"
#include "video.h"

#define NOTICE_US 8000000ULL
/* VitaPlay 0.1.35: a game the player did not end himself is waited for this long before the test is
 * called over (on 30/12/2026 the console cut one after five minutes, and the test with it). */
#define HOLD_US (10ULL * 60ULL * 1000000ULL)

static AutoTest s_test;
static int s_option = AUTO_TEST_NONE;
static bool s_before = false;                    /* the option as the player had it */
static bool s_set = false;                       /* as the test last left it */
static bool s_needs_before[AUTO_TEST_NEEDS_MAX]; /* the options it needs, as the player had them */
static uint32_t s_generation = 0;                /* the connection the last second came from */
static uint64_t s_notice_until_us = 0;
static uint64_t s_held_since_us = 0; /* the game was cut: the option is as the player had it */

/* One line of the session log's records, so a test can be read again from the log alone. */
static void record(const char *what) {
  const AutoTestResult r = auto_test_result(&s_test, s_option == AUTO_TEST_SKIP_REPEATS);
  char rec[360];
  const int n = sceClibSnprintf(
      rec, sizeof(rec),
      "H|%ju|kind=auto_test|what=%s|option=%s|part=%d|is_on=%d|verdict=%d|off=%d,%d,%d,%d,%d,%d|"
      "on=%d,%d,%d,%d,%d,%d\n",
      (uintmax_t)sceKernelGetProcessTimeWide(), what, auto_test_option_label(s_option), s_test.part,
      s_set ? 1 : 0, (int)r.verdict, r.off.minutes, r.off.delay_ms, r.off.shown_x10,
      r.off.uneven_x10, r.off.freezes_x10, r.off.acts, r.on.minutes, r.on.delay_ms, r.on.shown_x10,
      r.on.uneven_x10, r.on.freezes_x10, r.on.acts);
  if (n > 0)
    vita_log_record(rec, (size_t)n < sizeof(rec) ? (size_t)n : sizeof(rec) - 1);
}

static void set_option(bool on) {
  s_set = on;
  auto_test_option_set(s_option, on);
}

/* How many times the option had something to do since the stream began; for those that work on
 * every picture, one more each second. */
static uint32_t option_acts(void) {
  VitaVideoActs video;
  vita_video_acts(&video);
  ChiakiStreamConnection *link = &context.stream.session.stream_connection;
  const ChiakiVideoReceiver *receiver = context.stream.session_init ? link->video_receiver : NULL;
  switch (s_option) {
    case AUTO_TEST_LATE_DRAW:
    case AUTO_TEST_DRAW_MARGIN:
    case AUTO_TEST_AUTO_MARGIN:
      return video.late_draws;
    case AUTO_TEST_DIRECT:
      return video.direct;
    case AUTO_TEST_SKIP_REPEATS:
      return video.repeats_skipped;
    case AUTO_TEST_CATCHUP:
      return video.catchups;
    case AUTO_TEST_LATE_WAIT:
      return receiver ? receiver->late_total_waits : 0;
    case AUTO_TEST_DAMAGE_REPORTS:
    case AUTO_TEST_EARLY_DAMAGE:
    case AUTO_TEST_REPORT_ONLY:
    case AUTO_TEST_PATIENT_REQUEST:
      return receiver ? receiver->damage_total : 0;
    case AUTO_TEST_LOSS_REPORTS:
      return link->congestion_control.total_hidden;
    default:
      return s_test.acts_seen + 1;
  }
}

/* The option and those it needs as the player had them, unless he changed one meanwhile. */
static void give_back(void) {
  if (auto_test_option_get(s_option) == s_set && auto_test_needs_met(s_option)) {
    auto_test_option_set(s_option, s_before);
    auto_test_needs_give_back(s_option, s_needs_before);
  }
}

void auto_test_run_second(uint32_t delay_ms, uint32_t shown, uint32_t target, uint32_t freezes) {
  if (s_test.running && s_held_since_us != 0) {
    /* The game is back: the test goes on where it was. Its first minute does not count, as after
     * any connection. */
    s_held_since_us = 0;
    s_before = auto_test_option_get(s_option);
    auto_test_needs_take(s_option, s_needs_before);
    set_option(auto_test_wants_on(&s_test));
    record("resumed");
  }
  if (!s_test.running) {
    if (context.config.auto_test <= AUTO_TEST_NONE ||
        context.config.auto_test >= AUTO_TEST_OPTION_COUNT)
      return;
    s_option = context.config.auto_test;
    s_before = auto_test_option_get(s_option);
    s_generation = context.stream.session_generation;
    auto_test_start(&s_test);
    auto_test_needs_take(s_option, s_needs_before);
    set_option(false);
    record("start");
  }
  if (auto_test_over(&s_test))
    return;
  if (auto_test_option_get(s_option) != s_set || !auto_test_needs_met(s_option)) {
    record("stopped");
    LOGD("AUTO_TEST the player changed %s: stopped", auto_test_option_label(s_option));
    s_test.running = false;
    context.config.auto_test = AUTO_TEST_NONE;
    context.config_persist_pending = true;
    return;
  }
  if (s_generation != context.stream.session_generation) {
    s_generation = context.stream.session_generation;
    auto_test_stream_started(&s_test);
  }
  const AutoTestSecond second = {.delay_ms = delay_ms,
                                 .shown = shown,
                                 .target = target,
                                 .freezes = freezes,
                                 .acts = option_acts()};
  if (!auto_test_second(&s_test, &second))
    return;
  if (auto_test_over(&s_test)) {
    set_option(s_before);
    auto_test_needs_give_back(s_option, s_needs_before);
    record("done");
    s_notice_until_us = sceKernelGetProcessTimeWide() + NOTICE_US;
  } else {
    set_option(auto_test_wants_on(&s_test));
    record("part");
  }
}

const char *auto_test_run_text(void) {
  static char text[64];
  if (!s_test.running)
    return NULL;
  if (s_held_since_us != 0)
    return NULL;
  if (auto_test_over(&s_test))
    return "Automatic test done";
  snprintf(text, sizeof(text), "Automatic test: now %s \xC2\xB7 %d min left", s_set ? "on" : "off",
           auto_test_minutes_left(&s_test));
  return text;
}

const char *auto_test_run_notice(void) {
  return sceKernelGetProcessTimeWide() < s_notice_until_us
             ? "Automatic test done. The result waits on Home."
             : NULL;
}

bool auto_test_run_held(void) {
  return s_test.running && s_held_since_us != 0;
}

bool auto_test_run_take_result(int *option, AutoTestResult *result) {
  if (!s_test.running)
    return false;
  if (!auto_test_over(&s_test)) {
    const uint64_t now_us = sceKernelGetProcessTimeWide();
    if (s_held_since_us == 0 && !context.stream.ended_by_player) {
      s_held_since_us = now_us;
      record("held");
      give_back();
      return false;
    }
    if (s_held_since_us != 0 && now_us - s_held_since_us < HOLD_US)
      return false;
    record("end");
    if (s_held_since_us == 0)
      give_back();
  }
  s_held_since_us = 0;
  s_test.running = false;
  context.config.auto_test = AUTO_TEST_NONE;
  context.config_persist_pending = true;
  *option = s_option;
  *result = auto_test_result(&s_test, s_option == AUTO_TEST_SKIP_REPEATS);
  return true;
}
