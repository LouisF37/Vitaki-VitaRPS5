#pragma once

#include <stdbool.h>
#include <stdint.h>

void host_metrics_reset_stream(bool preserve_recovery_state);
void host_metrics_update_latency(void);
/** VitaPlay beta 2: store the stream's summary for Home's "Last session" (stream end). */
void host_metrics_store_last_session(uint32_t duration_s);
/** VitaPlay: the stream's network round trip so far: samples, median and 90th percentile in ms. */
void host_metrics_net_rtt_summary(uint32_t *samples, uint32_t *p50_ms, uint32_t *p90_ms);
