// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/**
 * @file stick_zone.h
 * @brief A dead zone around the middle of a stick (VitaPlay 0.1.37). Pure.
 *
 * For a stick that no longer comes back to its middle: what lies inside the zone is the middle,
 * and outside the movement starts from nothing, so a small movement stays possible and the end of
 * the travel stays the end. The direction never changes. Tested in test/stick_zone_tests.c.
 */
#pragma once

#include <math.h>

/** Half the travel of a stick, in the Vita's numbers. */
#define STICK_TRAVEL 127.0f

/** stick_dead_zone() - @x and @y from the middle, -128 to 127; @percent of the travel. */
static inline void stick_dead_zone(int *x, int *y, int percent) {
  const float zone = STICK_TRAVEL * (float)percent / 100.0f;
  const float far = sqrtf((float)(*x * *x + *y * *y));
  if (far <= zone) {
    *x = 0;
    *y = 0;
    return;
  }
  /* A corner is further than the travel: there the stick is left as it is. */
  if (far >= STICK_TRAVEL)
    return;
  const float scale = (far - zone) / (STICK_TRAVEL - zone) * STICK_TRAVEL / far;
  *x = (int)lroundf((float)*x * scale);
  *y = (int)lroundf((float)*y * scale);
}
