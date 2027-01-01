// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/*
 * Session log helpers (VitaPlay): the pure parts of the one-file-per-launch log written by
 * logging.c. No SDK dependency, so they compile and run natively (test/slog_tests.c).
 *
 *  - SlogRing: a byte ring that many threads append whole lines to (under the caller's lock) and
 *    one writer thread drains. A line that does not fit is refused whole, never cut.
 *  - slog_mask_line(): replaces every public IPv4 or IPv6 address in a line with a stable label
 *    ("pub4-1", "pub6-2"), numbered in order of first appearance for the whole launch. Private,
 *    loopback, link-local, multicast and reserved IPv4 addresses are kept, they say nothing about
 *    where the player is. The table never leaves memory, so a label cannot be turned back into the
 *    address.
 *  - slog_file_name(), slog_needs_new_part(), slog_space_ok(): the file name and the rules for
 *    starting a new part and for stopping when the memory card is nearly full.
 *
 * Design: docs/design/architecture.md, "Session log".
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Byte ring. cap must be a power of two. head and tail count every byte ever written and
 * consumed; they wrap at 2^32 and their difference stays right. */
typedef struct {
  uint8_t *buf;
  uint32_t cap;
  uint32_t head;
  uint32_t tail;
} SlogRing;

void slog_ring_init(SlogRing *ring, uint8_t *buf, uint32_t cap);
uint32_t slog_ring_used(const SlogRing *ring);
/* Appends len bytes, all or nothing. Returns false (and writes nothing) when they do not fit. */
bool slog_ring_push(SlogRing *ring, const void *data, uint32_t len);
/* Copies up to out_cap of the avail bytes that start at position tail into out, without changing
 * the ring. Returns the number of bytes copied. */
uint32_t slog_ring_copy_out(const SlogRing *ring, uint32_t tail, uint32_t avail, uint8_t *out,
                            uint32_t out_cap);
/* Length of the longest prefix of data[0..len) that ends with '\n' (0 when there is none). */
uint32_t slog_cut_at_line_end(const uint8_t *data, uint32_t len);

/* VitaPlay 0.1.38: lines accepted since the launch, by the letter of their record. Written in the
 * log now and then, so that who reads it can prove nothing is missing (tools/dev/session_log.py).
 */
typedef struct {
  uint32_t r, d, v, s, t, h;
  uint32_t text; /* every other line */
} SlogCounts;
/* Counts the lines of data[0..len), which begins at the start of a line; a last line without its
 * '\n' counts too. */
void slog_count_lines(SlogCounts *counts, const char *data, size_t len);

/* Addresses remembered per launch for their labels. Past the limit a new address is still masked,
 * with the label "pub4-x" or "pub6-x". */
#define SLOG_IP_TABLE_MAX 32
#define SLOG_IPV6_TEXT_MAX 46
typedef struct {
  uint32_t v4[SLOG_IP_TABLE_MAX];
  uint32_t v4_count;
  char v6[SLOG_IP_TABLE_MAX][SLOG_IPV6_TEXT_MAX];
  uint32_t v6_count;
  uint32_t masked_total;
} SlogIpTable;

/* True when the IPv4 address must be masked: anything that is not 0/8, 10/8, 127/8, 169.254/16,
 * 172.16/12, 192.168/16 or 224/3 (multicast, reserved, broadcast). */
bool slog_ipv4_is_public(uint8_t a, uint8_t b, uint8_t c, uint8_t d);
/* Copies in[0..len) to out with public addresses replaced. out_cap must be at least 2 * len + 16
 * for the result never to be cut (a label can be longer than the shortest IPv6 text). Returns the
 * output length; the output is not NUL-terminated. */
size_t slog_mask_line(const char *in, size_t len, char *out, size_t out_cap, SlogIpTable *table);

/* "<dir>/vitaplay-YYYY-MM-DD_HH-MM-SS-v<version>.txt", with "-part<N>" before ".txt" from part 2.
 */
void slog_file_name(char *out, size_t out_cap, const char *dir, unsigned year, unsigned month,
                    unsigned day, unsigned hour, unsigned minute, unsigned second,
                    const char *version, unsigned part);
/* True when writing next_len more bytes to a part that already holds written bytes would pass
 * limit. An empty part always takes the bytes, however many. */
bool slog_needs_new_part(uint64_t written, uint32_t next_len, uint64_t limit);
/* True while the card keeps at least floor_bytes free. */
bool slog_space_ok(uint64_t free_bytes, uint64_t floor_bytes);
