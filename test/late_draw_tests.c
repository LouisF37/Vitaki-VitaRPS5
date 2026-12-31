#include <assert.h>
#include <stdbool.h>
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
/* Refreshes without a new picture in 300, with a drawing of @cost_us that may begin from @margin_us
 * to @last_us before the next refresh. A picture is ready every refresh, at @phase_us of it; the
 * thread wakes up to 1 ms late, and a swap is only taken half a millisecond before the refresh. */
static int empty_refreshes(uint32_t cost_us, uint32_t margin_us, uint32_t last_us,
                           uint32_t phase_us) {
  int empty = 0, next = 4;
  for (int i = 5; i < 305; i++) {
    const uint64_t t0 = (uint64_t)i * P, to = t0 + P - last_us;
    uint64_t begin = t0 + P - margin_us + ((uint32_t)i * 7919u) % 1000;
    const uint64_t ready = (uint64_t)next * P + phase_us;
    if (ready > begin)
      begin = ready;
    const bool drawn = begin <= to;
    next += drawn ? 1 : 0;
    if (!drawn || begin + cost_us + 500 > t0 + P)
      empty++;
  }
  return empty;
}

/* VitaPlay 0.1.37. catches: the picture uneven while the stream menu is open at 111 MHz, where a
 * drawing takes 10.8 ms: with the largest margin, 11 ms, most of them ended after the refresh. */
static void test_whole(void) {
  LateDraw ld = {0};
  assert(late_draw_whole_last_call_us(&ld) == 12500);
  for (int i = 0; i < 400; i++)
    late_draw_swapped(&ld, 1000, 1000 + 10800);
  const uint32_t last = late_draw_whole_last_call_us(&ld);
  assert(last >= 12200 && last <= 12400);
  int worst = 0, worst_before = 0;
  for (uint32_t phase = 0; phase < P; phase += 250) {
    const int now = empty_refreshes(10800, P, last, phase);
    const int before = empty_refreshes(10800, 11000, 9000, phase);
    worst = now > worst ? now : worst;
    worst_before = before > worst_before ? before : worst_before;
  }
  printf("menu open: %d refreshes of 300 without a new picture at worst, %d before\n", worst,
         worst_before);
  assert(worst <= 3 && worst_before > 100);
}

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
  test_whole();
  printf("late_draw_tests: ok\n");
  return 0;
}
