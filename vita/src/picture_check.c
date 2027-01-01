// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* A look at a decoded picture (see picture_check.h). */

#include "picture_check.h"

#include <string.h>

/* Zero in Y, U and V: red and blue under nothing, green 77 in BT.709 and 135 in BT.601, give or
 * take the decoder's rounding. */
static bool empty_green(uint32_t pixel) {
  const uint32_t red = pixel & 0xffu, green = pixel >> 8 & 0xffu, blue = pixel >> 16 & 0xffu;
  return red <= 2 && blue <= 2 && ((green >= 70 && green <= 84) || (green >= 128 && green <= 142));
}

unsigned picture_check_empty_rows(const volatile uint32_t *pixels, uint32_t stride, uint32_t width,
                                  uint32_t height) {
  if (!pixels || width < PICTURE_CHECK_POINTS * 2u || height < PICTURE_CHECK_ROWS * 2u)
    return 0;
  unsigned empty = 0;
  for (uint32_t r = 0; r < PICTURE_CHECK_ROWS; r++) {
    const volatile uint32_t *line =
        pixels + (size_t)stride * ((2u * r + 1u) * height / (2u * PICTURE_CHECK_ROWS));
    const uint32_t first = line[width / (2u * PICTURE_CHECK_POINTS)] & 0xffffffu;
    if (!empty_green(first))
      continue;
    uint32_t p = 1;
    while (p < PICTURE_CHECK_POINTS &&
           (line[(2u * p + 1u) * width / (2u * PICTURE_CHECK_POINTS)] & 0xffffffu) == first)
      p++;
    empty += p == PICTURE_CHECK_POINTS ? 1u : 0u;
  }
  return empty;
}

bool picture_alarm_note(PictureAlarm *a, uint64_t now_us) {
  if (a->count == PICTURE_ALARM_TIMES)
    a->count = 0;
  memmove(a->at_us + 1, a->at_us, sizeof(a->at_us) - sizeof(a->at_us[0]));
  a->at_us[0] = now_us;
  a->count++;
  if (a->count < PICTURE_ALARM_TIMES)
    return false;
  if (now_us - a->at_us[PICTURE_ALARM_TIMES - 1] <= PICTURE_ALARM_US)
    return true;
  a->count = PICTURE_ALARM_TIMES - 1; /* the oldest no longer counts */
  return false;
}
