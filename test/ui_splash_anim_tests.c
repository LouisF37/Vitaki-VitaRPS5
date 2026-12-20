// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for the VitaPlay start-up animation, vita/include/ui/ui_splash_anim.h.
// Run with ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "ui/ui_splash_anim.h"

/* catches: the steps out of order (fill before the trace ends, the ribbon before the fill, the
 * word before the mark), or the intro not finished when the flight may start. */
static void test_order(void) {
  SplashFrame f = splash_anim_at(0.0f, -1.0f);
  assert(f.trace == 0.0f && f.fill == 0.0f && f.word == 0.0f && f.bar == 0.0f && f.fly == 0.0f);
  f = splash_anim_at(600.0f, -1.0f);
  assert(f.trace > 0.4f && f.trace < 0.6f && f.fill == 0.0f && f.outline == 1.0f);
  f = splash_anim_at(1000.0f, -1.0f);
  assert(f.trace == 1.0f && f.fill == 1.0f && f.outline == 0.0f && f.wave == 0.0f);
  f = splash_anim_at(1300.0f, -1.0f);
  assert(f.wave == 1.0f && f.word > 0.0f && f.word < 1.0f && f.word_rise > 0.0f);
  f = splash_anim_at(SPLASH_ANIM_INTRO_MS, -1.0f);
  assert(f.word == 1.0f && f.word_rise == 0.0f && f.bar == 0.0f);
  f = splash_anim_at(SPLASH_ANIM_INTRO_MS + 400.0f, -1.0f);
  assert(f.bar == 1.0f && f.bar_phase >= 0.0f && f.bar_phase < 1.0f);
}

/* catches: the flight not ending on the top bar, the word or bar staying during it, or a skip
 * leaving the mark half drawn. */
static void test_flight_and_skip(void) {
  SplashFrame f = splash_anim_at(2500.0f, SPLASH_ANIM_FLY_MS);
  assert(fabsf(f.fly - 1.0f) < 1e-5f && f.word == 0.0f && f.bar == 0.0f);
  f = splash_anim_at(400.0f, 10.0f); /* skipped early */
  assert(f.trace == 1.0f && f.fill == 1.0f && f.wave == 1.0f && f.outline == 0.0f);
  assert(f.fly > 0.0f && f.fly < 0.2f);
}

/* catches: an outline that is not closed or leaves the mark's box. */
static void test_outline(void) {
  float xs[SPLASH_MARK_POINTS], ys[SPLASH_MARK_POINTS];
  splash_mark_outline(xs, ys);
  for (int i = 0; i < SPLASH_MARK_POINTS; i++)
    assert(xs[i] >= 20.0f && xs[i] <= 90.0f && ys[i] >= 10.0f && ys[i] <= 90.0f);
  assert(fabsf(xs[0] - xs[SPLASH_MARK_POINTS - 1]) < 1.0f &&
         fabsf(ys[0] - ys[SPLASH_MARK_POINTS - 1]) < 1.0f);
}

int main(void) {
  test_order();
  test_flight_and_skip();
  test_outline();
  printf("ui_splash_anim_tests: all passed\n");
  return 0;
}
