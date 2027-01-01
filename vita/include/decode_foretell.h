// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/**
 * @file decode_foretell.h
 * @brief When to ask the decoder for the picture just fed (VitaPlay 0.1.37, streaming.md 22.2)
 *
 * The two-step decoder is asked again and again until the picture is there, nine times at 333 MHz:
 * each question costs a wake-up. But the time a picture takes is a constant and a little for each
 * kilobyte, and both move slowly. So the first question is asked when the picture is about to be
 * there, and the others follow as usual.
 *
 * 0.1.38: a picture that is there at the first question says nothing of when it was ready, only
 * that the question came too late. 0.1.37 took that moment for the decoder's own time, and the Vita
 * wakes up about half a millisecond after the time asked for: each question came later than the one
 * before, up to 8 ms. So the wait is now steered by the answer alone: nothing there, a little later
 * next time; there at once, earlier by twice as much. It settles where one picture in three is
 * there at the first question, whatever the lateness of the wake-ups; the next questions follow
 * closely.
 *
 * Pure: no Vita call, tested in test/decode_foretell_tests.c. One thread.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/** After a foretold question that found nothing: the wait before each of the next ones, and how
 * many come so close before asking as usual. */
#define DECODE_FORETELL_NEXT_US 100u
#define DECODE_FORETELL_NEXT_TIMES 4u

typedef struct decode_foretell_t {
  int32_t rest_us; /**< the wait before the first question, less the share of the picture's size */
  uint32_t count;  /**< pictures seen since the start */
} DecodeForetell;

/** decode_foretell_reset() - All zeroes is a valid start too. */
void decode_foretell_reset(DecodeForetell *f);

/** decode_foretell_first_us() - How long after the feed to ask first for a picture of @bytes; 0:
 * not known yet, ask as usual. */
uint32_t decode_foretell_first_us(const DecodeForetell *f, uint32_t bytes);

/** decode_foretell_note() - The picture of @bytes was found. @foretold: its first question waited
 * for decode_foretell_first_us(). @empty_us: how long after the feed the last question that found
 * nothing was answered, 0 when the picture was there at the first one. */
void decode_foretell_note(DecodeForetell *f, uint32_t bytes, bool foretold, uint32_t empty_us);
