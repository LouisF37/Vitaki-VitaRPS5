#pragma once

#include <stdbool.h>

void host_metrics_reset_stream(bool preserve_recovery_state);
void host_metrics_update_latency(void);
/** VitaPlay beta 2: store the stream's summary for Home's "Last session" (stream end). */
void host_metrics_store_last_session(uint32_t duration_s);
