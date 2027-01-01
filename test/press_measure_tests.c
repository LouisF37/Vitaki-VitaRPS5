// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for the stream menu's "Measure delay" test, vita/include/press_measure.h
// (VitaPlay). Run with ./tools/native_tests.sh, or:
//   cc -std=c99 -Wall -Wextra -I vita/include test/press_measure_tests.c vita/src/press_measure.c
//   -o /tmp/pm_tests

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "press_measure.h"

#define SEC 1000000ull

static PressSample clear_sample(int32_t first_us, int32_t shown_us) {
  PressSample s = {0};
  s.waiting = 1;
  s.order_ok = true;
  s.in_burst = false;
  s.first_us = first_us;
  s.assembled_us = first_us + 1000;
  s.decoded_us = shown_us - 2000;
  s.shown_us = shown_us;
  return s;
}

/* catches: an unclear sample (two presses waiting, out of order, sent during a move, no first
 * packet) counted in the result. */
static void test_only_clear_samples_count(void) {
  PressMeasure pm;
  press_measure_reset(&pm);
  PressSample s = clear_sample(120000, 180000);
  assert(!press_measure_add(&pm, &s, 0)); /* not running: ignored */
  assert(pm.n == 0 && pm.rejected == 0);
  press_measure_start(&pm, 0);
  PressSample amb = s;
  amb.waiting = 2;
  PressSample order = s;
  order.order_ok = false;
  PressSample burst = s;
  burst.in_burst = true;
  PressSample nofirst = s;
  nofirst.first_us = 0;
  press_measure_add(&pm, &amb, 1);
  press_measure_add(&pm, &order, 2);
  press_measure_add(&pm, &burst, 3);
  press_measure_add(&pm, &nofirst, 4);
  assert(pm.n == 0 && pm.rejected == 4);
  press_measure_add(&pm, &s, 5);
  assert(pm.n == 1);
}

/* A press is shown on a refresh of the screen: what the average is for (VitaPlay 0.1.38). */
static void test_average_moves_where_the_median_does_not(void) {
  PressMeasure few;
  /* One press in four a refresh sooner: the median does not see it, the average does; and one press
   * the console took a second to answer moves neither. */
  press_measure_start(&few, 0);
  for (int i = 0; i < PRESS_MEASURE_TARGET; i++) {
    PressSample s = clear_sample(120000, i == 7 ? 1177000 : (i % 4 == 0 ? 160000 : 177000));
    press_measure_add(&few, &s, (uint64_t)(i + 1) * SEC);
  }
  assert(few.total_ms == 177 && few.mean_ms >= 173 && few.mean_ms <= 175);
  assert(few.max_ms == 1177);
}

/* catches: wrong medians, or the Vita part taken from medians instead of per sample. 20 samples:
 * total 160..198 ms by 2, first 100..138 ms by 2, so every Vita part is 60 ms. */
static void test_twenty_samples_give_medians(void) {
  PressMeasure pm;
  press_measure_start(&pm, 0);
  bool done = false;
  for (int i = 0; i < PRESS_MEASURE_TARGET; i++) {
    PressSample s = clear_sample(100000 + i * 2000, 160000 + i * 2000);
    done = press_measure_add(&pm, &s, (uint64_t)(i + 1) * SEC);
    assert(done == (i == PRESS_MEASURE_TARGET - 1));
  }
  assert(pm.state == PRESS_MEASURE_DONE);
  assert(pm.total_ms == 179); /* (178 + 180) / 2 */
  assert(pm.first_ms == 119);
  assert(pm.vita_ms == 60);
  assert(pm.min_ms == 160 && pm.max_ms == 198);
  assert(pm.mean_ms == 179);
  assert(pm.end_us == 20 * SEC);
  /* The Vita's part in three: 1 ms to the whole picture, 57 to the decoded one, 2 to the screen. */
  assert(pm.receive_ms == 1 && pm.decode_ms == 57 && pm.wait_ms == 2);
  char line[80];
  press_measure_line(&pm, 49, line, sizeof(line));
  assert(strcmp(line, "PS5 70, network 49, Vita 60 ms (1 + 57 + 2)") == 0);
  press_measure_line(&pm, 0, line, sizeof(line));
  assert(strcmp(line, "PS5 and network 119, Vita 60 ms (1 + 57 + 2)") == 0);
}

/* catches: a timed-out test with enough samples not giving its result, too few not failing,
 * and a result that never leaves the screen. */
static void test_timeout_and_show(void) {
  PressMeasure pm;
  press_measure_start(&pm, 0);
  for (int i = 0; i < PRESS_MEASURE_MIN; i++) {
    PressSample s = clear_sample(110000, 170000 + i * 10000);
    press_measure_add(&pm, &s, SEC);
  }
  assert(!press_measure_tick(&pm, PRESS_MEASURE_TIMEOUT_US - 1));
  assert(press_measure_tick(&pm, PRESS_MEASURE_TIMEOUT_US));
  assert(pm.state == PRESS_MEASURE_DONE && pm.n == PRESS_MEASURE_MIN && pm.total_ms == 190);
  assert(!press_measure_tick(&pm, PRESS_MEASURE_TIMEOUT_US + PRESS_MEASURE_SHOW_US - 1));
  assert(press_measure_tick(&pm, PRESS_MEASURE_TIMEOUT_US + PRESS_MEASURE_SHOW_US));
  assert(pm.state == PRESS_MEASURE_IDLE);

  press_measure_start(&pm, 5 * SEC);
  PressSample s = clear_sample(110000, 170000);
  press_measure_add(&pm, &s, 6 * SEC);
  assert(press_measure_tick(&pm, 5 * SEC + PRESS_MEASURE_TIMEOUT_US));
  assert(pm.state == PRESS_MEASURE_FAILED && pm.n == 1);
}

/* catches: a restart keeping the previous test's samples. */
static void test_restart_clears(void) {
  PressMeasure pm;
  press_measure_start(&pm, 0);
  PressSample s = clear_sample(110000, 170000);
  press_measure_add(&pm, &s, 1);
  press_measure_start(&pm, 2);
  assert(pm.n == 0 && pm.rejected == 0 && pm.state == PRESS_MEASURE_RUNNING && pm.start_us == 2);
}

int main(void) {
  test_only_clear_samples_count();
  test_twenty_samples_give_medians();
  test_average_moves_where_the_median_does_not();
  test_timeout_and_show();
  test_restart_clears();
  printf("press_measure_tests: all passed\n");
  return 0;
}
