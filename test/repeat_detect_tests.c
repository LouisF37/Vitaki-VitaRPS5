// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for vita/src/repeat_detect.c (VitaPlay 0.1.30, streaming.md 16.2). Run with
// ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "repeat_detect.h"

/* A 30 fps game: a picture of 6 to 9 kB, then its repeat of about 1 kB. */
static int run_pairs(RepeatDetect *d, uint32_t *seq, int pairs, int *wrong) {
  int found = 0;
  for (int i = 0; i < pairs; i++) {
    if (repeat_detect_feed(d, (*seq)++, 6000u + (uint32_t)(i * 997 % 3000)))
      (*wrong)++;
    if (repeat_detect_feed(d, (*seq)++, 800u + (uint32_t)(i * 131 % 500)))
      found++;
  }
  return found;
}

int main(void) {
  RepeatDetect d;
  uint32_t seq = 1;
  int wrong = 0;
  repeat_detect_reset(&d);
  assert(run_pairs(&d, &seq, 60, &wrong) >= 55 && wrong == 0);

  /* A lost picture shifts the pairs: learnt again within a quarter of a second, and no real picture
   * is called a repeat meanwhile. */
  repeat_detect_feed(&d, seq++, 7000);
  assert(run_pairs(&d, &seq, 8, &wrong) == 0 || wrong == 0);
  assert(run_pairs(&d, &seq, 30, &wrong) >= 29 && wrong == 0);

  /* A 60 fps game: sizes vary, nothing alternates. */
  repeat_detect_reset(&d);
  uint32_t x = 12345;
  int called = 0;
  for (int i = 0; i < 3000; i++) {
    x = x * 1103515245u + 12345u;
    called += repeat_detect_feed(&d, seq++, 5000u + (x >> 16) % 3000u);
  }
  assert(called == 0);

  /* A key frame, then small ones: one small picture is not a repeat. */
  assert(!repeat_detect_feed(&d, seq++, 60000) && !repeat_detect_feed(&d, seq++, 5000));

  /* A still picture: all as small as each other. */
  for (int i = 0; i < 200; i++)
    assert(!repeat_detect_feed(&d, seq++, 90));

  printf("repeat_detect_tests: all passed\n");
  return 0;
}
