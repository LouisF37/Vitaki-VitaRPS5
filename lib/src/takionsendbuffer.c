// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_UNIT_TEST

#include <chiaki/takionsendbuffer.h>
#include <chiaki/takion.h>
#include <chiaki/time.h>
#include <chiaki/streamconnection.h>

#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#endif

#include <string.h>
#include <assert.h>

#define TAKION_DATA_RESEND_TIMEOUT_MS 200
#define TAKION_DATA_RESEND_TIMEOUT_MIN_MS 50
#define TAKION_DATA_RESEND_WAKEUP_MIN_MS 10
/* VitaPlay 0.1.38 (docs/design/streaming.md 23.1). A packet was given up after 13 tries, about 2.3 s. But
 * the console takes these messages in order: one that never comes holds back all the next ones, the
 * heartbeats among them, and the console ends the session half a minute later. So none is given up while
 * the session lives. Only the oldest ones are sent again, to add little to a link that is already full:
 * 300 to 430 packets a second were sent again in the last seconds of the log of 30/12/2026. */
#define TAKION_DATA_RESEND_WINDOW 8
#define TAKION_DATA_RESEND_LOG_TRIES 13
/* What the console says it has is sent again all the same if its cumulative number has not passed it
 * this long after it last said so. */
#define TAKION_DATA_TOLD_WAIT_MS 1000
/* An ack can come before its packet is in the buffer: it is sent first. */
#define TAKION_ACK_AHEAD_MAX 16

#endif

struct chiaki_takion_send_buffer_packet_t
{
	ChiakiSeqNum32 seq_num;
	uint64_t tries;
	uint64_t last_send_ms; // chiaki_time_now_monotonic_ms()
	uint64_t first_send_us; // VitaPlay: when it was queued after its first send, for ack_rtt
	uint64_t told_ms; // VitaPlay 0.1.38: when the console last said it has it, 0 never
	uint8_t *buf;
	size_t buf_size;
}; // ChiakiTakionSendBufferPacket

#ifndef CHIAKI_UNIT_TEST

static void *takion_send_buffer_thread_func(void *user);

CHIAKI_EXPORT ChiakiErrorCode chiaki_takion_send_buffer_init(ChiakiTakionSendBuffer *send_buffer, ChiakiTakion *takion, size_t size)
{
	send_buffer->takion = takion;
	send_buffer->log = takion ? takion->log : NULL;

	send_buffer->packets = calloc(size, sizeof(ChiakiTakionSendBufferPacket));
	if(!send_buffer->packets)
		return CHIAKI_ERR_MEMORY;
	send_buffer->packets_size = size;
	send_buffer->packets_count = 0;

	send_buffer->should_stop = false;
	send_buffer->pushed = false;
	send_buffer->ack_rtt_lock = 0;
	memset(&send_buffer->ack_rtt, 0, sizeof(send_buffer->ack_rtt));
	send_buffer->resends = 0;
	send_buffer->last_pushed = 0;
	send_buffer->any_pushed = false;
	send_buffer->acks_with_blocks = 0;
	send_buffer->acks_refused = 0;
	send_buffer->told = 0;
	send_buffer->long_missing = 0;

	ChiakiErrorCode err = chiaki_mutex_init(&send_buffer->mutex, false);
	if(err != CHIAKI_ERR_SUCCESS)
		goto error_packets;

	err = chiaki_cond_init(&send_buffer->cond, &send_buffer->mutex);
	if(err != CHIAKI_ERR_SUCCESS)
		goto error_mutex;

	err = chiaki_thread_create(&send_buffer->thread, takion_send_buffer_thread_func, send_buffer);
	if(err != CHIAKI_ERR_SUCCESS)
		goto error_cond;

	chiaki_thread_set_name(&send_buffer->thread, "Chiaki Takion Send Buffer");

	return CHIAKI_ERR_SUCCESS;
error_cond:
	chiaki_cond_fini(&send_buffer->cond);
error_mutex:
	chiaki_mutex_fini(&send_buffer->mutex);
error_packets:
	free(send_buffer->packets);
	return err;
}

