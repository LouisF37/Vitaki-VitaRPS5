// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the automatic test of an option (auto_test.h). Run by ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "auto_test.h"

typedef struct {
  int delay_ms, fps;
  int acts; /* a second */
} Way;

/* Plays @seconds with the figures of each way; returns how many parts ended. */
static int play(AutoTest *t, int seconds, Way off, Way on) {
  int ended = 0;
  for (int i = 0; i < seconds; i++) {
    const Way *w = auto_test_wants_on(t) ? &on : &off;
    const AutoTestSecond second = {.delay_ms = (uint32_t)(w->delay_ms + i % 3),
                                   .shown = (uint32_t)w->fps,
                                   .target = 60,
                                   .freezes = t->freezes_seen,
                                   .acts = t->acts_seen + (uint32_t)w->acts};
    ended += auto_test_second(t, &second);
  }
  return ended;
}

#define PART (AUTO_TEST_SETTLE_S + AUTO_TEST_PART_S)
#define WHOLE (AUTO_TEST_SETTLE_STREAM_S + AUTO_TEST_PARTS * PART)

/* catches: a part of the wrong length, the seconds after a change counted, a test that never ends,
 * the option left on at its end. */
static void test_the_parts_follow_each_other(void) {
  const Way off = {70, 60, 1}, on = {55, 60, 1};
  AutoTest t;
  auto_test_start(&t);
  assert(!auto_test_wants_on(&t));
  const int whole = auto_test_minutes_left(&t);
  assert(whole >= 25 && whole <= 32);
  assert(play(&t, AUTO_TEST_SETTLE_STREAM_S + AUTO_TEST_PART_S - 1, off, on) == 0);
  assert(!auto_test_wants_on(&t));
  assert(play(&t, 1, off, on) == 1 && auto_test_wants_on(&t));
  assert(play(&t, PART, off, on) == 1 && !auto_test_wants_on(&t) && !auto_test_over(&t));
  assert(auto_test_minutes_left(&t) < whole);
  assert(play(&t, (AUTO_TEST_PARTS - 2) * PART, off, on) == AUTO_TEST_PARTS - 2);
  assert(auto_test_over(&t) && !auto_test_wants_on(&t) && auto_test_minutes_left(&t) == 0);
  assert(play(&t, 1000, off, on) == 0);
  assert(t.side[0].seconds == AUTO_TEST_PARTS / 2 * AUTO_TEST_PART_S);
  assert(t.side[1].seconds == t.side[0].seconds);
  const AutoTestResult r = auto_test_result(&t, false);
  assert(r.verdict == AUTO_TEST_BETTER && r.off.delay_ms == 71 && r.on.delay_ms == 56);
  assert(r.off.minutes == 12 && r.on.minutes == 12 && r.on.shown_x10 == 600);
}

/* catches: a verdict from a few seconds of play, and a broken connection starting the test again.
 */
static void test_short_and_broken_plays(void) {
  const Way off = {70, 60, 1}, on = {55, 60, 1};
  AutoTest t;
  auto_test_start(&t);
  play(&t, AUTO_TEST_SETTLE_STREAM_S + AUTO_TEST_PART_S + 2 * PART, off, on);
  assert(auto_test_result(&t, false).verdict == AUTO_TEST_TOO_SHORT);
  assert(auto_test_wants_on(&t));
  auto_test_stream_started(&t);
  assert(auto_test_wants_on(&t));
  play(&t, AUTO_TEST_SETTLE_STREAM_S + AUTO_TEST_PART_S, off, on);
  assert(t.side[0].seconds == 240 && t.side[1].seconds == 240);
  assert(auto_test_result(&t, false).verdict == AUTO_TEST_BETTER);
}

/* catches: the freezes of the stream counted in the wrong part or twice, or again after a new
 * connection starts its totals from zero. */
static void test_freezes_and_uneven_seconds(void) {
  AutoTest t;
  auto_test_start(&t);
  uint32_t total = 0;
  for (int i = 0; i < WHOLE; i++) {
    const bool on = auto_test_wants_on(&t);
    if (on && i % 100 == 0)
      total++;
    const AutoTestSecond second = {.delay_ms = 70,
                                   .shown = on && i % 10 == 0 ? 54 : 60,
                                   .target = 60,
                                   .freezes = total,
                                   .acts = (uint32_t)i};
    auto_test_second(&t, &second);
  }
  assert(auto_test_over(&t));
  const AutoTestResult r = auto_test_result(&t, false);
  assert(r.off.freezes_x10 == 0 && r.on.freezes_x10 >= 45 && r.on.freezes_x10 <= 75);
  assert(r.off.uneven_x10 == 0 && r.on.uneven_x10 >= 550 && r.on.uneven_x10 <= 650);
  assert(r.verdict == AUTO_TEST_WORSE);
  /* an option that shows fewer pictures on purpose is not judged on them, but is on freezes */
  assert(auto_test_result(&t, true).verdict == AUTO_TEST_WORSE);
}

/* catches: noise taken for a difference, and a gain with a price called a gain. */
static void test_verdicts(void) {
  AutoTest t;
  auto_test_start(&t);
  play(&t, WHOLE, (Way){70, 60, 1}, (Way){68, 60, 1});
  assert(auto_test_result(&t, false).verdict == AUTO_TEST_SAME);
  auto_test_start(&t);
  play(&t, WHOLE, (Way){70, 60, 1}, (Way){55, 50, 1});
  assert(auto_test_result(&t, false).verdict == AUTO_TEST_MIXED);
  assert(auto_test_result(&t, true).verdict == AUTO_TEST_BETTER);
}

/* catches: "no real difference" said of an option that never had anything to do (Late packet wait
 * on a link that loses nothing), or a chance difference given to it. */
static void test_an_option_that_never_acted(void) {
  AutoTest t;
  auto_test_start(&t);
  play(&t, WHOLE, (Way){70, 60, 1}, (Way){55, 60, 0});
  AutoTestResult r = auto_test_result(&t, false);
  assert(r.verdict == AUTO_TEST_IDLE && r.on.acts == 0 && r.off.acts > 0);
  auto_test_start(&t);
  play(&t, WHOLE, (Way){70, 60, 0}, (Way){55, 60, 1});
  assert(auto_test_result(&t, false).verdict == AUTO_TEST_BETTER);
}

int main(void) {
  test_the_parts_follow_each_other();
  test_short_and_broken_plays();
  test_freezes_and_uneven_seconds();
  test_verdicts();
  test_an_option_that_never_acted();
  printf("auto test: OK\n");
  return 0;
}
