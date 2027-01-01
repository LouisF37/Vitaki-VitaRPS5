// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* Two looks at a running stream, once a second (see stream_watch.h). */

#include "stream_watch.h"

void picture_watch_begin(PictureWatch *w, uint32_t pictures, uint32_t packets) {
  w->pictures = pictures;
  w->packets = packets;
  w->still = 0;
  w->quiet = 0;
  w->begun = false;
}

void picture_watch_resume(PictureWatch *w) {
  w->still = 0;
  w->quiet = 0;
}

bool picture_watch_second(PictureWatch *w, uint32_t pictures, uint32_t packets, bool wifi,
                          uint64_t now_us) {
  const bool picture = pictures != w->pictures;
  const bool packet = packets != w->packets;
  w->pictures = pictures;
  w->packets = packets;
  if (picture) {
    w->begun = true;
    w->still = 0;
    w->quiet = 0;
    return false;
  }
  if (!w->begun)
    return false;
  if (!wifi) {
    /* A connection would fail: the count starts when the Wi-Fi is back. */
    w->still = 0;
    w->quiet = 0;
    return false;
  }
  w->still++;
  w->quiet = packet ? 0 : w->quiet + 1;
  const uint32_t wanted = w->quiet ? PICTURE_WATCH_SILENT_SECONDS : PICTURE_WATCH_SECONDS;
  if (w->still < wanted)
    return false;
  if (w->fired_before && now_us - w->last_fire_us < PICTURE_WATCH_GAP_US)
    return false;
  w->fired_before = true;
  w->last_fire_us = now_us;
  w->still = 0;
  w->quiet = 0;
  return true;
}

bool too_few_pictures(uint32_t *run, uint32_t pictures_a_second, uint32_t asked) {
  *run = pictures_a_second > 0 && pictures_a_second * 4u < asked * 3u ? *run + 1 : 0;
  return *run >= TOO_FEW_SECONDS;
}
