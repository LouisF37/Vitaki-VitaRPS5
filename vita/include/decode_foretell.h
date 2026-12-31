// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/**
 * @file decode_foretell.h
 * @brief When to ask the decoder for the picture just fed (VitaPlay 0.1.37, streaming.md 22.2)
 *
 * The two-step decoder is asked every half millisecond until the picture is there: 19 times at
 * 333 MHz, about 6 % of a core. But the time it takes is a constant and a little for each kilobyte,
 * and both move slowly. So the first question is asked a little before the fastest of the last
 * sixty pictures would have been there, and the others follow as usual. Tried on the two million
 * pictures of 41 streams, that finds each at the same moment, with 3 to 4 questions.
 *
 * Pure: no Vita call, tested in test/decode_foretell_tests.c. One thread.
 */
#pragma once

#include <stdint.h>

#define DECODE_FORETELL_KEEP 60u

typedef struct decode_foretell_t {
  int32_t rest_us[DECODE_FORETELL_KEEP]; /**< time of each picture, less the share of its size */
  uint32_t count;                        /**< pictures seen since the start */
} DecodeForetell;

/** decode_foretell_reset() - All zeroes is a valid start too. */
void decode_foretell_reset(DecodeForetell *f);

/** decode_foretell_first_us() - How long after the feed to ask first for a picture of @bytes; 0:
 * not known yet, ask as usual. */
uint32_t decode_foretell_first_us(const DecodeForetell *f, uint32_t bytes);

/** decode_foretell_note() - The picture of @bytes was found @seen_us after its feed. */
void decode_foretell_note(DecodeForetell *f, uint32_t bytes, uint32_t seen_us);
