// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "late_draw.h"

/* The clock and the refresh are read a little apart: this close to its time, the refresh counts as
 * begun. Wrong by this much, the pass only does without a wait it did not need. */
#define EARLY_US 200u
/* After a pause of the app the count starts again. */
#define TOO_OLD_PERIODS 4u
/* What a drawing needs besides its own time: the thread may wake up to 1 ms late, and a swap less
 * than 1 ms before the refresh is not always taken (log of 28/12/2026). */
#define SPARE_US 4600u
#define MARGIN_MIN_US 5000u
#define MARGIN_MAX_US 11000u
#define MARGIN_UNKNOWN_US 7000u
#define COST_MAX_US 12000u
#define COST_SHARE 32

uint64_t late_draw_begun(LateDraw *ld, uint64_t now_us, uint32_t period_us, uint32_t last_call_us) {
  if (ld->next_us == 0 || now_us + EARLY_US < ld->next_us)
    return 0;
  const uint64_t since = now_us > ld->next_us ? now_us - ld->next_us : 0;
  if (since >= (uint64_t)TOO_OLD_PERIODS * period_us)
    return 0;
  const uint64_t begun = ld->next_us + since / period_us * period_us;
  if (now_us + last_call_us >= begun + period_us)
    return 0;
  ld->unwaited++;
  return begun;
}

void late_draw_swapped(LateDraw *ld, uint64_t claim_us, uint64_t swap_us) {
  if (ld->next_us != 0 && swap_us > ld->next_us)
    ld->missed++;
  if (swap_us <= claim_us)
    return;
  uint64_t cost = swap_us - claim_us;
  if (cost > COST_MAX_US)
    cost = COST_MAX_US;
  if (ld->cost_us == 0)
    ld->cost_us = (uint32_t)cost;
  else
    ld->cost_us =
        (uint32_t)((int32_t)ld->cost_us + ((int32_t)cost - (int32_t)ld->cost_us) / COST_SHARE);
}

uint32_t late_draw_auto_margin_us(const LateDraw *ld) {
  if (ld->cost_us == 0)
    return MARGIN_UNKNOWN_US;
  const uint32_t margin = ld->cost_us + SPARE_US;
  if (margin < MARGIN_MIN_US)
    return MARGIN_MIN_US;
  return margin > MARGIN_MAX_US ? MARGIN_MAX_US : margin;
}

/* The drawing's own time, and enough for the swap to be taken. */
#define WHOLE_SPARE_US 1500u
#define WHOLE_UNKNOWN_US 11000u

uint32_t late_draw_whole_last_call_us(const LateDraw *ld) {
  return (ld->cost_us == 0 ? WHOLE_UNKNOWN_US : ld->cost_us) + WHOLE_SPARE_US;
}
