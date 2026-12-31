// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the dead zone of the sticks (vita/include/stick_zone.h, VitaPlay 0.1.37).

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "stick_zone.h"

int main(void) {
  for (int percent = 5; percent <= 15; percent += 5) {
    const float zone = STICK_TRAVEL * (float)percent / 100.0f;
    for (int x = -128; x <= 127; x++) {
      for (int y = -128; y <= 127; y++) {
        int a = x, b = y;
        stick_dead_zone(&a, &b, percent);
        assert(a >= -128 && a <= 127 && b >= -128 && b <= 127);
        assert(abs(a) <= abs(x) && abs(b) <= abs(y) && a * x >= 0 && b * y >= 0);
        const float far = sqrtf((float)(x * x + y * y));
        if (far <= zone)
          assert(a == 0 && b == 0);
        else if (far >= STICK_TRAVEL)
          assert(a == x && b == y);
        else /* the direction, to the rounding */
          assert(fabsf((float)a * (float)y - (float)b * (float)x) <= 0.51f * (float)(abs(x) + abs(y)));
      }
    }
    /* Along one axis: from nothing, one by one, to the end. */
    int before = 0;
    for (int x = 0; x <= 127; x++) {
      int a = x, b = 0;
      stick_dead_zone(&a, &b, percent);
      assert(a >= before && a - before <= 2 && b == 0);
      before = a;
    }
    assert(before == 127);
  }
  printf("stick_zone_tests: all passed\n");
  return 0;
}
