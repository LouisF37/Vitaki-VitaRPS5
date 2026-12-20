/**
 * @file net_rtt.c
 * @brief VitaPlay: the network round trip from the core's ack timings (see net_rtt.h)
 */

#include "net_rtt.h"

#include <string.h>

#define US_PER_MS 1000u

void net_rtt_reset(NetRtt *rtt) {
  memset(rtt, 0, sizeof(*rtt));
}

static void add_sample(NetRtt *rtt, uint32_t us) {
  rtt->recent_us[rtt->recent_n % NET_RTT_RECENT] = us;
  rtt->recent_n++;
  uint32_t ms = (us + US_PER_MS / 2) / US_PER_MS;
  if (ms >= NET_RTT_HIST_BUCKETS)
    ms = NET_RTT_HIST_BUCKETS - 1;
  if (rtt->hist[ms] < UINT16_MAX)
    rtt->hist[ms]++;
  if (rtt->hist_n == 0 || us < rtt->min_us)
    rtt->min_us = us;
  if (us > rtt->max_us)
    rtt->max_us = us;
  rtt->hist_n++;
}

uint32_t net_rtt_take(NetRtt *rtt, const uint32_t *ring_us, uint32_t ring_len, uint32_t count,
                      uint32_t *out, uint32_t out_cap, uint32_t *skipped) {
  if (skipped)
    *skipped = 0;
  if (!ring_us || ring_len == 0)
    return 0;
  if (count < rtt->seen)
    rtt->seen = 0; /* the source started again */
  uint32_t fresh = count - rtt->seen;
  if (fresh > ring_len) {
    if (skipped)
      *skipped = fresh - ring_len;
    fresh = ring_len;
  }
  for (uint32_t i = 0; i < fresh; i++) {
    uint32_t us = ring_us[(count - fresh + i) % ring_len];
    add_sample(rtt, us);
    if (out && i < out_cap)
      out[i] = us;
  }
  rtt->seen = count;
  return fresh;
}

uint32_t net_rtt_recent_median_us(const NetRtt *rtt) {
  uint32_t n = rtt->recent_n < NET_RTT_RECENT ? rtt->recent_n : NET_RTT_RECENT;
  if (n == 0)
    return 0;
  uint32_t sorted[NET_RTT_RECENT];
  memcpy(sorted, rtt->recent_us, sizeof(sorted));
  /* With fewer than NET_RTT_RECENT samples, the filled slots are 0..n-1. */
  for (uint32_t i = 1; i < n; i++) {
    uint32_t v = sorted[i];
    uint32_t j = i;
    while (j > 0 && sorted[j - 1] > v) {
      sorted[j] = sorted[j - 1];
      j--;
    }
    sorted[j] = v;
  }
  if (n % 2)
    return sorted[n / 2];
  return (sorted[n / 2 - 1] + sorted[n / 2]) / 2;
}

uint32_t net_rtt_percentile_ms(const NetRtt *rtt, uint32_t percentile) {
  if (rtt->hist_n == 0)
    return 0;
  if (percentile == 0)
    percentile = 1;
  if (percentile > 100)
    percentile = 100;
  /* The smallest bucket that holds at least percentile% of the samples. */
  uint64_t need = ((uint64_t)rtt->hist_n * percentile + 99) / 100;
  uint64_t seen = 0;
  for (uint32_t b = 0; b < NET_RTT_HIST_BUCKETS; b++) {
    seen += rtt->hist[b];
    if (seen >= need)
      return b;
  }
  return NET_RTT_HIST_BUCKETS - 1;
}
