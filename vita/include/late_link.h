// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/**
 * @file late_link.h
 * @brief How far behind the console the picture and the sound arrive (VitaPlay 0.1.35,
 *        docs/design/streaming.md 20.1)
 *
 * On a weak Wi-Fi the packets are not lost: they wait in the box, up to seven seconds in the log of
 * 30/12/2026, while the stream looks alive. The console numbers its pictures and its sound: what
 * arrives now, compared with when it should have, gives the delay the network added since the
 * quickest moment of the last half minute.
 *
 * The console also skips pictures (a loading screen, a game that is late): then the pictures seem
 * late for good, and the sound does not. Only what both say counts. Pure: no Vita call, tested in
 * test/late_link_tests.c.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/** Seconds of the past the quickest arrival is looked for in. */
#define LATE_LINK_WINDOW 30
/** From this delay, for LATE_LINK_ACT_SECONDS in a row, the stream had better start again lower. */
#define LATE_LINK_ACT_MS 1000
#define LATE_LINK_ACT_SECONDS 2
/** From this delay the link is in trouble: what the alerts say, and why a session may end. */
#define LATE_LINK_TROUBLE_MS 300
/** Seconds of stream before anything is decided: the first ones are not regular. */
#define LATE_LINK_SETTLE_SECONDS 10

/** What was received up to now. */
typedef struct late_link_sample_t {
  uint64_t now_us;
  bool has_picture; /**< at least one picture arrived in this stream */
  uint16_t picture; /**< the number of the last one, as the console counts (wraps) */
  uint32_t fps;     /**< pictures a second asked for */
  bool has_sound;
  uint16_t sound;    /**< the number of the last block of sound (wraps) */
  uint32_t sound_us; /**< how long a block lasts */
} LateLinkSample;

/** One numbered stream, pictures or sound. */
typedef struct late_link_track_t {
  bool started;
  uint16_t last;
  int64_t count;                       /**< blocks since the first one */
  int64_t behind_us[LATE_LINK_WINDOW]; /**< now minus the time they last, one value a second */
  uint32_t seconds;
  uint32_t late_ms;
} LateLinkTrack;

typedef struct late_link_t {
  LateLinkTrack picture;
  LateLinkTrack sound;
  uint32_t seconds;     /**< of this stream */
  uint32_t late_ms;     /**< what both say, 0 while one is unknown */
  uint32_t act_seconds; /**< seconds in a row at LATE_LINK_ACT_MS or more */
  uint64_t trouble_us;  /**< last second at LATE_LINK_TROUBLE_MS or more, 0 never */
  bool moved;           /**< something arrived during the last second */
} LateLink;

/** late_link_reset() - A new stream, or the end of a pause of the app: forget what was measured. */
void late_link_reset(LateLink *l);

/** late_link_second() - Once a second. Returns late_ms. */
uint32_t late_link_second(LateLink *l, const LateLinkSample *s);

/** late_link_should_act() - The stream has been too late for long enough, and still arrives. */
bool late_link_should_act(const LateLink *l);

/** late_link_in_trouble() - The link was late during the last @within_us. */
bool late_link_in_trouble(const LateLink *l, uint64_t now_us, uint64_t within_us);
