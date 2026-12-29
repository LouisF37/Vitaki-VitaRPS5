// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <chiaki/packetstats.h>
#include <chiaki/log.h>

CHIAKI_EXPORT ChiakiErrorCode chiaki_packet_stats_init(ChiakiPacketStats *stats)
{
	stats->gen_received = 0;
	stats->gen_lost = 0;
	stats->gen_recovered = 0;
	stats->resets = 0;
	stats->seq_min = 0;
	stats->seq_max = 0;
	stats->seq_received = 0;
	return chiaki_mutex_init(&stats->mutex, false);
}

CHIAKI_EXPORT void chiaki_packet_stats_fini(ChiakiPacketStats *stats)
{
	chiaki_mutex_fini(&stats->mutex);
}

static void reset_stats(ChiakiPacketStats *stats)
{
	stats->gen_received = 0;
	stats->gen_lost = 0;
	stats->gen_recovered = 0;
	stats->seq_min = stats->seq_max;
	stats->seq_received = 0;
	stats->resets++;
}

CHIAKI_EXPORT void chiaki_packet_stats_reset(ChiakiPacketStats *stats)
{
	chiaki_mutex_lock(&stats->mutex);
	reset_stats(stats);
	chiaki_mutex_unlock(&stats->mutex);
}

CHIAKI_EXPORT void chiaki_packet_stats_push_generation(ChiakiPacketStats *stats, uint64_t received, uint64_t lost, uint64_t recovered)
{
	chiaki_mutex_lock(&stats->mutex);
	stats->gen_received += received;
	stats->gen_lost += lost;
	stats->gen_recovered += recovered;
	chiaki_mutex_unlock(&stats->mutex);
}

CHIAKI_EXPORT uint32_t chiaki_packet_stats_report(ChiakiPacketStats *stats)
{
	chiaki_mutex_lock(&stats->mutex);
	uint32_t report = stats->resets;
	chiaki_mutex_unlock(&stats->mutex);
	return report;
}

CHIAKI_EXPORT bool chiaki_packet_stats_take_back(ChiakiPacketStats *stats, uint32_t report, bool recovered)
{
	bool taken = false;
	chiaki_mutex_lock(&stats->mutex);
	if(report == stats->resets)
	{
		if(recovered && stats->gen_recovered > 0)
		{
			stats->gen_recovered--; // already among the received ones
			taken = true;
		}
		else if(!recovered && stats->gen_lost > 0)
		{
			stats->gen_lost--;
			stats->gen_received++;
			taken = true;
		}
	}
	chiaki_mutex_unlock(&stats->mutex);
	return taken;
}

CHIAKI_EXPORT void chiaki_packet_stats_push_seq(ChiakiPacketStats *stats, ChiakiSeqNum16 seq_num)
{
	chiaki_mutex_lock(&stats->mutex);
	stats->seq_received++;
	if(chiaki_seq_num_16_gt(seq_num, stats->seq_max))
		stats->seq_max = seq_num;
	chiaki_mutex_unlock(&stats->mutex);
}

CHIAKI_EXPORT void chiaki_packet_stats_get(ChiakiPacketStats *stats, bool reset, uint64_t *received, uint64_t *lost, uint64_t *recovered)
{
	if(!stats)
	{
		if(received)
			*received = 0;
		if(lost)
			*lost = 0;
		if(recovered)
			*recovered = 0;
		return;
	}

	chiaki_mutex_lock(&stats->mutex);

	// gen
	*received = stats->gen_received;
	*lost = stats->gen_lost;
	if(recovered)
		*recovered = stats->gen_recovered;

	//CHIAKI_LOGD(NULL, "gen received: %llu, lost: %llu",
	//		(unsigned long long)stats->gen_received,
	//		(unsigned long long)stats->gen_lost);

	// seq
	uint64_t seq_diff = (uint16_t)(stats->seq_max - stats->seq_min); // overflow on purpose if max < min
	uint64_t seq_lost = stats->seq_received >= seq_diff ? 0 : seq_diff - stats->seq_received;
	*received += stats->seq_received;
	*lost += seq_lost;

	//CHIAKI_LOGD(NULL, "seq received: %llu, lost: %llu",
	//		(unsigned long long)stats->seq_received,
	//		(unsigned long long)seq_lost);

	if(reset)
		reset_stats(stats);
	chiaki_mutex_unlock(&stats->mutex);
}