CHIAKI_EXPORT void chiaki_takion_send_buffer_fini(ChiakiTakionSendBuffer *send_buffer)
{
	// Under the mutex: without it the wake-up could fall between the thread's check and its wait.
	chiaki_mutex_lock(&send_buffer->mutex);
	send_buffer->should_stop = true;
	ChiakiErrorCode err = chiaki_cond_signal(&send_buffer->cond);
	assert(err == CHIAKI_ERR_SUCCESS);
	chiaki_mutex_unlock(&send_buffer->mutex);
	err = chiaki_thread_join(&send_buffer->thread, NULL);
	assert(err == CHIAKI_ERR_SUCCESS);

	for(size_t i=0; i<send_buffer->packets_count; i++)
		free(send_buffer->packets[i].buf);

	chiaki_cond_fini(&send_buffer->cond);
	chiaki_mutex_fini(&send_buffer->mutex);
	free(send_buffer->packets);
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_takion_send_buffer_push(ChiakiTakionSendBuffer *send_buffer, ChiakiSeqNum32 seq_num, uint8_t *buf, size_t buf_size)
{
	ChiakiErrorCode err = chiaki_mutex_lock(&send_buffer->mutex);
	if(err != CHIAKI_ERR_SUCCESS)
		return err;

	if(send_buffer->packets_count >= send_buffer->packets_size)
	{
		CHIAKI_LOGE(send_buffer->log, "Takion Send Buffer overflow");
		if(send_buffer->takion && send_buffer->takion->cb_user)
		{
			// For StreamConnection-owned Takion instances cb_user is a
			// ChiakiStreamConnection*. report_sendbuf_overflow validates
			// stream_connection->magic before mutating diagnostics.
			chiaki_stream_connection_report_sendbuf_overflow((ChiakiStreamConnection *)send_buffer->takion->cb_user);
		}
		err = CHIAKI_ERR_OVERFLOW;
		goto beach;
	}

	for(size_t i=0; i<send_buffer->packets_count; i++)
	{
		if(send_buffer->packets[i].seq_num == seq_num)
		{
			CHIAKI_LOGE(send_buffer->log, "Tried to push duplicate seqnum into Takion Send Buffer");
			err = CHIAKI_ERR_INVALID_DATA;
			goto beach;
		}
	}

	ChiakiTakionSendBufferPacket *packet = &send_buffer->packets[send_buffer->packets_count++];
	packet->seq_num = seq_num;
	packet->tries = 0;
	packet->first_send_us = chiaki_time_now_monotonic_us();
	packet->last_send_ms = packet->first_send_us / 1000;
	packet->told_ms = 0;
	packet->buf = buf;
	packet->buf_size = buf_size;
	if(!send_buffer->any_pushed || chiaki_seq_num_32_lt(send_buffer->last_pushed, seq_num))
		send_buffer->last_pushed = seq_num;
	send_buffer->any_pushed = true;

	CHIAKI_LOGV(send_buffer->log, "Pushed seq num %#llx into Takion Send Buffer", (unsigned long long)seq_num);

	// VitaPlay 0.1.33 (docs/design/streaming.md 19.10): the thread sleeps until the time worked out for
	// the packets it knew, up to 200 ms; a new one is due after 50 ms on a short link.
	const bool fast = send_buffer->takion && send_buffer->takion->fast_resend;
	if(fast)
		send_buffer->pushed = true;
	if(send_buffer->packets_count == 1 || fast)
	{
		// buffer was empty before, so it will sleep without timeout => WAKE UP!!
		chiaki_cond_signal(&send_buffer->cond);
	}

beach:
	if(err != CHIAKI_ERR_SUCCESS)
		free(buf);
	chiaki_mutex_unlock(&send_buffer->mutex);
	return err;
}

/** Everything up to seq_num is acknowledged, with the mutex held. @param timed it gives a round-trip sample */
static void takion_send_buffer_ack_up_to(ChiakiTakionSendBuffer *send_buffer, ChiakiSeqNum32 seq_num, bool timed, ChiakiSeqNum32 *acked_seq_nums, size_t *acked_seq_nums_count)
{

	// VitaPlay: one clock read per ack, for the round trip (see ChiakiTakionAckRtt).
	const uint64_t ack_us = chiaki_time_now_monotonic_us();

	size_t i;
	size_t shift = 0; // amount to shift back
	size_t shift_start = SIZE_MAX;
	for(i=0; i<send_buffer->packets_count; i++)
	{
		if(send_buffer->packets[i].seq_num == seq_num || chiaki_seq_num_32_lt(send_buffer->packets[i].seq_num, seq_num))
		{
			if(acked_seq_nums)
				acked_seq_nums[(*acked_seq_nums_count)++] = send_buffer->packets[i].seq_num;

			ChiakiTakionSendBufferPacket *acked = &send_buffer->packets[i];
			if(timed && acked->seq_num == seq_num && acked->tries == 0 && ack_us >= acked->first_send_us)
			{
				uint64_t rtt_us = ack_us - acked->first_send_us;
				send_buffer->ack_rtt_lock++;
				__sync_synchronize();
				send_buffer->ack_rtt.ring_us[send_buffer->ack_rtt.count % CHIAKI_TAKION_ACK_RTT_RING] =
					rtt_us > UINT32_MAX ? UINT32_MAX : (uint32_t)rtt_us;
				send_buffer->ack_rtt.count++;
				__sync_synchronize();
				send_buffer->ack_rtt_lock++;
			}

			free(send_buffer->packets[i].buf);
			if(shift_start == SIZE_MAX)
			{
				// first shift
				shift_start = i;
				shift = 1;
			}
			else if(shift_start + shift == i)
			{
				// still in the same gap
				shift++;
			}
			else
			{
				// new gap, do shift
				memmove(send_buffer->packets + shift_start,
						send_buffer->packets + shift_start + shift,
						(i - (shift_start + shift)) * sizeof(ChiakiTakionSendBufferPacket));
				// start new shift
				shift_start = i - shift;
				shift++;
			}
		}
	}

	if(shift_start != SIZE_MAX)
	{
		// do final shift
		if(shift_start + shift < send_buffer->packets_count)
		{
			memmove(send_buffer->packets + shift_start,
					send_buffer->packets + shift_start + shift,
					(send_buffer->packets_count - (shift_start + shift)) * sizeof(ChiakiTakionSendBufferPacket));
		}
		send_buffer->packets_count -= shift;
	}

	CHIAKI_LOGV(send_buffer->log, "Acked seq num %#llx from Takion Send Buffer", (unsigned long long)seq_num);
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_takion_send_buffer_ack(ChiakiTakionSendBuffer *send_buffer, ChiakiSeqNum32 seq_num, ChiakiSeqNum32 *acked_seq_nums, size_t *acked_seq_nums_count)
{
	ChiakiErrorCode err = chiaki_mutex_lock(&send_buffer->mutex);
	if(err != CHIAKI_ERR_SUCCESS)
		return err;
	if(acked_seq_nums_count)
		*acked_seq_nums_count = 0;
	takion_send_buffer_ack_up_to(send_buffer, seq_num, true, acked_seq_nums, acked_seq_nums_count);
	chiaki_mutex_unlock(&send_buffer->mutex);
	return CHIAKI_ERR_SUCCESS;
}

CHIAKI_EXPORT bool chiaki_takion_ack_parse(const uint8_t *buf, size_t buf_size, ChiakiTakionAck *ack)
{
	memset(ack, 0, sizeof(*ack));
	if(buf_size < 0xc)
		return false;
	uint32_t cumulative;
	uint16_t counts[2];
	memcpy(&cumulative, buf, sizeof(cumulative));
	memcpy(counts, buf + 8, sizeof(counts));
	ack->cumulative = ntohl(cumulative);
	ack->gaps_said = ntohs(counts[0]);
	ack->dups_said = ntohs(counts[1]);
	if(buf_size != 0xc + 4 * ((size_t)ack->gaps_said + ack->dups_said))
		return true;
	ack->whole = true;
	for(size_t i = 0; i < ack->gaps_said; i++)
	{
		uint16_t range[2];
		memcpy(range, buf + 0xc + i * 4, sizeof(range));
		const uint16_t start = ntohs(range[0]), end = ntohs(range[1]);
		if(start == 0 || end < start)
		{
			ack->whole = false;
			ack->gaps_count = 0;
			return true;
		}
		if(ack->gaps_count == CHIAKI_TAKION_ACK_GAPS_MAX)
			continue;
		ack->gaps[ack->gaps_count].start = start;
		ack->gaps[ack->gaps_count].end = end;
		ack->gaps_count++;
	}
	return true;
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_takion_send_buffer_ack_blocks(ChiakiTakionSendBuffer *send_buffer, const ChiakiTakionAck *ack, ChiakiSeqNum32 *acked_seq_nums, size_t *acked_seq_nums_count)
{
	ChiakiErrorCode err = chiaki_mutex_lock(&send_buffer->mutex);
	if(err != CHIAKI_ERR_SUCCESS)
		return err;
	if(acked_seq_nums_count)
		*acked_seq_nums_count = 0;
	send_buffer->acks_with_blocks++;
	if(!send_buffer->any_pushed || chiaki_seq_num_32_lt(send_buffer->last_pushed + TAKION_ACK_AHEAD_MAX, ack->cumulative))
	{
		send_buffer->acks_refused++;
		chiaki_mutex_unlock(&send_buffer->mutex);
		return CHIAKI_ERR_INVALID_DATA;
	}
	takion_send_buffer_ack_up_to(send_buffer, ack->cumulative, false, acked_seq_nums, acked_seq_nums_count);
	const uint64_t now = chiaki_time_now_monotonic_ms();
	for(size_t i = 0; i < send_buffer->packets_count; i++)
	{
		ChiakiTakionSendBufferPacket *packet = &send_buffer->packets[i];
		const uint32_t at = packet->seq_num - ack->cumulative;
		for(size_t g = 0; g < ack->gaps_count; g++)
		{
			if(at < ack->gaps[g].start || at > ack->gaps[g].end)
				continue;
			if(packet->told_ms == 0)
				send_buffer->told++;
			packet->told_ms = now;
			break;
		}
	}
	chiaki_mutex_unlock(&send_buffer->mutex);
	return CHIAKI_ERR_SUCCESS;
}

#define ACK_RTT_READ_ATTEMPTS 4

CHIAKI_EXPORT bool chiaki_takion_send_buffer_read_ack_rtt(ChiakiTakionSendBuffer *send_buffer, ChiakiTakionAckRtt *out)
{
	for(int attempt = 0; attempt < ACK_RTT_READ_ATTEMPTS; attempt++)
	{
		uint32_t lock_before = send_buffer->ack_rtt_lock;
		if(lock_before & 1)
			continue;
		__sync_synchronize();
		*out = send_buffer->ack_rtt;
		__sync_synchronize();
		if(send_buffer->ack_rtt_lock == lock_before)
			return true;
	}
	return false;
}

CHIAKI_EXPORT uint32_t chiaki_takion_resend_timeout_ms(const ChiakiTakionAckRtt *rtt, uint64_t tries)
{
	if(rtt->count < CHIAKI_TAKION_RESEND_MIN_SAMPLES)
		return TAKION_DATA_RESEND_TIMEOUT_MS;
	uint32_t longest_us = 0;
	uint32_t samples = rtt->count < CHIAKI_TAKION_ACK_RTT_RING ? rtt->count : CHIAKI_TAKION_ACK_RTT_RING;
	for(uint32_t i = 0; i < samples; i++)
	{
		if(rtt->ring_us[i] > longest_us)
			longest_us = rtt->ring_us[i];
	}
	uint64_t timeout_ms = (uint64_t)longest_us * 3 / 2000 + 25;
	if(timeout_ms < TAKION_DATA_RESEND_TIMEOUT_MIN_MS)
		timeout_ms = TAKION_DATA_RESEND_TIMEOUT_MIN_MS;
	while(tries-- && timeout_ms < TAKION_DATA_RESEND_TIMEOUT_MS)
		timeout_ms *= 2;
	return timeout_ms < TAKION_DATA_RESEND_TIMEOUT_MS ? (uint32_t)timeout_ms : TAKION_DATA_RESEND_TIMEOUT_MS;
}

/** When a packet is to be sent again. The console said it has it: later, in case it changes its mind. */
static uint64_t takion_send_buffer_packet_due_ms(const ChiakiTakionSendBuffer *send_buffer, const ChiakiTakionSendBufferPacket *packet)
{
	const uint64_t due = packet->last_send_ms + chiaki_takion_resend_timeout_ms(&send_buffer->ack_rtt, packet->tries);
	const uint64_t told = packet->told_ms ? packet->told_ms + TAKION_DATA_TOLD_WAIT_MS : 0;
	return due > told ? due : told;
}

/** Until the first packet is due, with the mutex held. */
static uint64_t takion_send_buffer_next_wait_ms(ChiakiTakionSendBuffer *send_buffer)
{
	uint64_t now = chiaki_time_now_monotonic_ms();
	uint64_t wait_ms = TAKION_DATA_RESEND_TIMEOUT_MS;
	size_t missing = 0;
	for(size_t i=0; i<send_buffer->packets_count && missing < TAKION_DATA_RESEND_WINDOW; i++)
	{
		const ChiakiTakionSendBufferPacket *packet = &send_buffer->packets[i];
		if(packet->told_ms == 0)
			missing++;
		uint64_t due = takion_send_buffer_packet_due_ms(send_buffer, packet);
		uint64_t left = due > now ? due - now : 0;
		if(left < wait_ms)
			wait_ms = left;
	}
	return wait_ms > TAKION_DATA_RESEND_WAKEUP_MIN_MS ? wait_ms : TAKION_DATA_RESEND_WAKEUP_MIN_MS;
}

static void takion_send_buffer_resend(ChiakiTakionSendBuffer *send_buffer);

static bool takion_send_buffer_check_pred_packets(void *user)
{
	ChiakiTakionSendBuffer *send_buffer = user;
	return send_buffer->should_stop || send_buffer->pushed;
}

static bool takion_send_buffer_check_pred_no_packets(void *user)
{
	ChiakiTakionSendBuffer *send_buffer = user;
	return send_buffer->should_stop || send_buffer->packets_count;
}

static void *takion_send_buffer_thread_func(void *user)
{
	ChiakiTakionSendBuffer *send_buffer = user;

	ChiakiErrorCode err = chiaki_mutex_lock(&send_buffer->mutex);
	if(err != CHIAKI_ERR_SUCCESS)
		return NULL;

	while(true)
	{
		if(send_buffer->packets_count) // if there are packets, wait with timeout
			err = chiaki_cond_timedwait_pred(&send_buffer->cond, &send_buffer->mutex, takion_send_buffer_next_wait_ms(send_buffer), takion_send_buffer_check_pred_packets, send_buffer);
		else // if not, wait without timeout, but also wakeup if packets become available
			err = chiaki_cond_wait_pred(&send_buffer->cond, &send_buffer->mutex, takion_send_buffer_check_pred_no_packets, send_buffer);

		if(err != CHIAKI_ERR_SUCCESS && err != CHIAKI_ERR_TIMEOUT)
			break;

		if(send_buffer->should_stop)
			break;

		send_buffer->pushed = false;
		takion_send_buffer_resend(send_buffer);
	}
	chiaki_mutex_unlock(&send_buffer->mutex);

	return NULL;
}

static void takion_send_buffer_resend(ChiakiTakionSendBuffer *send_buffer)
{
	if(!send_buffer->takion)
		return;

	uint64_t now = chiaki_time_now_monotonic_ms();

	size_t missing = 0;
	for(size_t i=0; i<send_buffer->packets_count && missing < TAKION_DATA_RESEND_WINDOW; i++)
	{
		ChiakiTakionSendBufferPacket *packet = &send_buffer->packets[i];
		if(packet->told_ms == 0)
			missing++;
		if(now < takion_send_buffer_packet_due_ms(send_buffer, packet))
			continue;
		if(packet->tries < TAKION_DATA_RESEND_LOG_TRIES)
			CHIAKI_LOGI(send_buffer->log, "Takion Send Buffer re-sending packet with seqnum %#llx, tries: %llu", (unsigned long long)packet->seq_num, (unsigned long long)packet->tries);
		else if(packet->tries == TAKION_DATA_RESEND_LOG_TRIES)
		{
			send_buffer->long_missing++;
			CHIAKI_LOGW(send_buffer->log, "Takion Send Buffer packet with seqnum %#llx has no ack after %d tries (told=%d, waiting=%u): sent again until it has", (unsigned long long)packet->seq_num, TAKION_DATA_RESEND_LOG_TRIES, packet->told_ms ? 1 : 0, (unsigned)send_buffer->packets_count);
		}
		packet->last_send_ms = now;
		packet->told_ms = 0;
		send_buffer->resends++;
		chiaki_takion_send_raw(send_buffer->takion, packet->buf, packet->buf_size);
		packet->tries++;
	}
}

#endif
