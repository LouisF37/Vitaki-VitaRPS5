// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/**
 * @file stream_watch.h
 * @brief Two looks at a running stream, once a second (VitaPlay 0.1.37)
 *
 * No picture any more: the stream goes on and nothing changes on the screen; a new connection
 * brings it back (docs/design/streaming.md 22.7). Too many pictures: a PS5 asked for its fast
 * sending should still make 60 a second; more than the decoder follows and the trial ends (22.4).
 * Pure: tested in test/stream_watch_tests.c.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/** Seconds without a picture while the rest (the sound) still arrives. */
#define PICTURE_WATCH_SECONDS 5
/** Seconds with nothing at all: the link may only be cut, and come back by itself. */
#define PICTURE_WATCH_SILENT_SECONDS 10
/** Between two reconnections, kept across streams. */
#define PICTURE_WATCH_GAP_US (60ull * 1000000ull)

typedef struct picture_watch_t {
  uint32_t pictures; /**< the count of the last second */
  uint32_t packets;
  uint32_t still; /**< seconds in a row without a picture */
  uint32_t quiet; /**< of these, without a packet either */
  bool begun;     /**< this stream has shown a picture */
  bool fired_before;
  uint64_t last_fire_us;
} PictureWatch;

/** picture_watch_begin() - A new stream. */
void picture_watch_begin(PictureWatch *w, uint32_t pictures, uint32_t packets);

/** picture_watch_resume() - The end of a pause of the app: the seconds are counted from here, and a
 * picture that does not come back is seen. */
void picture_watch_resume(PictureWatch *w);

/** picture_watch_second() - @pictures and @packets: received so far, both only grow; @wifi: the
 * Vita is on its Wi-Fi. True: reconnect now. */
bool picture_watch_second(PictureWatch *w, uint32_t pictures, uint32_t packets, bool wifi,
                          uint64_t now_us);

/** More pictures a second than this, that many seconds in a row, is not a game at 60. */
#define TOO_MANY_PICTURES 75
#define TOO_MANY_SECONDS 2

/** too_many_pictures() - @run: the caller's count of such seconds, 0 at first. */
bool too_many_pictures(uint32_t *run, uint32_t pictures_a_second);
