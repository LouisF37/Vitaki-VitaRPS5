// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <chiaki/lossfilter.h>

#include <string.h>

CHIAKI_EXPORT void chiaki_loss_filter_init(ChiakiLossFilter *filter)
{
	memset(filter, 0, sizeof(*filter));
}

static uint32_t clamp_u32(uint64_t v)
{
	return v > 0xFFFFFFFFull ? 0xFFFFFFFFu : (uint32_t)v;
}

CHIAKI_EXPORT uint32_t chiaki_loss_filter_permille(const ChiakiLossFilter *filter)
{
	if(filter->sum_total == 0)
		return 0;
	uint64_t pm = filter->sum_lost * 1000u / filter->sum_total;
	return pm > 1000u ? 1000u : (uint32_t)pm;
}

CHIAKI_EXPORT bool chiaki_loss_filter_sustained(const ChiakiLossFilter *filter)
{
	/* Strictly above: exactly 5 % over 10 s stays hidden. */
	return filter->sum_total > 0 && filter->sum_lost * 1000u > filter->sum_total * CHIAKI_LOSS_FILTER_PERMILLE;
}

CHIAKI_EXPORT uint64_t chiaki_loss_filter_tick(ChiakiLossFilter *filter, ChiakiLossReports mode,
	uint64_t received, uint64_t lost, uint64_t recovered, uint64_t to_report)
{
	/* `received` already counts the repaired units (frameprocessor.c), so the packets the console
	 * sent are received + lost, and the ones the network lost are lost + recovered. */
	uint32_t total = clamp_u32(received + lost);
	uint32_t lost_units = clamp_u32(lost + recovered);
	if(lost_units > total)
		lost_units = total;

	if(filter->count == CHIAKI_LOSS_FILTER_TICKS)
	{
		filter->sum_total -= filter->total[filter->pos];
		filter->sum_lost -= filter->lost[filter->pos];
	}
	else
		filter->count++;
	filter->total[filter->pos] = total;
	filter->lost[filter->pos] = lost_units;
	filter->sum_total += total;
	filter->sum_lost += lost_units;
	filter->pos = (filter->pos + 1) % CHIAKI_LOSS_FILTER_TICKS;

	switch(mode)
	{
		case CHIAKI_LOSS_REPORTS_NONE:
			return 0;
		case CHIAKI_LOSS_REPORTS_SUSTAINED:
			return chiaki_loss_filter_sustained(filter) ? to_report : 0;
		case CHIAKI_LOSS_REPORTS_ALL:
		default:
			return to_report;
	}
}

CHIAKI_EXPORT const char *chiaki_loss_reports_name(ChiakiLossReports mode)
{
	switch(mode)
	{
		case CHIAKI_LOSS_REPORTS_SUSTAINED:
			return "sustained";
		case CHIAKI_LOSS_REPORTS_NONE:
			return "none";
		case CHIAKI_LOSS_REPORTS_ALL:
		default:
			return "all";
	}
}
