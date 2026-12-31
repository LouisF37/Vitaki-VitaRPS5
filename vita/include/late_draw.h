/**
 * @file late_draw.h
 * @brief The timing of Smooth late draw (VitaPlay 0.1.33; pure, host-tested)
 *
 * Each pass of the UI thread belongs to one refresh of the screen: it waits for the refresh to
 * begin, does the work of the stream (once a second, 3 ms of measurements), then claims a picture
 * a margin before the next refresh and draws it. Until 0.1.33 the work came after the drawing and
 * could finish once the next refresh had begun: the pass then waited for the one after, and a whole
 * refresh showed nothing new, once a second at 333 / 111 MHz (docs/design/streaming.md 19.1).
 */
#pragma once

#include <stdint.h>

typedef struct {
  uint64_t next_us;  /* the refresh the last pass drew for, 0 before the first pass */
  uint32_t cost_us;  /* what a drawing takes, from the claim to the swap, smoothed; 0 unknown */
  uint32_t missed;   /* swaps that came after the refresh they were meant for */
  uint32_t unwaited; /* passes that began in a refresh already under way */
} LateDraw;

/** late_draw_begun() - When the refresh the last pass drew for has begun already, and enough of it
 * is left to draw (@last_call_us before its end), when it began; else 0: wait for the next one.
 * Counts it. */
uint64_t late_draw_begun(LateDraw *ld, uint64_t now_us, uint32_t period_us, uint32_t last_call_us);

/** late_draw_swapped() - A drawing claimed at @claim_us was handed to the screen at @swap_us. */
void late_draw_swapped(LateDraw *ld, uint64_t claim_us, uint64_t swap_us);

/** late_draw_auto_margin_us() - The margin that suits the drawings measured: 7 ms at 444 / 222 MHz,
 * 9 at 333 / 111. 7 ms while nothing is measured. */
uint32_t late_draw_auto_margin_us(const LateDraw *ld);

/** late_draw_whole_last_call_us() - For drawings too long for any margin (the stream menu with its
 * edges smoothed: 11 ms at 111 MHz). They begin with the refresh, whichever picture is there; this
 * is how long before the next refresh the last one may begin. A picture that comes later waits for
 * the next pass, so each is shown one refresh after the other instead of two and none in turn. */
uint32_t late_draw_whole_last_call_us(const LateDraw *ld);
