// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for vita/src/decode_ring.c (VitaPlay beta 1): the decode queue's byte ring, the
// H.264 key frame test and the T9 spacing rule. Run with ./tools/native_tests.sh, or:
//   cc -std=c99 -Wall -Wextra -I vita/include test/decode_ring_tests.c vita/src/decode_ring.c
//      -o /tmp/decode_ring_tests

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "decode_ring.h"

#define PAD 64

static uint8_t storage[1000];
static DecodeRingEntry entries[8];

static DecodeRingEntry meta(uint32_t seq) {
  DecodeRingEntry m;
  memset(&m, 0, sizeof(m));
  m.seq = seq;
  m.first_packet_ms = 1000 + seq;
  m.corrupt = (seq % 2) == 1;
  return m;
}

static void test_init_rejects_missing_storage(void) {
  DecodeRing r;
  assert(!decode_ring_init(&r, NULL, 10, entries, 8));
  assert(!decode_ring_init(&r, storage, 0, entries, 8));
  assert(!decode_ring_init(&r, storage, 10, NULL, 8));
  assert(!decode_ring_init(&r, storage, 10, entries, 0));
  assert(decode_ring_peek(&r) == NULL);
  assert(decode_ring_push(&r, 1, 0, NULL) == NULL);
}

static void test_fifo_order_and_metadata(void) {
  DecodeRing r;
  assert(decode_ring_init(&r, storage, sizeof(storage), entries, 8));
  for (uint32_t i = 0; i < 3; i++) {
    DecodeRingEntry m = meta(i);
    uint8_t *p = decode_ring_push(&r, 100, PAD, &m);
    assert(p);
    memset(p, (int)(0xA0 + i), 100);
  }
  assert(decode_ring_count(&r) == 3);
  for (uint32_t i = 0; i < 3; i++) {
    const DecodeRingEntry *e = decode_ring_peek(&r);
    assert(e && e->seq == i && e->size == 100 && e->reserved == 100 + PAD);
    assert(e->first_packet_ms == 1000 + i && e->corrupt == ((i % 2) == 1));
    assert(decode_ring_data(&r, e)[0] == (uint8_t)(0xA0 + i));
    decode_ring_pop(&r);
  }
  assert(decode_ring_count(&r) == 0 && decode_ring_peek(&r) == NULL);
  decode_ring_pop(&r); /* popping an empty ring does nothing */
  assert(decode_ring_count(&r) == 0);
}

static void test_entry_limit(void) {
  DecodeRing r;
  DecodeRingEntry few[3];
  assert(decode_ring_init(&r, storage, sizeof(storage), few, 3));
  for (uint32_t i = 0; i < 3; i++) {
    DecodeRingEntry m = meta(i);
    assert(decode_ring_push(&r, 10, PAD, &m));
  }
  assert(!decode_ring_has_room(&r, 1));
  DecodeRingEntry m = meta(9);
  assert(decode_ring_push(&r, 10, PAD, &m) == NULL);
  assert(decode_ring_count(&r) == 3);
  decode_ring_pop(&r);
  assert(decode_ring_push(&r, 10, PAD, &m));
}

static void test_bytes_limit_and_wrap(void) {
  DecodeRing r;
  assert(decode_ring_init(&r, storage, 1000, entries, 8));
  DecodeRingEntry m = meta(0);
  /* 3 x 300 bytes fill 900 of 1000. */
  uint8_t *a = decode_ring_push(&r, 300 - PAD, PAD, &m);
  uint8_t *b = decode_ring_push(&r, 300 - PAD, PAD, &m);
  uint8_t *c = decode_ring_push(&r, 300 - PAD, PAD, &m);
  assert(a == storage && b == storage + 300 && c == storage + 600);
  /* 200 does not fit after the tail (100 left) nor before the head (0). */
  assert(!decode_ring_has_room(&r, 200));
  assert(decode_ring_push(&r, 200 - PAD, PAD, &m) == NULL);
  /* The entry being decoded (a) is popped: 300 free at the start, the frame wraps there. */
  decode_ring_pop(&r);
  uint8_t *d = decode_ring_push(&r, 200 - PAD, PAD, &m);
  assert(d == storage);
  assert(decode_ring_bytes_used(&r) == 1000 - 300 + 200); /* wrap gap of 100 counted */
  /* Between the tail (200) and the head (300) only 100 are free. */
  assert(!decode_ring_has_room(&r, 101));
  assert(decode_ring_has_room(&r, 100));
  uint8_t *e = decode_ring_push(&r, 100 - PAD, PAD, &m);
  assert(e == storage + 200);
  /* Exactly full now: nothing fits. */
  assert(!decode_ring_has_room(&r, 1));
  /* The bytes of the oldest entry are never handed out again while it is live. */
  const DecodeRingEntry *oldest = decode_ring_peek(&r);
  assert(oldest->offset == 300);
  decode_ring_pop(&r); /* b */
  decode_ring_pop(&r); /* c */
  /* Live now: d at 0..200, e at 200..300. Free: 300..1000. */
  uint8_t *f = decode_ring_push(&r, 700 - PAD, PAD, &m);
  assert(f == storage + 300);
  assert(!decode_ring_has_room(&r, 1));
  decode_ring_pop(&r);
  decode_ring_pop(&r);
  decode_ring_pop(&r);
  assert(decode_ring_count(&r) == 0 && decode_ring_bytes_used(&r) == 0);
  /* An empty ring starts again at the beginning. */
  assert(decode_ring_push(&r, 10, PAD, &m) == storage);
}

