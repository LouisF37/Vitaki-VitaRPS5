// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "auto_test_run.h"

#include <stdio.h>

#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>

#include "context.h"
#include "logging.h"
#include "test_options.h"

#define NOTICE_US 8000000ULL

static AutoTest s_test;
static int s_option = AUTO_TEST_NONE;
static bool s_before = false;     /* the option as the player had it */
static bool s_set = false;        /* as the test last left it */
static uint32_t s_generation = 0; /* the connection the last second came from */
static uint64_t s_notice_until_us = 0;

/* One line of the session log's records, so a test can be read again from the log alone. */
static void record(const char *what) {
  const AutoTestResult r = auto_test_result(&s_test, s_option == AUTO_TEST_SKIP_REPEATS);
  char rec[320];
  const int n = sceClibSnprintf(
      rec, sizeof(rec),
      "H|%ju|kind=auto_test|what=%s|option=%s|part=%d|on=%d|verdict=%d|off=%d,%d,%d,%d,%d|"
      "on=%d,%d,%d,%d,%d\n",
      (uintmax_t)sceKernelGetProcessTimeWide(), what, auto_test_option_label(s_option), s_test.part,
      s_set ? 1 : 0, (int)r.verdict, r.off.minutes, r.off.delay_ms, r.off.shown_x10,
      r.off.uneven_x10, r.off.freezes_x10, r.on.minutes, r.on.delay_ms, r.on.shown_x10,
      r.on.uneven_x10, r.on.freezes_x10);
  if (n > 0)
    vita_log_record(rec, (size_t)n < sizeof(rec) ? (size_t)n : sizeof(rec) - 1);
}

static void set_option(bool on) {
  s_set = on;
  auto_test_option_set(s_option, on);
}

void auto_test_run_second(uint32_t delay_ms, uint32_t shown, uint32_t target, uint32_t freezes) {
  if (!s_test.running) {
    if (context.config.auto_test <= AUTO_TEST_NONE ||
        context.config.auto_test >= AUTO_TEST_OPTION_COUNT)
      return;
    s_option = context.config.auto_test;
    s_before = auto_test_option_get(s_option);
    s_generation = context.stream.session_generation;
    auto_test_start(&s_test);
    set_option(false);
    record("start");
  }
  if (auto_test_over(&s_test))
    return;
  if (auto_test_option_get(s_option) != s_set) {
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
  if (!auto_test_second(&s_test, delay_ms, shown, target, freezes))
    return;
  if (auto_test_over(&s_test)) {
    set_option(s_before);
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
  if (auto_test_over(&s_test))
    return "Automatic test done";
  snprintf(text, sizeof(text), "Automatic test %d of %d \xC2\xB7 %d min left", s_test.part + 1,
           AUTO_TEST_PARTS, auto_test_minutes_left(&s_test));
  return text;
}

const char *auto_test_run_notice(void) {
  return sceKernelGetProcessTimeWide() < s_notice_until_us
             ? "Automatic test done. The result waits on Home."
             : NULL;
}

bool auto_test_run_take_result(int *option, AutoTestResult *result) {
  if (!s_test.running)
    return false;
  if (!auto_test_over(&s_test)) {
    record("end");
    if (auto_test_option_get(s_option) == s_set)
      auto_test_option_set(s_option, s_before);
  }
  s_test.running = false;
  context.config.auto_test = AUTO_TEST_NONE;
  context.config_persist_pending = true;
  *option = s_option;
  *result = auto_test_result(&s_test, s_option == AUTO_TEST_SKIP_REPEATS);
  return true;
}
