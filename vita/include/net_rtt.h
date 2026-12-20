/**
 * @file net_rtt.h
 * @brief VitaPlay: the network round trip, from the core's ack timings (ChiakiTakionAckRtt)
 *
 * Pure: plain numbers in and out, no SDK or core dependency, tested natively
 * (test/net_rtt_tests.c). The UI thread feeds it once a second with a copy of the send buffer's
 * sample ring; it keeps the last NET_RTT_RECENT samples for the stats panel (their median) and a
 * 1 ms histogram of the whole stream for the stream-end record.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

/** Samples the stats panel's median covers (about 9 s with one heartbeat a second). */
#define NET_RTT_RECENT 9
/** Histogram buckets, 1 ms each; the last one also holds every longer round trip. */
#define NET_RTT_HIST_BUCKETS 256

typedef struct {
  uint32_t seen; /* samples of the source already taken */
  uint32_t recent_us[NET_RTT_RECENT];
  uint32_t recent_n; /* samples taken in all; slot recent_n % NET_RTT_RECENT */
  uint16_t hist[NET_RTT_HIST_BUCKETS];
  uint32_t hist_n;
  uint32_t min_us;
  uint32_t max_us;
} NetRtt;

/** net_rtt_reset() - Forget everything (a new stream). */
void net_rtt_reset(NetRtt *rtt);

/**
 * net_rtt_take() - Take the samples a source ring gained since the last call.
 * @ring_us, @ring_len: the source ring; sample n is at ring_us[n % ring_len].
 * @count: samples the source has produced in all. A count lower than the one seen before means
 *         the source started again (a reconnect): everything in it is new.
 * @out, @out_cap: optional; receives the new samples, oldest first (at most @out_cap).
 * @skipped: optional; receives how many new samples were overwritten in the ring before this call
 *           saw them (more than @ring_len in one interval).
 * Returns how many new samples were taken (at most @ring_len).
 */
uint32_t net_rtt_take(NetRtt *rtt, const uint32_t *ring_us, uint32_t ring_len, uint32_t count,
                      uint32_t *out, uint32_t out_cap, uint32_t *skipped);

/** net_rtt_recent_median_us() - Median of the last NET_RTT_RECENT samples, 0 with none. */
uint32_t net_rtt_recent_median_us(const NetRtt *rtt);

/**
 * net_rtt_percentile_ms() - @percentile (1 to 100) of every sample of the stream, in whole
 * milliseconds (each sample rounded to the nearest ms); 0 with no sample.
 */
uint32_t net_rtt_percentile_ms(const NetRtt *rtt, uint32_t percentile);
