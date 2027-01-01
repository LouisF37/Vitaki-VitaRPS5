// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the look at a decoded picture (vita/include/picture_check.h, VitaPlay 0.1.38).

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "picture_check.h"

#define W 960u
#define H 540u
#define STRIDE 960u

static uint32_t picture[STRIDE * 544];

static uint32_t rgb(unsigned r, unsigned g, unsigned b) {
  return 0xff000000u | b << 16 | g << 8 | r;
}

static void fill(uint32_t from, uint32_t to, uint32_t colour) {
  for (uint32_t i = from * STRIDE; i < to * STRIDE; i++)
    picture[i] = colour;
}

/* Something decoded: no two points alike. */
static void scene(uint32_t from, uint32_t to) {
  for (uint32_t y = from; y < to; y++)
    for (uint32_t x = 0; x < STRIDE; x++)
      picture[y * STRIDE + x] = rgb(x & 255, (x * 7 + y) & 255, (y * 3) & 255);
}

static unsigned look(void) {
  return picture_check_empty_rows(picture, STRIDE, W, H);
}

int main(void) {
  scene(0, 544);
  assert(look() == 0);
  /* Half of it, top or bottom, in both greens. */
  fill(270, 544, rgb(0, 77, 0));
  assert(look() >= 4 && look() >= PICTURE_CHECK_BAD_ROWS);
  scene(0, 544);
  fill(0, 270, rgb(0, 135, 0));
  assert(look() >= 4);
  fill(0, 544, rgb(0, 135, 0));
  assert(look() == PICTURE_CHECK_ROWS);
  /* One slice, 16 or 32 lines: not worth a word, and seldom looked at. */
  scene(0, 544);
  fill(200, 232, rgb(0, 135, 0));
  assert(look() < PICTURE_CHECK_BAD_ROWS);
  /* Dark, white, and games that are green: grass that varies, an even green menu, a green filter.
   */
  const uint32_t even[] = {rgb(0, 0, 0),    rgb(255, 255, 255), rgb(0, 255, 0), rgb(34, 139, 34),
                           rgb(0, 100, 0),  rgb(12, 135, 10),   rgb(0, 160, 0), rgb(0, 60, 0),
                           rgb(16, 77, 16), rgb(0, 135, 30)};
  for (unsigned i = 0; i < sizeof(even) / sizeof(even[0]); i++) {
    fill(0, 544, even[i]);
    assert(look() == 0);
  }
  for (uint32_t i = 0; i < STRIDE * 544; i++)
    picture[i] = rgb(0, 128 + (unsigned)(rand() % 14), 0);
  assert(look() == 0);
  assert(picture_check_empty_rows(NULL, STRIDE, W, H) == 0);
  assert(picture_check_empty_rows(picture, STRIDE, 8, 8) == 0);

  PictureAlarm a = {0};
  assert(!picture_alarm_note(&a, 1000000) && !picture_alarm_note(&a, 1100000));
  assert(picture_alarm_note(&a, 1200000));
  /* It starts again, and far apart they never add up. */
  assert(!picture_alarm_note(&a, 1300000));
  for (uint64_t t = 10; t < 100; t += 2)
    assert(!picture_alarm_note(&a, t * 1000000ull));
  assert(!picture_alarm_note(&a, 200000000ull) && !picture_alarm_note(&a, 200100000ull));
  assert(picture_alarm_note(&a, 200200000ull));

  printf("picture_check_tests: all passed\n");
  return 0;
}
