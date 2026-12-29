// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "fine_grain.h"

#include <stdlib.h>
#include <string.h>

#define SIZE FINE_GRAIN_SIZE
#define WRAP (SIZE - 1)
#define SPAN 1020 /* 4 x 255: how far a point can be from its four neighbours' sum */

/* What sets a point apart from its four neighbours. */
static int contrast(const uint8_t *noise, int x, int y) {
  return 4 * noise[y * SIZE + x] - noise[y * SIZE + ((x + 1) & WRAP)] -
         noise[y * SIZE + ((x - 1) & WRAP)] - noise[((y + 1) & WRAP) * SIZE + x] -
         noise[((y - 1) & WRAP) * SIZE + x];
}

bool fine_grain_fill(uint8_t *out, int stride) {
  uint8_t *noise = malloc(SIZE * SIZE);
  uint32_t *rank = calloc(2 * SPAN + 2, sizeof(*rank));
  if (!noise || !rank) {
    free(noise);
    free(rank);
    return false;
  }
  uint32_t seed = 0x9E3779B9u;
  for (int i = 0; i < SIZE * SIZE; i++) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    noise[i] = (uint8_t)(seed >> 24);
  }
  for (int y = 0; y < SIZE; y++)
    for (int x = 0; x < SIZE; x++)
      rank[contrast(noise, x, y) + SPAN + 1]++;
  for (int i = 1; i < 2 * SPAN + 2; i++)
    rank[i] += rank[i - 1]; /* rank[c + SPAN]: points of a lower contrast than c */
  for (int y = 0; y < SIZE; y++)
    for (int x = 0; x < SIZE; x++)
      out[y * stride + x] = (uint8_t)((uint64_t)rank[contrast(noise, x, y) + SPAN] *
                                      (FINE_GRAIN_MAX + 1) / (SIZE * SIZE));
  free(noise);
  free(rank);
  return true;
}

int fine_grain_pieces(int x, int y, int w, int h, uint32_t move_x, uint32_t move_y,
                      FineGrainPiece out[FINE_GRAIN_PIECES_MAX]) {
  int count = 0;
  int from_y = (int)(move_y & WRAP);
  for (int done_y = 0; done_y < h; from_y = 0) {
    const int piece_h = h - done_y < SIZE - from_y ? h - done_y : SIZE - from_y;
    int from_x = (int)(move_x & WRAP);
    for (int done_x = 0; done_x < w; from_x = 0) {
      const int piece_w = w - done_x < SIZE - from_x ? w - done_x : SIZE - from_x;
      if (count == FINE_GRAIN_PIECES_MAX)
        return count;
      out[count++] = (FineGrainPiece){.x = x + done_x,
                                      .y = y + done_y,
                                      .from_x = from_x,
                                      .from_y = from_y,
                                      .w = piece_w,
                                      .h = piece_h};
      done_x += piece_w;
    }
    done_y += piece_h;
  }
  return count;
}
