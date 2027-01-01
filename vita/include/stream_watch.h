// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/**
 * @file stream_watch.h
 * @brief Two looks at a running stream, once a second (VitaPlay 0.1.37)
 *
 * No picture any more: the stream goes on and nothing changes on the screen; a new connection
 * brings it back (docs/design/streaming.md 22.7). Too few pictures: a PS5 asked for the stream in
 * another way should still send as many; fewer, and the trial ends (22.4).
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

/** Under three quarters of what was asked, that many seconds in a row. */
#define TOO_FEW_SECONDS 8

/** too_few_pictures() - @run: the caller's count of such seconds, 0 at first. A second with none at
 * all is a stream that has stopped, or a scene the console does not send: it does not count. */
bool too_few_pictures(uint32_t *run, uint32_t pictures_a_second, uint32_t asked);
