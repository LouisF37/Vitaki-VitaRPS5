// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the automatic test of an option (auto_test.h). Run by ./tools/native_tests.sh.

#include <assert.h>
#include <stdio.h>

#include "auto_test.h"

/* Plays @seconds with a delay for each way; returns how many parts ended. */
static int play(AutoTest *t, int seconds, int off_ms, int on_ms, int off_fps, int on_fps) {
  int ended = 0;
  for (int i = 0; i < seconds; i++) {
    const bool on = auto_test_wants_on(t);
    ended += auto_test_second(t, (uint32_t)(on ? on_ms : off_ms) + (uint32_t)(i % 3),
                              (uint32_t)(on ? on_fps : off_fps), 60, t->freezes_seen);
  }
  return ended;
}

/* catches: a part of the wrong length, the seconds after a change counted, a test that never ends.
 */
static void test_the_three_parts_follow_each_other(void) {
  AutoTest t;
  auto_test_start(&t);
  assert(!auto_test_wants_on(&t) && auto_test_minutes_left(&t) == 31);
  assert(play(&t, 60 + 599, 70, 55, 60, 60) == 0 && !auto_test_wants_on(&t));
  assert(play(&t, 1, 70, 55, 60, 60) == 1 && auto_test_wants_on(&t));
  assert(auto_test_minutes_left(&t) == 21);
  assert(play(&t, 620, 70, 55, 60, 60) == 1 && !auto_test_wants_on(&t) && !auto_test_over(&t));
  assert(play(&t, 620, 70, 55, 60, 60) == 1 && auto_test_over(&t));
  assert(play(&t, 1000, 70, 55, 60, 60) == 0);
  assert(t.side[0].seconds == 1200 && t.side[1].seconds == 600);
  AutoTestResult r = auto_test_result(&t, false);
  assert(r.verdict == AUTO_TEST_BETTER && r.off.delay_ms == 71 && r.on.delay_ms == 56);
  assert(r.off.minutes == 20 && r.on.minutes == 10 && r.on.shown_x10 == 600);
}

/* catches: a verdict from a few seconds of play, and a broken connection starting the test again.
 */
static void test_short_and_broken_plays(void) {
  AutoTest t;
  auto_test_start(&t);
  play(&t, 60 + 600 + 20 + 100, 70, 55, 60, 60);
  assert(auto_test_result(&t, false).verdict == AUTO_TEST_TOO_SHORT);
  auto_test_stream_started(&t);
  assert(auto_test_wants_on(&t));
  play(&t, 60 + 140, 70, 55, 60, 60);
  assert(t.side[1].seconds == 240);
  assert(auto_test_result(&t, false).verdict == AUTO_TEST_BETTER);
}

/* catches: the freezes of the stream counted in the wrong part or twice. */
static void test_freezes_and_uneven_seconds(void) {
  AutoTest t;
  auto_test_start(&t);
  play(&t, 60, 70, 70, 60, 60);
  uint32_t total = 0;
  for (int i = 0; i < 1840; i++) {
    const bool on = auto_test_wants_on(&t);
    if (on && i % 100 == 0)
      total++;
    auto_test_second(&t, 70, on && i % 10 == 0 ? 54 : 60, 60, total);
  }
  assert(auto_test_over(&t));
  const AutoTestResult r = auto_test_result(&t, false);
  assert(r.off.freezes_x10 == 0 && r.on.freezes_x10 >= 50 && r.on.freezes_x10 <= 70);
  assert(r.off.uneven_x10 == 0 && r.on.uneven_x10 == 600);
  assert(r.verdict == AUTO_TEST_WORSE);
  /* an option that shows fewer pictures on purpose is not judged on them, but is on freezes */
  assert(auto_test_result(&t, true).verdict == AUTO_TEST_WORSE);
}

/* catches: noise taken for a difference, and a gain with a price called a gain. */
static void test_verdicts(void) {
  AutoTest t;
  auto_test_start(&t);
  play(&t, 1900, 70, 68, 60, 60);
  assert(auto_test_result(&t, false).verdict == AUTO_TEST_SAME);
  auto_test_start(&t);
  play(&t, 1900, 70, 55, 60, 50);
  assert(auto_test_result(&t, false).verdict == AUTO_TEST_MIXED);
  assert(auto_test_result(&t, true).verdict == AUTO_TEST_BETTER);
}

int main(void) {
  test_the_three_parts_follow_each_other();
  test_short_and_broken_plays();
  test_freezes_and_uneven_seconds();
  test_verdicts();
  printf("auto test: OK\n");
  return 0;
}
