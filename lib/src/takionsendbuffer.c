// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_UNIT_TEST

#include <chiaki/takionsendbuffer.h>
#include <chiaki/takion.h>
#include <chiaki/time.h>
#include <chiaki/streamconnection.h>

#include <string.h>
#include <assert.h>

#define TAKION_DATA_RESEND_TIMEOUT_MS 200
#define TAKION_DATA_RESEND_TIMEOUT_MIN_MS 50
#define TAKION_DATA_RESEND_WAKEUP_MIN_MS 10
// 13 tries at 50, 100, 200, 200... ms: a packet is given up after about 2.3 s (2 s before 0.1.31).
#define TAKION_DATA_RESEND_TRIES_MAX 13

#endif

struct chiaki_takion_send_buffer_packet_t
{
	ChiakiSeqNum32 seq_num;
	uint64_t tries;
	uint64_t last_send_ms; // chiaki_time_now_monotonic_ms()
	uint64_t first_send_us; // VitaPlay: when it was queued after its first send, for ack_rtt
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
	packet->buf = buf;
	packet->buf_size = buf_size;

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

CHIAKI_EXPORT ChiakiErrorCode chiaki_takion_send_buffer_ack(ChiakiTakionSendBuffer *send_buffer, ChiakiSeqNum32 seq_num, ChiakiSeqNum32 *acked_seq_nums, size_t *acked_seq_nums_count)
{
	ChiakiErrorCode err = chiaki_mutex_lock(&send_buffer->mutex);
	if(err != CHIAKI_ERR_SUCCESS)
		return err;

	if(acked_seq_nums_count)
		*acked_seq_nums_count = 0;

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
			if(acked->seq_num == seq_num && acked->tries == 0 && ack_us >= acked->first_send_us)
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

	chiaki_mutex_unlock(&send_buffer->mutex);
	return err;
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

/** Until the first packet is due, with the mutex held. */
static uint64_t takion_send_buffer_next_wait_ms(ChiakiTakionSendBuffer *send_buffer)
{
	uint64_t now = chiaki_time_now_monotonic_ms();
	uint64_t wait_ms = TAKION_DATA_RESEND_TIMEOUT_MS;
	for(size_t i=0; i<send_buffer->packets_count; i++)
	{
		const ChiakiTakionSendBufferPacket *packet = &send_buffer->packets[i];
		uint64_t due = packet->last_send_ms + chiaki_takion_resend_timeout_ms(&send_buffer->ack_rtt, packet->tries);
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

	for(size_t i=0; i<send_buffer->packets_count; i++)
	{
		ChiakiTakionSendBufferPacket *packet = &send_buffer->packets[i];
		if(now - packet->last_send_ms >= chiaki_takion_resend_timeout_ms(&send_buffer->ack_rtt, packet->tries))
		{
			if(packet->tries >= TAKION_DATA_RESEND_TRIES_MAX)
			{
				CHIAKI_LOGI(send_buffer->log, "Hit max retries of %d tries... giving up on packet with seqnum %#llx", TAKION_DATA_RESEND_TRIES_MAX, (unsigned long long)packet->seq_num);
				// VitaPlay 0.1.31: only this packet is dropped. It used to be handed to the ack function with
				// room for one number, which wrote past it when older packets were still waiting.
				free(packet->buf);
				memmove(packet, packet + 1, (send_buffer->packets_count - i - 1) * sizeof(*packet));
				send_buffer->packets_count--;
				i-= 1;
				continue;
			}
			CHIAKI_LOGI(send_buffer->log, "Takion Send Buffer re-sending packet with seqnum %#llx, tries: %llu", (unsigned long long)packet->seq_num, (unsigned long long)packet->tries);
			packet->last_send_ms = now;
			send_buffer->resends++;
			chiaki_takion_send_raw(send_buffer->takion, packet->buf, packet->buf_size);
			packet->tries++;
		}
	}
}

#endif
