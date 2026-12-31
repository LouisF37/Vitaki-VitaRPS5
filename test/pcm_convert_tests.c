// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
// Tests of pcm_convert.c (VitaPlay 0.1.32) against what Opus does: scaled by 32768, held at the
// ends of the range, rounded to the nearest. Run on the PC (the plain C) and, by
// tools/arm_tests.sh, as ARM code (the NEON).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pcm_convert.h"

static int failures = 0;

static int16_t as_opus(float x) {
  x *= 32768.0f;
  x = x > -32768.0f ? x : -32768.0f;
  x = x < 32767.0f ? x : 32767.0f;
  return (int16_t)lrintf(x);
}

static void check(int ok, const char *what, float x, int got, int expected) {
  if (ok)
    return;
  failures++;
  if (failures < 20)
    printf("FAIL %s: %.9g gives %d, expected %d\n", what, (double)x, got, expected);
}

/* pcm_louder(): every value there is, alone (the plain C) and by eight (the NEON). */
static void louder_tests(void) {
  static const int PERCENT[] = {125, 150, 200};
  static int16_t by_eight[65536 + 8];
  for (int p = 0; p < 3; p++) {
    const int percent = PERCENT[p];
    for (int i = 0; i < 65536; i++)
      by_eight[i] = (int16_t)(i - 32768);
    memset(by_eight + 65536, 0x55, 16);
    pcm_louder(by_eight, 65536, percent);
    check(by_eight[65536] == 0x5555, "louder, written outside", 0, by_eight[65536], 0x5555);
    int before = -32768;
    for (int i = 0; i < 65536; i++) {
      const int x = i - 32768;
      int16_t alone = (int16_t)x;
      pcm_louder(&alone, 1, percent);
      /* Both compute in floating point, one of them with fused steps on some machines. */
      check(abs(alone - by_eight[i]) <= 1, "louder, by eight", (float)x, by_eight[i], alone);
      check(alone >= before, "louder, falls", (float)x, alone, before);
      check(abs(alone) >= abs(x) - (x == -32768), "louder, quieter", (float)x, alone, x);
      if (abs(x) * percent <= (200 - percent) * 32767)
        check(fabsf((float)alone - (float)x * (float)percent / 100.0f) <= 0.51f, "louder, straight",
              (float)x, alone, x * percent / 100);
      before = alone;
    }
    check(by_eight[65535] == 32767, "louder, the top", 32767, by_eight[65535], 32767);
    check(by_eight[32768] == 0, "louder, silence", 0, by_eight[32768], 0);
  }
  int16_t same[9] = {-32768, -100, 0, 100, 32767, 1, -1, 5, 6};
  pcm_louder(same, 9, 100);
  check(same[0] == -32768 && same[4] == 32767 && same[8] == 6, "100 %", 0, same[0], -32768);
}

int main(void) {
  enum { N = 960 };
  static float in[N + 3];
  static int16_t out[N + 3];
  unsigned seed = 1;
  for (int round = 0; round < 400; round++) {
    float peak = 0.0f;
    const int n = round < 40 ? round : N;
    const float gain = round % 7 == 0 ? 1.6f : 0.9f;
    for (int i = 0; i < n; i++) {
      seed = seed * 1103515245u + 12345u;
      in[i + 1] = gain * ((float)((seed >> 8) & 0xffff) / 32768.0f - 1.0f) + (float)round * 1e-7f;
      if (fabsf(in[i + 1]) > peak)
        peak = fabsf(in[i + 1]);
    }
    memset(out, 0x55, sizeof(out));
    const float got_peak = pcm_from_float(in + 1, out + 1, (size_t)n);
    check(got_peak == peak, "peak", got_peak, round, 0);
    for (int i = 0; i < n; i++) {
      /* Exactly halfway, Opus rounds to the even one and we away from zero. */
      const int expected = as_opus(in[i + 1]);
      check(abs(out[i + 1] - expected) <=
                (fabsf(in[i + 1] * 32768.0f - truncf(in[i + 1] * 32768.0f)) == 0.5f),
            "sample", in[i + 1], out[i + 1], expected);
    }
    check(out[0] == 0x5555 && out[n + 1] == 0x5555, "written outside", 0, out[n + 1], 0x5555);
  }
  const float ends[8] = {1.0f, -1.0f, 5.0f, -5.0f, 0.0f, 32767.4f / 32768.0f, 1e-9f, -1e-9f};
  const int16_t expected[8] = {32767, -32768, 32767, -32768, 0, 32767, 0, 0};
  int16_t got[8];
  pcm_from_float(ends, got, 8);
  for (int i = 0; i < 8; i++)
    check(got[i] == expected[i], "end of range", ends[i], got[i], expected[i]);
  for (int i = 0; i < 8; i++) {
    pcm_from_float(ends + i, got, 1);
    check(got[0] == expected[i], "end of range, alone", ends[i], got[0], expected[i]);
  }
  louder_tests();
  printf(failures ? "%d failures\n" : "pcm convert tests: OK\n", failures);
  return failures ? 1 : 0;
}
