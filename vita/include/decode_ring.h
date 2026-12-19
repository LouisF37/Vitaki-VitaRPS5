/**
 * @file decode_ring.h
 * @brief VitaPlay decode queue: compressed frames waiting for the decoder (pure logic, host-tested)
 *
 * One byte ring allocated once per stream, plus a ring of entries. A frame takes exactly the bytes
 * it needs (its bitstream and the decoder's zero pad), contiguous, so the decoder reads it in
 * place. The oldest entry is the one being decoded: it stays in the ring until the decode thread
 * pops it, so its bytes are never reused while the decoder reads them.
 *
 * Not thread-safe by itself: video.c holds decode_q_mtx around every call.
 */

#ifndef VITAPLAY_DECODE_RING_H
#define VITAPLAY_DECODE_RING_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct decode_ring_entry_t {
  uint32_t offset;           ///< start of the frame in the byte ring
  uint32_t size;             ///< bitstream bytes (the pad follows them)
  uint32_t reserved;         ///< bytes taken in the ring (size plus pad)
  bool corrupt;              ///< the frame was flagged corrupt by the receive path
  uint64_t first_packet_ms;  ///< first packet of the frame, process clock in ms (0 if unknown)
  uint32_t seq;              ///< receive-side frame number (PIPE/PRESS numbering)
} DecodeRingEntry;

typedef struct decode_ring_t {
  uint8_t *storage;
  uint32_t capacity;  ///< bytes in storage
  DecodeRingEntry *entries;
  uint32_t max_entries;
  uint32_t head;      ///< index of the oldest entry
  uint32_t count;     ///< live entries, the one being decoded included
  uint32_t tail_off;  ///< end of the newest entry's bytes
} DecodeRing;

/** decode_ring_init() - Use @storage (@capacity bytes) and @entries (@max_entries). False if any
 * of them is missing or zero. */
bool decode_ring_init(DecodeRing *ring, uint8_t *storage, uint32_t capacity,
                      DecodeRingEntry *entries, uint32_t max_entries);

/** decode_ring_has_room() - Whether a frame taking @bytes (bitstream plus pad) fits now. */
bool decode_ring_has_room(const DecodeRing *ring, uint32_t bytes);

/**
 * decode_ring_push() - Append an entry for a frame of @size bitstream bytes plus @pad bytes.
 * Returns where to write the bitstream, or NULL when it does not fit (the ring is unchanged).
 * The caller writes the bitstream and the zero pad before releasing its lock. @meta gives
 * corrupt, first_packet_ms and seq; offset, size and reserved are filled here.
 */
uint8_t *decode_ring_push(DecodeRing *ring, uint32_t size, uint32_t pad,
                          const DecodeRingEntry *meta);

/** decode_ring_peek() - The oldest entry, or NULL when the ring is empty. */
const DecodeRingEntry *decode_ring_peek(const DecodeRing *ring);

/** decode_ring_data() - The bytes of @entry, an entry of @ring. */
uint8_t *decode_ring_data(const DecodeRing *ring, const DecodeRingEntry *entry);

/** decode_ring_pop() - Remove the oldest entry (after its decode). No effect when empty. */
void decode_ring_pop(DecodeRing *ring);

/** decode_ring_count() - Live entries, the one being decoded included. */
uint32_t decode_ring_count(const DecodeRing *ring);

/** decode_ring_bytes_used() - Bytes held by live entries, wrap gap included. */
uint32_t decode_ring_bytes_used(const DecodeRing *ring);

/**
 * h264_frame_is_key() - Whether an Annex B access unit starts a picture the decoder can use with
 * no earlier frame: an IDR slice (NAL type 5) or an I or SI slice. Looks at the NAL units in the
 * first @size bytes, skipping SPS, PPS, SEI and access unit delimiters, and decides on the first
 * slice. False when no slice is found or its header cannot be read.
 */
bool h264_frame_is_key(const uint8_t *buf, size_t size);

/**
 * decode_spacing_wait_us() - T9, spaced decoder calls (VitaMoon 1.7.0-beta.1): how long the decode
 * thread waits before feeding the next frame. @since_prev_us is the time since the previous feed
 * started (0 when there was none), @waiting the frames queued behind this one. No wait for the
 * first feed, when @waiting >= DECODE_SPACING_SKIP_QUEUE, when the queue of @capacity entries is
 * full (@waiting + 1 >= @capacity: with the short queue of 3, VitaPlay beta 2 fix, 3 could never
 * wait behind and every feed waited while the producer dropped frames), or when the gap is already
 * DECODE_SPACING_MIN_US; otherwise the rest of DECODE_SPACING_MIN_US.
 */
#define DECODE_SPACING_MIN_US 10000u
#define DECODE_SPACING_SKIP_QUEUE 3u
uint32_t decode_spacing_wait_us(uint32_t since_prev_us, uint32_t waiting, uint32_t capacity);

#endif /* VITAPLAY_DECODE_RING_H */
