// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for the network round trip, vita/include/net_rtt.h (VitaPlay). Run with
// ./tools/native_tests.sh, or:
//   cc -std=c99 -Wall -Wextra -I vita/include test/net_rtt_tests.c vita/src/net_rtt.c \
//      -o /tmp/net_rtt_tests && /tmp/net_rtt_tests

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "net_rtt.h"

#define RING 16

/* catches: samples taken twice, or new ones missed, when the source ring is read once a second. */
static void test_take_only_new_samples(void) {
  NetRtt r;
  net_rtt_reset(&r);
  uint32_t ring[RING] = {0};
  uint32_t out[RING];
  uint32_t skipped = 9;
  assert(net_rtt_take(&r, ring, RING, 0, out, RING, &skipped) == 0);
  assert(skipped == 0);
  ring[0] = 4100;
  ring[1] = 5200;
  assert(net_rtt_take(&r, ring, RING, 2, out, RING, &skipped) == 2);
  assert(out[0] == 4100 && out[1] == 5200);
  assert(net_rtt_take(&r, ring, RING, 2, out, RING, NULL) == 0);
  ring[2] = 3900;
  assert(net_rtt_take(&r, ring, RING, 3, out, RING, NULL) == 1);
  assert(out[0] == 3900);
  assert(r.hist_n == 3 && r.min_us == 3900 && r.max_us == 5200);
}

/* catches: an overrun ring read as if nothing was lost, or the oldest kept sample read wrong. */
static void test_overrun_reports_skipped(void) {
  NetRtt r;
  net_rtt_reset(&r);
  uint32_t ring[RING];
  for (uint32_t n = 0; n < 20; n++)
    ring[n % RING] = 1000 + n; /* sample n */
  uint32_t out[RING];
  uint32_t skipped = 0;
  assert(net_rtt_take(&r, ring, RING, 20, out, RING, &skipped) == RING);
  assert(skipped == 4);
  assert(out[0] == 1004 && out[RING - 1] == 1019);
}

/* catches: a reconnect (the core's count starts again at 0) leaving the take stuck until the new
 * count passes the old one. */
static void test_source_restart(void) {
  NetRtt r;
  net_rtt_reset(&r);
  uint32_t ring[RING] = {0};
  for (uint32_t n = 0; n < 10; n++)
    ring[n] = 6000;
  assert(net_rtt_take(&r, ring, RING, 10, NULL, 0, NULL) == 10);
  ring[0] = 30000;
  assert(net_rtt_take(&r, ring, RING, 1, NULL, 0, NULL) == 1);
  assert(r.max_us == 30000);
}

/* catches: a wrong median of the recent samples (the stats panel value), with fewer than
 * NET_RTT_RECENT samples, an even count, and after the recent ring wrapped. */
static void test_recent_median(void) {
  NetRtt r;
  net_rtt_reset(&r);
  assert(net_rtt_recent_median_us(&r) == 0);
  uint32_t ring[RING] = {9000, 3000, 5000, 4000};
  net_rtt_take(&r, ring, RING, 3, NULL, 0, NULL);
  assert(net_rtt_recent_median_us(&r) == 5000);
  net_rtt_take(&r, ring, RING, 4, NULL, 0, NULL);
  assert(net_rtt_recent_median_us(&r) == 4500);
  /* Twelve more samples of 2 ms: only the last NET_RTT_RECENT count. */
  uint32_t ring2[RING];
  for (int i = 0; i < RING; i++)
    ring2[i] = 2000;
  NetRtt r2 = r;
  r2.seen = 0;
  net_rtt_take(&r2, ring2, RING, 12, NULL, 0, NULL);
  assert(net_rtt_recent_median_us(&r2) == 2000);
}

/* catches: stream percentiles off by a bucket, rounding not to the nearest ms, or very long
 * round trips lost instead of landing in the last bucket. */
static void test_percentiles(void) {
  NetRtt r;
  net_rtt_reset(&r);
  assert(net_rtt_percentile_ms(&r, 50) == 0);
  uint32_t ring[RING];
  /* 3.4, 3.6, 4, 5, 5, 6, 7, 8, 40 ms and one of 900 ms */
  const uint32_t v[] = {3400, 3600, 4000, 5000, 5000, 6000, 7000, 8000, 40000, 900000};
  for (int i = 0; i < 10; i++)
    ring[i] = v[i];
  net_rtt_take(&r, ring, RING, 10, NULL, 0, NULL);
  assert(net_rtt_percentile_ms(&r, 1) == 3);
  assert(net_rtt_percentile_ms(&r, 20) == 4);
  assert(net_rtt_percentile_ms(&r, 50) == 5);
  assert(net_rtt_percentile_ms(&r, 90) == 40);
  assert(net_rtt_percentile_ms(&r, 100) == NET_RTT_HIST_BUCKETS - 1);
  assert(r.max_us == 900000);
}

int main(void) {
  test_take_only_new_samples();
  test_overrun_reports_skipped();
  test_source_restart();
  test_recent_median();
  test_percentiles();
  printf("net_rtt_tests: all passed\n");
  return 0;
}
