// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <chiaki/congestioncontrol.h>
#include <chiaki/time.h>

#define CONGESTION_CONTROL_INTERVAL_MS 200

/* Cap the loss ratio reported to the PS5. The PS5's adaptive bitrate keys on
 * this value; uncapped, pre-FEC burst spikes (e.g. 22/85 = 26%) walk its
 * encoder down from 6000 to ~3418 kbps, collapsing the stream to ~1 Mbps.
 * Clamping at 10% matches chiaki-ng's approach. */
#define CONGESTION_MAX_REPORTED_LOSS 0.10

/* Fraction of FEC-recovered units still reported as lost so the PS5 backs off
 * when FEC is heavily exercised. Integer division gives a natural deadband:
 * light recoverable loss (1-2 units / 200ms) reports 0. */
#define CONGESTION_FEC_RECOVERED_LOSS_DIVISOR 4
#define CONGESTION_LOG_INTERVAL_TICKS 5 /* 5 x 200ms = 1s */

/* VitaPlay 0.1.34 (streaming.md 20.7): this thread runs every 200 ms; so long without running, and
 * the whole app was stopped (the PS button opens the Vita's own screen). What the console sent
 * meanwhile was thrown away here, not lost on the way, and it arrives as one gap in the numbers
 * within the next second and a half: the console is not told, or it lowers its bitrate for good. */
#define CONGESTION_PAUSE_GAP_MS 700
#define CONGESTION_PAUSE_FORGIVE_MS 1500

