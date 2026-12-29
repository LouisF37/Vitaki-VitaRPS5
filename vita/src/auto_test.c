// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "auto_test.h"

#include <string.h>

/* What counts as a difference: the same settings measured twice in a row in the logs of December
 * differ by less than this. */
#define DELAY_MS 3
#define SHOWN_X10 5
#define UNEVEN_X10 50 /* five seconds in ten minutes, and a quarter of what there was */
#define FREEZES_X10 10

void auto_test_start(AutoTest *t) {
  memset(t, 0, sizeof(*t));
  t->running = true;
  t->settle_s = AUTO_TEST_SETTLE_STREAM_S;
}

bool auto_test_wants_on(const AutoTest *t) {
  return t->running && !auto_test_over(t) && (t->part & 1);
}

void auto_test_stream_started(AutoTest *t) {
  t->settle_s = AUTO_TEST_SETTLE_STREAM_S;
  t->freezes_seen = 0;
  t->acts_seen = 0;
}

/** What a total gained since @seen, which it replaces. */
static uint32_t gained(uint32_t *seen, uint32_t total) {
  const uint32_t more = total > *seen ? total - *seen : 0;
  *seen = total;
  return more;
}

bool auto_test_second(AutoTest *t, const AutoTestSecond *second) {
  if (!t->running || auto_test_over(t))
    return false;
  const uint32_t new_freezes = gained(&t->freezes_seen, second->freezes);
  const uint32_t new_acts = gained(&t->acts_seen, second->acts);
  if (t->settle_s > 0) {
    t->settle_s--;
    return false;
  }
  AutoTestSide *s = &t->side[t->part & 1];
  s->delay_hist[second->delay_ms < AUTO_TEST_DELAY_MAX_MS ? second->delay_ms
                                                          : AUTO_TEST_DELAY_MAX_MS]++;
  s->seconds++;
  s->shown += second->shown;
  s->freezes += new_freezes;
  s->acts += new_acts;
  if (second->target > 0 && second->shown * 12u < second->target * 11u)
    s->uneven++;
  if (++t->part_s < AUTO_TEST_PART_S)
    return false;
  t->part++;
  t->part_s = 0;
  t->settle_s = AUTO_TEST_SETTLE_S;
  return true;
}

int auto_test_minutes_left(const AutoTest *t) {
  if (auto_test_over(t))
    return 0;
  const uint32_t parts = (uint32_t)(AUTO_TEST_PARTS - t->part);
  const uint32_t left =
      parts * AUTO_TEST_PART_S - t->part_s + t->settle_s + (parts - 1u) * AUTO_TEST_SETTLE_S;
  return (int)((left + 59u) / 60u);
}

static int median(const AutoTestSide *s) {
  uint32_t seen = 0;
  for (int i = 0; i <= AUTO_TEST_DELAY_MAX_MS; i++) {
    seen += s->delay_hist[i];
    if (seen * 2 >= s->seconds)
      return i;
  }
  return 0;
}

static AutoTestFigures figures(const AutoTestSide *s) {
  AutoTestFigures f = {0};
  if (s->seconds == 0)
    return f;
  f.minutes = (int)((s->seconds + 30u) / 60u);
  f.delay_ms = median(s);
  f.shown_x10 = (int)((s->shown * 10u + s->seconds / 2u) / s->seconds);
  f.uneven_x10 = (int)((s->uneven * 6000u + s->seconds / 2u) / s->seconds);
  f.freezes_x10 = (int)((s->freezes * 6000u + s->seconds / 2u) / s->seconds);
  f.acts = (int)s->acts;
  return f;
}

/** -1 when @on is lower than @off by at least @by, 1 when it is higher, 0 for no difference. */
static int compare(int off, int on, int by) {
  if (on - off >= by)
    return 1;
  return off - on >= by ? -1 : 0;
}

AutoTestResult auto_test_result(const AutoTest *t, bool changes_rate) {
  AutoTestResult r = {.off = figures(&t->side[0]), .on = figures(&t->side[1])};
  if (t->side[0].seconds < AUTO_TEST_ENOUGH_S || t->side[1].seconds < AUTO_TEST_ENOUGH_S)
    return r;
  if (r.on.acts == 0) {
    r.verdict = AUTO_TEST_IDLE;
    return r;
  }
  bool better = false, worse = false;
  const int delay = compare(r.off.delay_ms, r.on.delay_ms, DELAY_MS);
  better |= delay < 0;
  worse |= delay > 0;
  const int freezes = compare(r.off.freezes_x10, r.on.freezes_x10, FREEZES_X10);
  better |= freezes < 0;
  worse |= freezes > 0;
  if (!changes_rate) {
    const int shown = compare(r.off.shown_x10, r.on.shown_x10, SHOWN_X10);
    better |= shown > 0;
    worse |= shown < 0;
    const int most = r.off.uneven_x10 > r.on.uneven_x10 ? r.off.uneven_x10 : r.on.uneven_x10;
    const int uneven =
        compare(r.off.uneven_x10, r.on.uneven_x10, UNEVEN_X10 > most / 4 ? UNEVEN_X10 : most / 4);
    better |= uneven < 0;
    worse |= uneven > 0;
  }
  r.verdict = better ? (worse ? AUTO_TEST_MIXED : AUTO_TEST_BETTER)
                     : (worse ? AUTO_TEST_WORSE : AUTO_TEST_SAME);
  return r;
}
