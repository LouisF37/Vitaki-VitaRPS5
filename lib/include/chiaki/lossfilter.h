// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/*
 * VitaPlay: which losses the congestion reports pass on to the console
 * (docs/design/streaming.md, section 14.1).
 *
 * Hardware tests of 21 and 22/12/2026 showed that the console's bitrate ratchet is driven by
 * the losses we report together with its own (false) delay reading: with both removed the
 * target held for 13 minutes through 0.23 % real loss, with both present it fell within two
 * minutes. "Sustained only" keeps the console informed of a real saturation while hiding the
 * short Wi-Fi accidents: a tick's loss is passed on only while the packet loss over the last
 * 10 s (50 ticks of 200 ms) is above 5 %.
 *
 * Pure: no clock, no thread, host-tested in test/loss_filter_tests.c.
 */

#ifndef CHIAKI_LOSSFILTER_H
#define CHIAKI_LOSSFILTER_H

#include "common.h"

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** What the congestion reports say about losses. The values are the config's and the session's. */
typedef enum
{
	CHIAKI_LOSS_REPORTS_ALL = 0,       ///< every loss, as before (default)
	CHIAKI_LOSS_REPORTS_SUSTAINED = 1, ///< only while the 10 s loss is above the threshold
	CHIAKI_LOSS_REPORTS_NONE = 2,      ///< never any loss (diagnostic)
	CHIAKI_LOSS_REPORTS_UNDER_ONE = 3, ///< 0.1.38: every loss, but under 1 % of any second
	CHIAKI_LOSS_REPORTS_COUNT
} ChiakiLossReports;

#define CHIAKI_LOSS_FILTER_TICKS 50          ///< 10 s of 200 ms ticks
#define CHIAKI_LOSS_FILTER_PERMILLE 50       ///< 5 %: above it the loss is passed on
/* 0.1.38, "Under 1 %". In 51 session logs of 14/12/2026 to 1/1/2027, 19 of the 21 times the console's
 * bitrate left its start value, 1 % or more of a second's packets had just been reported lost; in the
 * 35 000 other seconds there never were 2 %. So no more than this is said of a second (5 ticks): it
 * stays under 1 % while the pictures of a game go from simple to double and back. */
#define CHIAKI_LOSS_FILTER_SECOND_TICKS 5
#define CHIAKI_LOSS_FILTER_SECOND_PERMILLE 5

typedef struct chiaki_loss_filter_t
{
	uint32_t total[CHIAKI_LOSS_FILTER_TICKS]; ///< packets the console sent, per tick
	uint32_t lost[CHIAKI_LOSS_FILTER_TICKS];  ///< of which lost (repaired by FEC or not)
	uint32_t said[CHIAKI_LOSS_FILTER_SECOND_TICKS]; ///< lost packets reported, in the last ticks
	uint32_t pos;                             ///< next slot to write
	uint32_t count;                           ///< filled slots, up to CHIAKI_LOSS_FILTER_TICKS
	uint64_t sum_total;
	uint64_t sum_lost;
} ChiakiLossFilter;

CHIAKI_EXPORT void chiaki_loss_filter_init(ChiakiLossFilter *filter);

/**
 * Add one tick and say what to report for it.
 *
 * @param received  units the tick's report counts as received (repaired ones included)
 * @param lost      units lost and not repaired
 * @param recovered units lost and repaired by FEC
 * @param to_report the lost count the report would carry without this filter
 * @return the lost count to send: @p to_report under ALL, or under SUSTAINED while the window is
 *         above the threshold; under UNDER_ONE the same while it is above, else what keeps the
 *         second under CHIAKI_LOSS_FILTER_SECOND_PERMILLE; 0 otherwise. The window is fed under every mode.
 */
CHIAKI_EXPORT uint64_t chiaki_loss_filter_tick(ChiakiLossFilter *filter, ChiakiLossReports mode,
	uint64_t received, uint64_t lost, uint64_t recovered, uint64_t to_report);

/** True while the loss over the window is above CHIAKI_LOSS_FILTER_PERMILLE. */
CHIAKI_EXPORT bool chiaki_loss_filter_sustained(const ChiakiLossFilter *filter);

/** Loss over the window in tenths of a percent (0 to 1000), for the log. */
CHIAKI_EXPORT uint32_t chiaki_loss_filter_permille(const ChiakiLossFilter *filter);

/** "all", "sustained" or "none". */
CHIAKI_EXPORT const char *chiaki_loss_reports_name(ChiakiLossReports mode);

#ifdef __cplusplus
}
#endif

#endif // CHIAKI_LOSSFILTER_H
