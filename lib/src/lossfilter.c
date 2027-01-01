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

/* What may be said of the tick just written at `at`, its second being this tick and the four before. */
static uint64_t room_in_second(const ChiakiLossFilter *filter, uint32_t at)
{
	uint64_t total = 0, said = 0;
	for(uint32_t i = 0; i < CHIAKI_LOSS_FILTER_SECOND_TICKS && i < filter->count; i++)
	{
		total += filter->total[(at + CHIAKI_LOSS_FILTER_TICKS - i) % CHIAKI_LOSS_FILTER_TICKS];
		if(i > 0)
			said += filter->said[i - 1];
	}
	const uint64_t most = total * CHIAKI_LOSS_FILTER_SECOND_PERMILLE / 1000u;
	return most > said ? most - said : 0;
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
	const uint32_t at = filter->pos;
	filter->pos = (filter->pos + 1) % CHIAKI_LOSS_FILTER_TICKS;

	uint64_t say = to_report;
	if(mode == CHIAKI_LOSS_REPORTS_NONE)
		say = 0;
	else if(mode == CHIAKI_LOSS_REPORTS_SUSTAINED && !chiaki_loss_filter_sustained(filter))
		say = 0;
	else if(mode == CHIAKI_LOSS_REPORTS_UNDER_ONE && !chiaki_loss_filter_sustained(filter))
	{
		const uint64_t room = room_in_second(filter, at);
		if(say > room)
			say = room;
	}
	/* said[0] is the last tick. */
	memmove(filter->said + 1, filter->said, sizeof(filter->said) - sizeof(filter->said[0]));
	filter->said[0] = clamp_u32(say);
	return say;
}

CHIAKI_EXPORT const char *chiaki_loss_reports_name(ChiakiLossReports mode)
{
	switch(mode)
	{
		case CHIAKI_LOSS_REPORTS_SUSTAINED:
			return "sustained";
		case CHIAKI_LOSS_REPORTS_NONE:
			return "none";
		case CHIAKI_LOSS_REPORTS_UNDER_ONE:
			return "under_one";
		case CHIAKI_LOSS_REPORTS_ALL:
		default:
			return "all";
	}
}
