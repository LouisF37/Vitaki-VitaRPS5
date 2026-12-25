// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/*
 * Which pictures of the stream repeat the one before (VitaPlay 0.1.30, docs/design/streaming.md
 * 16.2). The console always sends the frame rate it was asked for: a game that runs at 30 fps in a
 * 60 fps stream is sent as pairs, a new picture then the same one again, which costs the encoder
 * three to ten times fewer bytes. The sizes alone tell it: no pixel is compared.
 *
 * A picture is called a repeat only while the sizes have alternated for a while on its side of the
 * pair, so a 60 fps game, or one small picture after a large one, is left alone. Pure code, tested
 * natively (test/repeat_detect_tests.c). One thread.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct repeat_detect_t {
  uint32_t last[2];  ///< sizes of the last two pictures, the newest first; 0 none
  uint32_t last_seq;
  int score[2];  ///< per parity of the picture's number: how surely that side repeats
} RepeatDetect;

void repeat_detect_reset(RepeatDetect *d);

/** repeat_detect_feed() - The next picture, number @seq, @size bytes: true when it is a repeat. */
bool repeat_detect_feed(RepeatDetect *d, uint32_t seq, uint32_t size);
