/**
 * @file decode_ring.c
 * @brief VitaPlay decode queue (see decode_ring.h). Pure C: no Vita calls, no allocation.
 */

#include "decode_ring.h"

#include <string.h>

bool decode_ring_init(DecodeRing *ring, uint8_t *storage, uint32_t capacity,
                      DecodeRingEntry *entries, uint32_t max_entries) {
  if (!ring)
    return false;
  memset(ring, 0, sizeof(*ring));
  if (!storage || capacity == 0 || !entries || max_entries == 0)
    return false;
  ring->storage = storage;
  ring->capacity = capacity;
  ring->entries = entries;
  ring->max_entries = max_entries;
  return true;
}

/* Where a frame of @bytes would start, or -1 when it does not fit. The live bytes run from the
 * oldest entry's offset to tail_off, possibly wrapping once past the end of the storage. */
static int64_t place_for(const DecodeRing *ring, uint32_t bytes) {
  if (!ring || !ring->storage || bytes == 0 || bytes > ring->capacity)
    return -1;
  if (ring->count >= ring->max_entries)
    return -1;
  if (ring->count == 0)
    return 0;
  uint32_t head_off = ring->entries[ring->head].offset;
  if (ring->tail_off > head_off) {
    /* Not wrapped: free space after the tail, then before the oldest entry. */
    if (ring->capacity - ring->tail_off >= bytes)
      return ring->tail_off;
    if (head_off >= bytes)
      return 0;
    return -1;
  }
  /* Wrapped (or exactly full): the only free space is between the tail and the oldest entry. */
  if (head_off - ring->tail_off >= bytes)
    return ring->tail_off;
  return -1;
}

bool decode_ring_has_room(const DecodeRing *ring, uint32_t bytes) {
  return place_for(ring, bytes) >= 0;
}

uint8_t *decode_ring_push(DecodeRing *ring, uint32_t size, uint32_t pad,
                          const DecodeRingEntry *meta) {
  if (!ring || size > UINT32_MAX - pad)
    return NULL;
  uint32_t bytes = size + pad;
  int64_t at = place_for(ring, bytes);
  if (at < 0)
    return NULL;
  uint32_t idx = (ring->head + ring->count) % ring->max_entries;
  DecodeRingEntry *e = &ring->entries[idx];
  if (meta)
    *e = *meta;
  else
    memset(e, 0, sizeof(*e));
  e->offset = (uint32_t)at;
  e->size = size;
  e->reserved = bytes;
  ring->count++;
  ring->tail_off = (uint32_t)at + bytes;
  return ring->storage + at;
}

const DecodeRingEntry *decode_ring_peek(const DecodeRing *ring) {
  if (!ring || ring->count == 0)
    return NULL;
  return &ring->entries[ring->head];
}

uint8_t *decode_ring_data(const DecodeRing *ring, const DecodeRingEntry *entry) {
  if (!ring || !entry)
    return NULL;
  return ring->storage + entry->offset;
}

void decode_ring_pop(DecodeRing *ring) {
  if (!ring || ring->count == 0)
    return;
  ring->head = (ring->head + 1) % ring->max_entries;
  ring->count--;
  if (ring->count == 0) {
    ring->head = 0;
    ring->tail_off = 0;
  }
}

uint32_t decode_ring_count(const DecodeRing *ring) {
  return ring ? ring->count : 0;
}

uint32_t decode_ring_bytes_used(const DecodeRing *ring) {
  if (!ring || ring->count == 0)
    return 0;
  uint32_t head_off = ring->entries[ring->head].offset;
  if (ring->tail_off > head_off)
    return ring->tail_off - head_off;
  return ring->capacity - head_off + ring->tail_off;
}

/* --- H.264 key frame test ---------------------------------------------------------------- */

typedef struct {
  const uint8_t *buf;
  size_t size;
  size_t byte;  /* next byte to load */
  uint32_t cur; /* current byte */
  int bits;     /* bits left in cur */
  int zeros;    /* zero bytes just read, for emulation prevention */
  bool fail;
} BitReader;

static bool br_load(BitReader *br) {
  for (;;) {
    if (br->byte >= br->size) {
      br->fail = true;
      return false;
    }
    uint8_t b = br->buf[br->byte++];
    if (br->zeros >= 2 && b == 3) {
      br->zeros = 0; /* emulation prevention byte: skipped */
      continue;
    }
    br->zeros = b == 0 ? br->zeros + 1 : 0;
    br->cur = b;
    br->bits = 8;
    return true;
  }
}

static uint32_t br_bit(BitReader *br) {
  if (br->bits == 0 && !br_load(br))
    return 0;
  br->bits--;
  return (br->cur >> br->bits) & 1u;
}

/* Exp-Golomb ue(v); fails on more than 31 leading zeros. */
static uint32_t br_ue(BitReader *br) {
  int zeros = 0;
  while (!br->fail && br_bit(br) == 0) {
    if (++zeros > 31) {
      br->fail = true;
      return 0;
    }
  }
  if (br->fail)
    return 0;
  uint32_t v = 0;
  for (int i = 0; i < zeros; i++)
    v = (v << 1) | br_bit(br);
  return ((1u << zeros) - 1u) + v;
}

#define H264_KEY_SCAN_MAX 4096u

bool h264_frame_is_key(const uint8_t *buf, size_t size) {
  if (!buf || size < 5)
    return false;
  size_t limit = size < H264_KEY_SCAN_MAX ? size : H264_KEY_SCAN_MAX;
  size_t i = 0;
  while (i + 3 < limit) {
    /* Find the next start code 00 00 01 (a 4-byte one ends with the same 3 bytes). */
    if (!(buf[i] == 0 && buf[i + 1] == 0 && buf[i + 2] == 1)) {
      i++;
      continue;
    }
    size_t nal = i + 3;
    if (nal >= size)
      return false;
    uint8_t type = buf[nal] & 0x1F;
    if (type == 5)
      return true;
    if (type == 1) {
      BitReader br = {buf + nal + 1, size - nal - 1, 0, 0, 0, 0, false};
      (void)br_ue(&br); /* first_mb_in_slice */
      uint32_t slice_type = br_ue(&br);
      if (br.fail)
        return false;
      slice_type %= 5;
      return slice_type == 2 || slice_type == 4; /* I or SI */
    }
    /* SPS, PPS, SEI, delimiter or anything else: look at the next NAL unit. */
    i = nal + 1;
  }
  return false;
}

uint32_t decode_spacing_wait_us(uint32_t since_prev_us, uint32_t waiting, uint32_t capacity) {
  bool full = capacity > 0 && waiting + 1u >= capacity;
  if (since_prev_us == 0 || waiting >= DECODE_SPACING_SKIP_QUEUE || full ||
      since_prev_us >= DECODE_SPACING_MIN_US)
    return 0;
  return DECODE_SPACING_MIN_US - since_prev_us;
}
