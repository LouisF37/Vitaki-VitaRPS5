// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for the VitaPlay navigation sounds, vita/include/ui/ui_sound_synth.h.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

#include "ui/ui_sound_synth.h"

static int16_t buf[UI_SOUND_MAX_SAMPLES];

/* catches: a sound too loud (it must stay quiet), not a whole number of grains (the port writes
 * whole grains), silent, or ending on a click (a large last sample). */
static void test_sounds(void) {
  for (int s = 0; s < UI_SOUND_COUNT; s++) {
    const int n = ui_sound_synth((UiSound)s, buf);
    assert(n > 0 && n % UI_SOUND_GRAIN == 0 && n <= UI_SOUND_MAX_SAMPLES);
    int peak = 0;
    for (int i = 0; i < n; i++)
      if (abs(buf[i]) > peak)
        peak = abs(buf[i]);
    assert(peak > 1000);         /* audible */
    assert(peak <= 32767 / 5);   /* at most 20 % of full scale */
    assert(abs(buf[n - 1]) < 50); /* faded out: no click */
  }
}

int main(void) {
  test_sounds();
  printf("ui_sound_synth_tests: all passed\n");
  return 0;
}
