// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* Which pictures of the stream repeat the one before (see repeat_detect.h). Pure code. */

#include "repeat_detect.h"

#include <string.h>

/* A repeat weighs less than half of the picture it repeats. */
#define SMALLER 2u
#define SCORE_UP 2
#define SCORE_SURE 8
#define SCORE_MAX 16

void repeat_detect_reset(RepeatDetect *d) {
  memset(d, 0, sizeof(*d));
}

bool repeat_detect_feed(RepeatDetect *d, uint32_t seq, uint32_t size) {
  /* A number was skipped: which side repeats is still told by the parity, the sizes are not. */
  if (seq != d->last_seq + 1)
    d->last[0] = d->last[1] = 0;
  d->last_seq = seq;
  const int side = (int)(seq & 1u);
  const uint32_t one = d->last[0], two = d->last[1];
  bool repeat = false;
  if (one != 0 && two != 0) {
    const bool small = size * SMALLER < one;
    if (small && two * SMALLER < one) {
      d->score[side] += SCORE_UP;
      if (d->score[side] > SCORE_MAX)
        d->score[side] = SCORE_MAX;
    } else if (!small && d->score[side] > 0) {
      d->score[side]--;
    }
    repeat = small && d->score[side] >= SCORE_SURE && d->score[side] > d->score[!side];
  }
  d->last[1] = one;
  d->last[0] = size;
  return repeat;
}