static void test_oversized_frame(void) {
  DecodeRing r;
  assert(decode_ring_init(&r, storage, 1000, entries, 8));
  DecodeRingEntry m = meta(0);
  assert(decode_ring_push(&r, 1000 - PAD + 1, PAD, &m) == NULL);
  assert(decode_ring_push(&r, 1000 - PAD, PAD, &m) == storage);
  assert(decode_ring_push(&r, UINT32_MAX, PAD, &m) == NULL);
}

static void test_key_frames(void) {
  /* SPS, PPS, then an IDR slice. */
  const uint8_t idr[] = {0, 0, 0, 1, 0x67, 0x4d, 0x40, 0x28, 0, 0, 0, 1, 0x68, 0xee, 0x3c, 0x80,
                         0, 0, 0, 1, 0x65, 0x88, 0x80};
  assert(h264_frame_is_key(idr, sizeof(idr)));
  /* Non-IDR slice (type 1), first_mb 0 (bit 1), slice_type 7 (I): 0001000 -> 1 0001000 */
  const uint8_t i_slice[] = {0, 0, 0, 1, 0x41, 0x88, 0x00, 0x00};
  assert(h264_frame_is_key(i_slice, sizeof(i_slice)));
  /* slice_type 0 (P): bits "1 1" -> 0xC0 */
  const uint8_t p_slice[] = {0, 0, 0, 1, 0x41, 0xC0, 0x00, 0x00};
  assert(!h264_frame_is_key(p_slice, sizeof(p_slice)));
  /* slice_type 5 (P, all slices): 1 00110 -> 0x98 */
  const uint8_t p5_slice[] = {0, 0, 1, 0x41, 0x98, 0x00, 0x00};
  assert(!h264_frame_is_key(p5_slice, sizeof(p5_slice)));
  /* slice_type 2 (I): 1 011 -> 0xB0, with a 3-byte start code and an SEI first */
  const uint8_t sei_i[] = {0, 0, 1, 0x06, 0x05, 0x01, 0x00, 0, 0, 1, 0x21, 0xB0, 0x00, 0x00};
  assert(h264_frame_is_key(sei_i, sizeof(sei_i)));
  /* No slice at all, or too short. */
  const uint8_t sps_only[] = {0, 0, 0, 1, 0x67, 0x4d, 0x40, 0x28};
  assert(!h264_frame_is_key(sps_only, sizeof(sps_only)));
  assert(!h264_frame_is_key(NULL, 10));
  assert(!h264_frame_is_key(idr, 4));
  /* A slice header cut short cannot be read. */
  const uint8_t cut[] = {0, 0, 0, 1, 0x41, 0x00};
  assert(!h264_frame_is_key(cut, sizeof(cut)));
}

static void test_spacing(void) {
  assert(decode_spacing_wait_us(0, 0, 64) == 0);        /* first feed of the stream */
  assert(decode_spacing_wait_us(4000, 0, 64) == 6000);  /* 4 ms after: wait the rest */
  assert(decode_spacing_wait_us(4000, 2, 64) == 6000);
  assert(decode_spacing_wait_us(4000, 3, 64) == 0);     /* 3 frames waiting: no wait */
  assert(decode_spacing_wait_us(9999, 0, 64) == 1);
  assert(decode_spacing_wait_us(10000, 0, 64) == 0);
  assert(decode_spacing_wait_us(25000, 0, 64) == 0);
  /* The wait never exceeds the spacing itself. */
  assert(decode_spacing_wait_us(1, 0, 64) <= DECODE_SPACING_MIN_US);
  /* VitaPlay beta 2: the short queue of 3 is full with 2 behind the head: no wait. */
  assert(decode_spacing_wait_us(4000, 2, 3) == 0);
  assert(decode_spacing_wait_us(4000, 1, 3) == 6000);
  assert(decode_spacing_wait_us(4000, 0, 0) == 6000);   /* unknown capacity: as before */
}

int main(void) {
  test_init_rejects_missing_storage();
  test_fifo_order_and_metadata();
  test_entry_limit();
  test_bytes_limit_and_wrap();
  test_oversized_frame();
  test_key_frames();
  test_spacing();
  printf("decode_ring_tests: all passed\n");
  return 0;
}
