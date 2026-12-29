// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the grain of Dark scenes (fine_grain.h). Run by ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fine_grain.h"

static uint8_t grain[FINE_GRAIN_SIZE * FINE_GRAIN_SIZE];

static int at(int x, int y) {
  return grain[(y & (FINE_GRAIN_SIZE - 1)) * FINE_GRAIN_SIZE + (x & (FINE_GRAIN_SIZE - 1))];
}

/* catches: a grain that darkens or lights one way more than the other, clouds, a seam. */
static void test_the_grain_is_even_and_fine(void) {
  assert(fine_grain_fill(grain, FINE_GRAIN_SIZE));
  int count[FINE_GRAIN_MAX + 1] = {0};
  for (int i = 0; i < FINE_GRAIN_SIZE * FINE_GRAIN_SIZE; i++) {
    assert(grain[i] <= FINE_GRAIN_MAX);
    count[grain[i]]++;
  }
  const int even = FINE_GRAIN_SIZE * FINE_GRAIN_SIZE / (FINE_GRAIN_MAX + 1);
  for (int v = 0; v <= FINE_GRAIN_MAX; v++)
    assert(count[v] > even * 95 / 100 && count[v] < even * 105 / 100);
  /* neighbours differ more than two points taken at random, over the edges too */
  long near = 0, far = 0, edge = 0;
  for (int y = 0; y < FINE_GRAIN_SIZE; y++) {
    for (int x = 0; x < FINE_GRAIN_SIZE; x++) {
      near += abs(at(x, y) - at(x + 1, y));
      far += abs(at(x, y) - at(x + 131, y + 77));
    }
    edge += abs(at(FINE_GRAIN_SIZE - 1, y) - at(0, y));
  }
  assert(near > far * 115 / 100);
  assert(edge * FINE_GRAIN_SIZE > far);
  /* a square of 16 x 16 has the same mean as the others within half a level: no blocks of its own */
  for (int y = 0; y < FINE_GRAIN_SIZE; y += 16) {
    for (int x = 0; x < FINE_GRAIN_SIZE; x += 16) {
      int sum = 0;
      for (int i = 0; i < 256; i++)
        sum += at(x + i % 16, y + i / 16);
      assert(abs(sum - FINE_GRAIN_MAX * 128) < 128);
    }
  }
}

/* catches: a corner of the picture without grain, or a piece read past the grain's edge. */
static void test_the_pieces_cover_the_picture(void) {
  static uint8_t seen[544][960];
  const uint32_t moves[][2] = {{0, 0}, {1, 1}, {511, 511}, {300, 500}, {12345, 987654}};
  for (unsigned m = 0; m < sizeof(moves) / sizeof(moves[0]); m++) {
    memset(seen, 0, sizeof(seen));
    FineGrainPiece p[FINE_GRAIN_PIECES_MAX];
    const int n = fine_grain_pieces(0, 2, 960, 540, moves[m][0], moves[m][1], p);
    assert(n > 0 && n <= FINE_GRAIN_PIECES_MAX);
    for (int i = 0; i < n; i++) {
      assert(p[i].from_x >= 0 && p[i].from_x + p[i].w <= FINE_GRAIN_SIZE && p[i].w > 0);
      assert(p[i].from_y >= 0 && p[i].from_y + p[i].h <= FINE_GRAIN_SIZE && p[i].h > 0);
      for (int y = p[i].y; y < p[i].y + p[i].h; y++)
        for (int x = p[i].x; x < p[i].x + p[i].w; x++)
          seen[y][x]++;
    }
    for (int y = 0; y < 544; y++)
      for (int x = 0; x < 960; x++)
        assert(seen[y][x] == (y >= 2 && y < 542 ? 1 : 0));
  }
}

int main(void) {
  test_the_grain_is_even_and_fine();
  test_the_pieces_cover_the_picture();
  printf("fine grain: OK\n");
  return 0;
}
