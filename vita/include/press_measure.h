/**
 * @file press_measure.h
 * @brief VitaPlay: the "Measure delay" test of the stream menu (pure, host-tested)
 *
 * The press meter (press_meter.h) already turns menu moves on the PS5 into samples: press sent ->
 * first packet of the answer -> picture on screen. This test keeps only the clear ones (one press
 * waiting, stages in order, not sent during the previous move) until it has
 * PRESS_MEASURE_TARGET of them, then gives the medians: the whole delay, the PS5 + network part
 * (press sent to the answer's first packet) and the Vita part (first packet to the screen). No SDK
 * dependency; tested natively (test/press_measure_tests.c). See docs/design/streaming.md 13.2.
 */

#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "press_meter.h"

/** Clear samples a test collects. */
#define PRESS_MEASURE_TARGET 20
/** Fewest clear samples that still give a result when time runs out. */
#define PRESS_MEASURE_MIN 5
/** The test stops after this long (90 s: 20 answers at one press a second, with room to spare). */
#define PRESS_MEASURE_TIMEOUT_US 90000000ULL
/** How long the result stays on screen. */
#define PRESS_MEASURE_SHOW_US 20000000ULL

typedef enum {
  PRESS_MEASURE_IDLE,
  PRESS_MEASURE_RUNNING,
  PRESS_MEASURE_DONE,   /* a result is shown */
  PRESS_MEASURE_FAILED, /* too few clear samples in time */
} PressMeasureState;

typedef struct {
  PressMeasureState state;
  uint64_t start_us;
  uint64_t end_us; /* when the test finished (DONE or FAILED) */
  uint32_t n;      /* clear samples kept */
  uint32_t rejected;
  int32_t total_us[PRESS_MEASURE_TARGET];
  int32_t first_us[PRESS_MEASURE_TARGET];
  int32_t assembled_us[PRESS_MEASURE_TARGET];
  int32_t decoded_us[PRESS_MEASURE_TARGET];
  /* Result, valid in DONE: medians in whole milliseconds (rounded). */
  uint32_t total_ms;
  uint32_t first_ms;   /* PS5 + network */
  uint32_t vita_ms;    /* first packet to screen, in three (VitaPlay 0.1.33): */
  uint32_t receive_ms; /* first packet to the whole picture */
  uint32_t decode_ms;  /* to the decoded picture */
  uint32_t wait_ms;    /* to the screen */
  uint32_t min_ms;
  uint32_t max_ms;
  /* VitaPlay 0.1.38: a press reaches the screen on a refresh, so the median moves by 17 ms at a
   * time. The average of the presses, without the tenth on each side, shows smaller changes. */
  uint32_t mean_ms;
} PressMeasure;

/** press_measure_reset() - Back to IDLE, nothing kept. */
void press_measure_reset(PressMeasure *pm);

/** press_measure_start() - Start a test at @now_us (any earlier result is dropped). */
void press_measure_start(PressMeasure *pm, uint64_t now_us);

/** press_measure_is_clear() - True when @s can be trusted: one press waiting, stages in order,
 * not sent during the previous move, first packet known. */
bool press_measure_is_clear(const PressSample *s);

/**
 * press_measure_add() - Offer one finished sample. Kept when the test is running and the sample
 * is clear, else counted as rejected (while running) or ignored. Returns true when this sample
 * completed the test (the state is then DONE).
 */
bool press_measure_add(PressMeasure *pm, const PressSample *s, uint64_t now_us);

/**
 * press_measure_tick() - Time passing: a running test past PRESS_MEASURE_TIMEOUT_US ends (DONE
 * with at least PRESS_MEASURE_MIN samples, else FAILED); a result older than
 * PRESS_MEASURE_SHOW_US goes back to IDLE. Returns true when the state changed.
 */
bool press_measure_tick(PressMeasure *pm, uint64_t now_us);

/** press_measure_line() - A finished test in one line, "PS5 97, network 49, Vita 51 ms (6 + 11 +
 * 34)", the Vita's share in its three parts: reception, decoder, wait for the screen. @rtt_ms: the
 * network's round trip, 0 when it is not known (then "PS5 and network 146"). */
void press_measure_line(const PressMeasure *pm, uint32_t rtt_ms, char *out, size_t size);
