// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_CONGESTIONCONTROL_H
#define CHIAKI_CONGESTIONCONTROL_H

#include "takion.h"
#include "thread.h"
#include "packetstats.h"
#include "lossfilter.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct chiaki_congestion_control_t
{
	ChiakiTakion *takion;
	ChiakiPacketStats *stats;
	ChiakiLog *log;
	ChiakiThread thread;
	ChiakiBoolPredCond stop_cond;

	// 1Hz CONGESTION/LOSS aggregate log accumulators (see congestioncontrol.c).
	// Instance-scoped (not thread-func statics) so concurrent sessions -- each
	// with their own ChiakiCongestionControl and dedicated thread -- don't share
	// accumulator state.
	uint64_t log_accum_received;
	uint64_t log_accum_raw_lost;
	uint64_t log_accum_recovered;
	uint64_t log_accum_reported_lost_precap; // post-FEC-discount, pre-10%-cap
	uint64_t log_accum_reported_lost;        // what was actually sent to the console
	unsigned int log_accum_ticks;

	// VitaPlay patch 17: packets received and lost (raw, before the FEC discount
	// and the cap) since chiaki_congestion_control_start(), for the automatic
	// relaunch's loss check. Written by the control thread only; the Vita UI
	// thread reads them once a second and works with differences, so a 32-bit
	// wrap is harmless and each read is a single aligned word.
	volatile uint32_t total_received;
	volatile uint32_t total_lost;

	// VitaPlay (docs/design/streaming.md section 14.1): which losses the reports pass on, a
	// ChiakiLossReports value. Set by the stream connection before start (NULL = all); the value
	// behind it is ChiakiSession.loss_reports, changed live by the app.
	const volatile int *loss_reports;
	ChiakiLossFilter loss_filter; // 10 s loss window for "Sustained only"

	// 1 Hz probes next to the CONGESTION/LOSS line: losses the reports left out, and the
	// longest gap between two sends (the PS5 reads the report rate too).
	uint64_t log_accum_hidden;
	uint64_t last_send_ms;
	uint64_t forgive_until_ms; // VitaPlay 0.1.35: after a pause of the app, no loss is reported until then
	uint64_t log_max_gap_ms;
	// Losses left out since start, for the session log (same 32-bit rules as total_lost).
	volatile uint32_t total_hidden;
} ChiakiCongestionControl;

CHIAKI_EXPORT ChiakiErrorCode chiaki_congestion_control_start(ChiakiCongestionControl *control, ChiakiTakion *takion, ChiakiPacketStats *stats, ChiakiLog *log);

/**
 * Stop control and join the thread
 */
CHIAKI_EXPORT ChiakiErrorCode chiaki_congestion_control_stop(ChiakiCongestionControl *control);

#ifdef __cplusplus
}
#endif

#endif // CHIAKI_CONGESTIONCONTROL_H
