// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* How far behind the console the stream arrives (see late_link.h). Pure code. */

#include "late_link.h"

#include <string.h>

void late_link_reset(LateLink *l) {
  memset(l, 0, sizeof(*l));
}

/* A step of more numbers than this in one second, either way, is not the network: the console began
 * to count again (a soft restart keeps the session and starts its streams from zero). One picture
 * that came again is a few numbers back at most. */
#define NEW_COUNT_STEP 6000u
#define BACK_MAX 600u

static bool counts_again(const LateLinkTrack *t, bool has, uint16_t number) {
  if (!has || !t->started)
    return false;
  const uint16_t step = (uint16_t)(number - t->last);
  return step > NEW_COUNT_STEP && step < 0x10000u - BACK_MAX;
}

/* One second of one track; @block_ns is how long a picture or a block of sound lasts. */
static bool track_second(LateLinkTrack *t, bool has, uint16_t number, uint64_t block_ns,
                         uint64_t now_us) {
  if (!has || block_ns == 0)
    return false;
  bool moved = true;
  if (!t->started) {
    t->started = true;
  } else {
    /* The numbers wrap at 65 536, eleven minutes of sound: a second never brings half of that, and
     * one that came again is not a step back. */
    const uint16_t step = (uint16_t)(number - t->last);
    if (step >= 0x8000u)
      number = t->last;
    else
      t->count += step;
    moved = step > 0 && step < 0x8000u;
  }
  t->last = number;
  const int64_t behind = (int64_t)now_us - (int64_t)((uint64_t)t->count * block_ns / 1000u);
  t->behind_us[t->seconds % LATE_LINK_WINDOW] = behind;
  t->seconds++;
  const uint32_t known = t->seconds < LATE_LINK_WINDOW ? t->seconds : LATE_LINK_WINDOW;
  int64_t quickest = behind;
  for (uint32_t i = 0; i < known; i++)
    if (t->behind_us[i] < quickest)
      quickest = t->behind_us[i];
  const int64_t late_ms = (behind - quickest) / 1000;
  t->late_ms = late_ms > UINT32_MAX ? UINT32_MAX : (uint32_t)late_ms;
  return moved;
}

uint32_t late_link_second(LateLink *l, const LateLinkSample *s) {
  if (counts_again(&l->picture, s->has_picture, s->picture) ||
      counts_again(&l->sound, s->has_sound, s->sound)) {
    const uint64_t trouble_us = l->trouble_us;
    late_link_reset(l);
    l->trouble_us = trouble_us;
  }
  /* 59.94 pictures a second, or 29.97: 1001 / 60000 s each. */
  const uint64_t picture_ns = s->fps ? 1001000000ull / s->fps : 0;
  bool moved = track_second(&l->picture, s->has_picture, s->picture, picture_ns, s->now_us);
  moved |=
      track_second(&l->sound, s->has_sound, s->sound, (uint64_t)s->sound_us * 1000u, s->now_us);
  l->moved = moved;
  l->seconds++;
  l->late_ms = 0;
  if (l->picture.started && l->sound.started && l->seconds > LATE_LINK_SETTLE_SECONDS)
    l->late_ms = l->picture.late_ms < l->sound.late_ms ? l->picture.late_ms : l->sound.late_ms;
  l->act_seconds = l->late_ms >= LATE_LINK_ACT_MS ? l->act_seconds + 1 : 0;
  if (l->late_ms >= LATE_LINK_TROUBLE_MS)
    l->trouble_us = s->now_us;
  return l->late_ms;
}

bool late_link_should_act(const LateLink *l) {
  return l->act_seconds >= LATE_LINK_ACT_SECONDS && l->moved;
}

bool late_link_in_trouble(const LateLink *l, uint64_t now_us, uint64_t within_us) {
  return l->trouble_us != 0 && now_us - l->trouble_us <= within_us;
}
