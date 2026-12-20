// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#ifndef CHIAKI_TAKIONSENDBUFFER_H
#define CHIAKI_TAKIONSENDBUFFER_H

#include "common.h"
#include "log.h"
#include "thread.h"
#include "seqnum.h"

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct chiaki_takion_t ChiakiTakion;

typedef struct chiaki_takion_send_buffer_packet_t ChiakiTakionSendBufferPacket;

/* VitaPlay: network round trip, timed on reliable messages (heartbeats and the like) from the
 * moment they are queued after sending to the console's ack. Only a message sent once and named
 * exactly by the ack's cumulative number counts (Karn's rule), so a resend or a message acked
 * late behind another never gives a sample. Written by the thread that handles acks under a
 * sequence lock (odd while writing), read without blocking by the app. */
#define CHIAKI_TAKION_ACK_RTT_RING 16

typedef struct chiaki_takion_ack_rtt_t
{
	uint32_t count; // samples since the send buffer started
	uint32_t ring_us[CHIAKI_TAKION_ACK_RTT_RING]; // sample n at ring_us[n % CHIAKI_TAKION_ACK_RTT_RING]
} ChiakiTakionAckRtt;

typedef struct chiaki_takion_send_buffer_t
{
	ChiakiLog *log;
	ChiakiTakion *takion;

	ChiakiTakionSendBufferPacket *packets;
	size_t packets_size; // allocated size
	size_t packets_count; // current count

	ChiakiMutex mutex;
	ChiakiCond cond;
	bool should_stop;
	ChiakiThread thread;

	// VitaPlay: see ChiakiTakionAckRtt. ack_rtt_lock is odd while ack_rtt is written.
	volatile uint32_t ack_rtt_lock;
	ChiakiTakionAckRtt ack_rtt;
} ChiakiTakionSendBuffer;


/**
 * Init a Send Buffer and start a thread that automatically re-sends packets on takion.
 *
 * @param takion if NULL, the Send Buffer thread will effectively do nothing (for unit testing)
 * @param size number of packet slots
 */
CHIAKI_EXPORT ChiakiErrorCode chiaki_takion_send_buffer_init(ChiakiTakionSendBuffer *send_buffer, ChiakiTakion *takion, size_t size);
CHIAKI_EXPORT void chiaki_takion_send_buffer_fini(ChiakiTakionSendBuffer *send_buffer);

/**
 * @param buf ownership of this is taken by the ChiakiTakionSendBuffer, which will free it automatically later!
 * On error, buf is freed immediately.
 */
CHIAKI_EXPORT ChiakiErrorCode chiaki_takion_send_buffer_push(ChiakiTakionSendBuffer *send_buffer, ChiakiSeqNum32 seq_num, uint8_t *buf, size_t buf_size);

/**
 * @param acked_seq_nums optional array of size of at least send_buffer->packets_size where acked seq nums will be stored
 */
CHIAKI_EXPORT ChiakiErrorCode chiaki_takion_send_buffer_ack(ChiakiTakionSendBuffer *send_buffer, ChiakiSeqNum32 seq_num, ChiakiSeqNum32 *acked_seq_nums, size_t *acked_seq_nums_count);

/**
 * VitaPlay: copy the round-trip samples without taking the mutex (a few tries of the sequence
 * lock). Returns false when no consistent copy was made; try again later.
 */
CHIAKI_EXPORT bool chiaki_takion_send_buffer_read_ack_rtt(ChiakiTakionSendBuffer *send_buffer, ChiakiTakionAckRtt *out);

#ifdef __cplusplus
}
#endif

#endif // CHIAKI_TAKIONSENDBUFFER_H
