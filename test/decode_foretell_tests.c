// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the foretold decoder time (vita/include/decode_foretell.h, VitaPlay 0.1.37).

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "decode_foretell.h"

#define STEP_US 550u

/* One picture asked for as video.c does: first at the foretold time, then every step. Returns when
 * it was seen, and counts the questions. */
static uint32_t ask(DecodeForetell *f, uint32_t bytes, uint32_t ready_us, uint32_t *questions) {
  uint32_t t = decode_foretell_first_us(f, bytes);
  if (t < STEP_US)
    t = STEP_US;
  (*questions)++;
  while (t < ready_us) {
    t += STEP_US;
    (*questions)++;
  }
  decode_foretell_note(f, bytes, t);
  return t;
}

static uint32_t some(uint32_t below) {
  static uint32_t seed = 7;
  seed = seed * 1103515245u + 12345u;
  return (seed >> 8) % below;
}

/* A decoder that takes base + per_kb: pictures are seen as soon as when asking all along. */
static void steady(uint32_t base, uint32_t per_kb, uint32_t most_questions) {
  DecodeForetell f;
  decode_foretell_reset(&f);
  uint32_t questions = 0;
  int64_t late_sum = 0;
  uint32_t late_max = 0;
  for (int i = 0; i < 5000; i++) {
    const uint32_t bytes = some(26 * 1024) + 60;
    const uint32_t ready = base + bytes * per_kb / 1024 + some(300);
    if (i == 200)
      questions = 0;
    const uint32_t seen = ask(&f, bytes, ready, &questions);
    assert(seen >= ready || seen == STEP_US);
    const uint32_t late = seen > ready ? seen - ready : 0;
    if (i >= 200) {
      late_sum += late;
      if (late > late_max)
        late_max = late;
    }
  }
  const double mean = (double)late_sum / 4800, each = questions / 4800.0;
  printf("%u + %u/KB: seen %.0f us after it is ready (%u at most), %.1f questions\n", base, per_kb,
         mean, late_max, each);
  /* Asking all along: half a step late on average, a step at most. */
  assert(mean < STEP_US * 0.62 && late_max < STEP_US * 2);
  assert(each < most_questions);
}

int main(void) {
  DecodeForetell f = {0};
  assert(decode_foretell_first_us(&f, 5000) == 0);
  for (int i = 0; i < 29; i++)
    decode_foretell_note(&f, 0, 9000);
  assert(decode_foretell_first_us(&f, 0) == 0);
  decode_foretell_note(&f, 0, 9000);
  assert(decode_foretell_first_us(&f, 0) == 8500);
  assert(decode_foretell_first_us(&f, 10 * 1024) == 9150);
  /* One faster picture is enough to ask earlier, for sixty pictures. */
  decode_foretell_note(&f, 0, 7000);
  assert(decode_foretell_first_us(&f, 0) == 6500);
  for (int i = 0; i < 59; i++)
    decode_foretell_note(&f, 0, 9000);
  assert(decode_foretell_first_us(&f, 0) == 6500);
  decode_foretell_note(&f, 0, 9000);
  assert(decode_foretell_first_us(&f, 0) == 8500);
  /* Never a time before the feed. */
  decode_foretell_note(&f, 200 * 1024, 100);
  assert(decode_foretell_first_us(&f, 0) == 0);

  steady(9400, 85, 5); /* 333/111 MHz */
  steady(8650, 47, 5); /* 444/222 */

  /* The speed changes in the middle of a stream: slower costs a few questions, faster is followed
   * within a few pictures, a step at a time. */
  decode_foretell_reset(&f);
  uint32_t questions = 0;
  for (int i = 0; i < 300; i++)
    ask(&f, 8000, 9700, &questions);
  uint32_t worst = 0;
  for (int i = 0; i < 300; i++) {
    const uint32_t seen = ask(&f, 8000, 8000, &questions);
    if (i >= 4 && seen - 8000 > worst)
      worst = seen - 8000;
  }
  assert(worst < 2 * STEP_US);
  questions = 0;
  for (int i = 0; i < 300; i++)
    ask(&f, 8000, 9700, &questions);
  assert(questions < 300 * 6);

  printf("decode_foretell_tests: all passed\n");
  return 0;
}
