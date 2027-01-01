// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the foretold decoder time (vita/include/decode_foretell.h, VitaPlay 0.1.37).

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "decode_foretell.h"

#define STEP_US 500u
#define MAX_US 15000u

static uint32_t some(uint32_t below) {
  static uint32_t seed = 7;
  seed = seed * 1103515245u + 12345u;
  return below ? (seed >> 8) % below : 0;
}

/* How much later than asked an answer comes: the wake-up is late and the call takes a while. */
typedef struct {
  uint32_t least_us, spread_us;
} Lateness;

/* Measured on a Vita: 1061 us for each question that waits for 500, give or take 350. */
static const Lateness VITA = {210, 700};

/* One picture asked for as video.c does. Returns when it was seen, and counts the questions. */
static uint32_t ask(DecodeForetell *f, uint32_t bytes, uint32_t ready_us, Lateness late,
                    bool foretell, uint32_t *questions) {
  uint32_t t = 0, wait = STEP_US, empty = 0;
  bool foretold = false;
  const uint32_t first = foretell ? decode_foretell_first_us(f, bytes) : 0;
  if (first > STEP_US && first < MAX_US) {
    wait = first;
    foretold = true;
  }
  for (uint32_t asked = 1;; asked++) {
    t += wait + late.least_us + some(late.spread_us);
    (*questions)++;
    wait = foretold && asked <= DECODE_FORETELL_NEXT_TIMES ? DECODE_FORETELL_NEXT_US : STEP_US;
    if (t >= ready_us)
      break;
    empty = t;
  }
  decode_foretell_note(f, bytes, foretold, empty);
  return t;
}

/* The same pictures asked for all along, then foretold: seen as soon, with far fewer questions. */
static void compare(uint32_t base, uint32_t per_kb, uint32_t spread, Lateness late,
                    double most_questions) {
  double seen_ms[2], questions_each[2];
  for (int foretell = 0; foretell < 2; foretell++) {
    DecodeForetell f;
    decode_foretell_reset(&f);
    uint32_t questions = 0;
    uint64_t sum = 0;
    for (int i = 0; i < 40000; i++) {
      const uint32_t bytes = some(26 * 1024) + 60;
      const uint32_t ready = base + bytes * per_kb / 1024 + some(spread);
      if (i == 400)
        questions = 0;
      const uint32_t seen = ask(&f, bytes, ready, late, foretell, &questions);
      assert(seen >= ready);
      if (i >= 400)
        sum += seen - ready;
    }
    seen_ms[foretell] = (double)sum / 39600 / 1000;
    questions_each[foretell] = questions / 39600.0;
  }
  printf(
      "%5u + %2u/KB, late by %u to %u: seen %.2f ms after it is ready asking all along, %.2f "
      "foretold; %.1f questions, then %.1f\n",
      base, per_kb, late.least_us, late.least_us + late.spread_us, seen_ms[0], seen_ms[1],
      questions_each[0], questions_each[1]);
  assert(seen_ms[1] < seen_ms[0]);
  assert(questions_each[1] < most_questions);
}

/* The staircase of 0.1.37: over any minute, never later than asking all along. */
static void no_staircase(Lateness late) {
  DecodeForetell f;
  decode_foretell_reset(&f);
  uint32_t questions = 0;
  double worst = 0;
  for (int minute = 0; minute < 200; minute++) {
    uint64_t sum = 0;
    for (int i = 0; i < 200; i++)
      sum += ask(&f, 300, 8600 + some(400), late, true, &questions);
    if (minute > 0 && sum / 200.0 > worst)
      worst = sum / 200.0;
  }
  printf("small pictures, late by %u to %u: %.1f ms at worst over 200 pictures\n", late.least_us,
         late.least_us + late.spread_us, worst / 1000);
  assert(worst < 8800 + late.least_us + late.spread_us + 400);
}

int main(void) {
  DecodeForetell f = {0};
  assert(decode_foretell_first_us(&f, 5000) == 0);
  for (int i = 0; i < 29; i++)
    decode_foretell_note(&f, 0, false, i == 12 ? 8600 : 9000);
  assert(decode_foretell_first_us(&f, 0) == 0);
  decode_foretell_note(&f, 0, false, 9000);
  /* The earliest question that found nothing. */
  assert(decode_foretell_first_us(&f, 0) == 8600);
  assert(decode_foretell_first_us(&f, 10 * 1024) == 9250);
  /* There at once: earlier. Not there: a little later. Not foretold: nothing learnt. */
  decode_foretell_note(&f, 0, true, 0);
  assert(decode_foretell_first_us(&f, 0) == 8450);
  decode_foretell_note(&f, 0, true, 8900);
  assert(decode_foretell_first_us(&f, 0) == 8525);
  decode_foretell_note(&f, 0, false, 0);
  assert(decode_foretell_first_us(&f, 0) == 8525);
  /* Never a time before the feed, and pictures that are always there at once end as usual. */
  for (int i = 0; i < 90; i++)
    decode_foretell_note(&f, 0, decode_foretell_first_us(&f, 0) > STEP_US, 0);
  assert(decode_foretell_first_us(&f, 0) <= STEP_US);

  compare(9200, 85, 300, VITA, 2.5); /* 333/111 MHz */
  compare(8450, 47, 300, VITA, 2.5); /* 444/222 */
  compare(9200, 85, 1200, VITA, 3.0);
  for (uint32_t least = 0; least <= 900; least += 150)
    compare(9200, 85, 300, (Lateness){least, 200}, 3.0);
  for (uint32_t least = 0; least <= 900; least += 150)
    no_staircase((Lateness){least, 300});
  no_staircase(VITA);

  /* The speed changes in the middle of a stream. Slower costs a few questions; faster is followed
   * within a dozen pictures. */
  decode_foretell_reset(&f);
  uint32_t questions = 0;
  for (int i = 0; i < 300; i++)
    ask(&f, 8000, 9700, VITA, true, &questions);
  uint64_t late = 0;
  for (int i = 0; i < 300; i++) {
    const uint32_t seen = ask(&f, 8000, 8000, VITA, true, &questions);
    if (i >= 14)
      late += seen - 8000;
  }
  assert(late / 286 < 800);
  questions = 0;
  for (int i = 0; i < 300; i++)
    ask(&f, 8000, 9700, VITA, true, &questions);
  assert(questions < 300 * 4);

  printf("decode_foretell_tests: all passed\n");
  return 0;
}
