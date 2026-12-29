/**
 * @file fine_grain.h
 * @brief The grain of Dark scenes, Fine grain (VitaPlay 0.1.33; pure, host-tested)
 *
 * In the dark the PS5's encoder leaves squares of 16 x 16 points one to three levels apart, which
 * the eye finds at once on a dark screen. A white veil, a different and almost null opacity at each
 * point, is drawn over the picture with the usual blending: it adds opacity x (255 - level), so it
 * is strongest on black and fades to nothing on white, and the step between two squares drowns in
 * it. The veil moves at each picture. No shader of ours, one more pass of the graphics chip
 * (docs/design/streaming.md 19.11).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define FINE_GRAIN_SIZE 512 /* points a side, one byte each */
#define FINE_GRAIN_MAX 8    /* the highest opacity, out of 255: 8 levels at most on black */

/** fine_grain_fill() - Fill @out (FINE_GRAIN_SIZE rows of @stride bytes) with opacities from 0 to
 * FINE_GRAIN_MAX, as many of each, neighbours as different as possible (a fine grain, no clouds),
 * and the same on both sides of an edge, so that copies placed side by side show no seam. False
 * when the memory for the work is missing. */
bool fine_grain_fill(uint8_t *out, int stride);

typedef struct {
  int x, y;           /* on the screen */
  int from_x, from_y; /* in the grain */
  int w, h;
} FineGrainPiece;

#define FINE_GRAIN_PIECES_MAX 9

/** fine_grain_pieces() - Cover the rectangle (@x, @y, @w, @h) of the screen, 960 x 544 at most,
 * with pieces of the grain moved by (@move_x, @move_y). Returns how many. */
int fine_grain_pieces(int x, int y, int w, int h, uint32_t move_x, uint32_t move_y,
                      FineGrainPiece out[FINE_GRAIN_PIECES_MAX]);