static void *congestion_control_thread_func(void *user)
{
	ChiakiCongestionControl *control = user;

	ChiakiErrorCode err = chiaki_bool_pred_cond_lock(&control->stop_cond);
	if(err != CHIAKI_ERR_SUCCESS)
		return NULL;

	while(true)
	{
		err = chiaki_bool_pred_cond_timedwait(&control->stop_cond, CONGESTION_CONTROL_INTERVAL_MS);
		if(err != CHIAKI_ERR_TIMEOUT)
			break;

		if(!control->takion || !control->stats || !control->log)
			continue;

		uint64_t received = 0;
		uint64_t lost = 0;
		uint64_t recovered = 0;
		chiaki_packet_stats_get(control->stats, true, &received, &lost, &recovered);

		/* Discount FEC-recovered units into the reported loss (deadbanded by the
		 * divisor) so the PS5 still backs off when FEC is heavily exercised, even
		 * though the recovered units themselves aren't raw loss. */
		uint64_t reported_lost = lost + recovered / CONGESTION_FEC_RECOVERED_LOSS_DIVISOR;

		/* Clamp reported loss ratio to CONGESTION_MAX_REPORTED_LOSS so burst
		 * spikes don't cause the PS5 to over-throttle its encoder. */
		uint64_t raw_reported_lost = reported_lost;
		uint64_t total = received + reported_lost;
		if(total > 0)
		{
			double loss_ratio = (double)reported_lost / (double)total;
			if(loss_ratio > CONGESTION_MAX_REPORTED_LOSS)
			{
				reported_lost = (uint64_t)(((double)received * CONGESTION_MAX_REPORTED_LOSS)
					/ (1.0 - CONGESTION_MAX_REPORTED_LOSS));
			}
		}

		/* VitaPlay (streaming.md 14.1): All passes every loss on, Sustained only only while the
		 * 10 s loss is above 5 %, None never. The CONGESTION/LOSS line keeps what was hidden. */
		int mode = control->loss_reports ? *control->loss_reports : CHIAKI_LOSS_REPORTS_ALL;
		uint64_t capped_lost = reported_lost;
		reported_lost = chiaki_loss_filter_tick(&control->loss_filter, (ChiakiLossReports)mode,
			received, lost, recovered, capped_lost);

		uint64_t now_ms = chiaki_time_now_monotonic_ms();
		if(control->last_send_ms != 0 && now_ms > control->last_send_ms)
		{
			uint64_t gap_ms = now_ms - control->last_send_ms;
			if(gap_ms > control->log_max_gap_ms)
				control->log_max_gap_ms = gap_ms;
			if(gap_ms >= CONGESTION_PAUSE_GAP_MS)
			{
				control->forgive_until_ms = now_ms + CONGESTION_PAUSE_FORGIVE_MS;
				CHIAKI_LOGI(control->log, "CONGESTION/PAUSE the app was stopped for %llu ms: its losses are not reported",
					(unsigned long long)gap_ms);
			}
		}
		control->last_send_ms = now_ms;
		if(now_ms < control->forgive_until_ms)
			reported_lost = 0;
		uint64_t hidden = capped_lost - reported_lost;

		ChiakiTakionCongestionPacket packet = { 0 };
		packet.received = (uint16_t)received;
		packet.lost = (uint16_t)reported_lost;
		if(raw_reported_lost != reported_lost)
			CHIAKI_LOGV(control->log,
				"Sending Congestion Control Packet, received: %u, lost: %u (capped from %u)",
				(unsigned int)packet.received, (unsigned int)packet.lost, (unsigned int)raw_reported_lost);
		else
			CHIAKI_LOGV(control->log, "Sending Congestion Control Packet, received: %u, lost: %u",
				(unsigned int)packet.received, (unsigned int)packet.lost);
		chiaki_takion_send_congestion(control->takion, &packet);

		/* 1Hz aggregate CONGESTION/LOSS log: the per-tick CHIAKI_LOGV above is too
		 * noisy for routine visibility, so accumulate across CONGESTION_LOG_INTERVAL_TICKS
		 * ticks and emit one CHIAKI_LOGD summary per second. Includes the pre-cap
		 * post-FEC-discount value alongside the post-cap value actually sent, so
		 * cap activation (precap != reported) is visible in the aggregate too,
		 * not just in the per-tick CHIAKI_LOGV "(capped from ...)" line. */
		control->log_accum_received += received;
		control->log_accum_raw_lost += lost;
		control->total_received += (uint32_t)received;
		control->total_lost += (uint32_t)lost;
		control->log_accum_recovered += recovered;
		control->log_accum_reported_lost_precap += raw_reported_lost;
		control->log_accum_reported_lost += reported_lost;
		control->log_accum_hidden += hidden;
		control->total_hidden += (uint32_t)hidden;
		control->log_accum_ticks++;
		if(control->log_accum_ticks >= CONGESTION_LOG_INTERVAL_TICKS)
		{
			CHIAKI_LOGD(control->log,
				"CONGESTION/LOSS received=%llu raw_lost=%llu fec_recovered=%llu reported_precap=%llu reported=%llu "
				"hidden=%llu mode=%s win10s_pm=%u max_gap_ms=%llu",
				(unsigned long long)control->log_accum_received,
				(unsigned long long)control->log_accum_raw_lost,
				(unsigned long long)control->log_accum_recovered,
				(unsigned long long)control->log_accum_reported_lost_precap,
				(unsigned long long)control->log_accum_reported_lost,
				(unsigned long long)control->log_accum_hidden,
				chiaki_loss_reports_name((ChiakiLossReports)mode),
				(unsigned int)chiaki_loss_filter_permille(&control->loss_filter),
				(unsigned long long)control->log_max_gap_ms);
			control->log_accum_received = 0;
			control->log_accum_raw_lost = 0;
			control->log_accum_recovered = 0;
			control->log_accum_reported_lost_precap = 0;
			control->log_accum_reported_lost = 0;
			control->log_accum_hidden = 0;
			control->log_max_gap_ms = 0;
			control->log_accum_ticks = 0;
		}
	}

	chiaki_bool_pred_cond_unlock(&control->stop_cond);
	return NULL;
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_congestion_control_start(ChiakiCongestionControl *control, ChiakiTakion *takion, ChiakiPacketStats *stats, ChiakiLog *log)
{
	control->takion = takion;
	control->stats = stats;
	control->log = log;

#ifdef VITARPS5_CONGESTION_PARITY_INCLUSIVE_RECEIVED
	CHIAKI_LOGI(log, "CONGESTION/RECEIVED_MODE parity_inclusive=1 (GH #221 A/B: FEC parity units counted toward reported congestion 'received')");
#else
	CHIAKI_LOGI(log, "CONGESTION/RECEIVED_MODE parity_inclusive=0 (GH #221 A/B: source units only, baseline since PR #213)");
#endif

	control->log_accum_received = 0;
	control->log_accum_raw_lost = 0;
	control->log_accum_recovered = 0;
	control->log_accum_reported_lost_precap = 0;
	control->log_accum_reported_lost = 0;
	control->log_accum_ticks = 0;
	control->total_received = 0;
	control->total_lost = 0;
	control->total_hidden = 0;
	control->log_accum_hidden = 0;
	control->last_send_ms = 0;
	control->forgive_until_ms = 0;
	control->log_max_gap_ms = 0;
	chiaki_loss_filter_init(&control->loss_filter);

	ChiakiErrorCode err = chiaki_bool_pred_cond_init(&control->stop_cond);
	if(err != CHIAKI_ERR_SUCCESS)
		return err;

	err = chiaki_thread_create(&control->thread, congestion_control_thread_func, control);
	if(err != CHIAKI_ERR_SUCCESS)
	{
		chiaki_bool_pred_cond_fini(&control->stop_cond);
		return err;
	}

	chiaki_thread_set_name(&control->thread, "Chiaki Congestion Control");

	return CHIAKI_ERR_SUCCESS;
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_congestion_control_stop(ChiakiCongestionControl *control)
{
	ChiakiErrorCode err = chiaki_bool_pred_cond_signal(&control->stop_cond);
	if(err != CHIAKI_ERR_SUCCESS)
		return err;

	err = chiaki_thread_join(&control->thread, NULL);
	if(err != CHIAKI_ERR_SUCCESS)
		return err;
	// FIXME ywnico check what to set thread_id to
	#ifdef __PSVITA__
	control->thread.thread_id = 0;
	#else
	control->thread.thread = 0;
	#endif

	return chiaki_bool_pred_cond_fini(&control->stop_cond);
}
