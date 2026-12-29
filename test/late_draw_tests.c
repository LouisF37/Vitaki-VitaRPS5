#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "late_draw.h"

#define P 16683u
#define LAST 5000u

/* catches: a refresh lost because the work of the last pass ended just after it began (once a
 * second at 333 / 111 MHz in 0.1.32). */
static void test_a_begun_refresh_is_not_lost(void) {
  LateDraw ld = {.next_us = 1000000};
  assert(late_draw_begun(&ld, 1000900, P, LAST) == 1000000);
  assert(ld.unwaited == 1);
}

static void test_waits_when_the_refresh_is_ahead(void) {
  LateDraw ld = {.next_us = 1000000};
  assert(late_draw_begun(&ld, 997800, P, LAST) == 0);
  assert(ld.unwaited == 0);
  ld.next_us = 0;
  assert(late_draw_begun(&ld, 997800, P, LAST) == 0);
}

/* catches: waiting a whole refresh because the clock was read 100 us before the time expected. */
static void test_close_counts_as_begun(void) {
  LateDraw ld = {.next_us = 1000000};
  assert(late_draw_begun(&ld, 999900, P, LAST) == 1000000);
}

/* catches: drawing for a refresh that is nearly over. */
static void test_too_late_in_the_refresh_waits(void) {
  LateDraw ld = {.next_us = 1000000};
  assert(late_draw_begun(&ld, 1000000 + P - LAST + 1, P, LAST) == 0);
  assert(late_draw_begun(&ld, 1000000 + P + 500, P, LAST) == 1000000 + P);
  assert(late_draw_begun(&ld, 1000000 + 5 * P, P, LAST) == 0);
}

static void test_missed_swaps_are_counted(void) {
  LateDraw ld = {.next_us = 1000000};
  late_draw_swapped(&ld, 993000, 997800);
  assert(ld.missed == 0);
  late_draw_swapped(&ld, 995500, 1000300);
  assert(ld.missed == 1);
}

/* catches: an automatic margin that moves away from the two speeds measured on a Vita. */
static void test_auto_margin(void) {
  LateDraw ld;
  memset(&ld, 0, sizeof(ld));
  assert(late_draw_auto_margin_us(&ld) == 7000);
  for (int i = 0; i < 2000; i++)
    late_draw_swapped(&ld, 1000, 1000 + 2500);
  assert(late_draw_auto_margin_us(&ld) >= 6900 && late_draw_auto_margin_us(&ld) <= 7300);
  for (int i = 0; i < 2000; i++)
    late_draw_swapped(&ld, 1000, 1000 + 4400);
  assert(late_draw_auto_margin_us(&ld) >= 8800 && late_draw_auto_margin_us(&ld) <= 9200);
  for (int i = 0; i < 2000; i++)
    late_draw_swapped(&ld, 1000, 1000 + 30000);
  assert(late_draw_auto_margin_us(&ld) == 11000);
  for (int i = 0; i < 2000; i++)
    late_draw_swapped(&ld, 1000, 1000 + 100);
  assert(late_draw_auto_margin_us(&ld) == 5000);
}

int main(void) {
  test_a_begun_refresh_is_not_lost();
  test_waits_when_the_refresh_is_ahead();
  test_close_counts_as_begun();
  test_too_late_in_the_refresh_waits();
  test_missed_swaps_are_counted();
  test_auto_margin();
  printf("late_draw_tests: ok\n");
  return 0;
}
