// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for the session-log helpers in vita/src/slog.c (VitaPlay). Run with
// ./tools/native_tests.sh, or:
//   cc -std=c99 -Wall -Wextra -I vita/include test/slog_tests.c vita/src/slog.c -o /tmp/slog_tests

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "slog.h"

static const char *mask(SlogIpTable *table, const char *in, char *out, size_t out_cap) {
  size_t n = slog_mask_line(in, strlen(in), out, out_cap - 1, table);
  out[n] = '\0';
  return out;
}

/** A public address must never reach the file, and the same address keeps the same label so a
 * log can still tell one peer from another. */
static void test_masks_public_ipv4_with_stable_labels(void) {
  SlogIpTable table;
  memset(&table, 0, sizeof(table));
  char out[256];
  assert(strcmp(mask(&table, "UPnP: external IP 81.2.3.4", out, sizeof(out)),
                "UPnP: external IP pub4-1") == 0);
  assert(strcmp(mask(&table, "peer 203.0.113.7:9295 and 81.2.3.4", out, sizeof(out)),
                "peer pub4-2:9295 and pub4-1") == 0);
  assert(table.masked_total == 3);
}

/** Home addresses and other non-public ranges say nothing about where the player is and are
 * needed to read a session (which console, which router), so they stay. */
static void test_keeps_private_and_special_ipv4(void) {
  SlogIpTable table;
  memset(&table, 0, sizeof(table));
  char out[256];
  const char *keep =
      "192.168.1.20 10.0.0.5 172.16.4.1 172.31.255.1 127.0.0.1 169.254.3.3 0.0.0.0 "
      "239.255.255.250 255.255.255.255";
  assert(strcmp(mask(&table, keep, out, sizeof(out)), keep) == 0);
  assert(table.masked_total == 0);
  assert(slog_ipv4_is_public(172, 32, 0, 1));
  assert(slog_ipv4_is_public(100, 64, 0, 1));
}

/** Text that only looks a bit like an address must come through untouched, or the log loses
 * versions, times and hex dumps. */
static void test_leaves_non_addresses_alone(void) {
  SlogIpTable table;
  memset(&table, 0, sizeof(table));
  char out[256];
  const char *keep =
      "ver 4.2.2 seq 1.2.3.4.5 bad 256.1.1.1 time 12:34:56 mac aa:bb:cc:dd:ee:ff "
      "hex=2001deadbeef00 ip203.0.113.7 sps=67640028";
  assert(strcmp(mask(&table, keep, out, sizeof(out)), keep) == 0);
}

/** Global IPv6 addresses are masked (the PSN path logs them); link-local ones stay. A v4-mapped
 * address is masked through its IPv4 part. */
static void test_masks_global_ipv6(void) {
  SlogIpTable table;
  memset(&table, 0, sizeof(table));
  char out[256];
  assert(strcmp(mask(&table, "v6 2a01:e0a:1f2::5 fe80::1 2A01:E0A:1F2::5", out, sizeof(out)),
                "v6 pub6-1 fe80::1 pub6-1") == 0);
  assert(strcmp(mask(&table, "mapped ::ffff:198.51.100.3", out, sizeof(out)),
                "mapped ::ffff:pub4-1") == 0);
  assert(strcmp(mask(&table, "full 2001:0db8:0000:0000:0000:0000:0000:0001", out, sizeof(out)),
                "full pub6-2") == 0);
}

/** Past the table, addresses are still masked, just without a number. */
static void test_table_overflow_still_masks(void) {
  SlogIpTable table;
  memset(&table, 0, sizeof(table));
  char line[64];
  char out[64];
  for (int k = 0; k < SLOG_IP_TABLE_MAX; k++) {
    snprintf(line, sizeof(line), "8.8.%d.1", k);
    mask(&table, line, out, sizeof(out));
  }
  assert(strcmp(mask(&table, "9.9.9.9", out, sizeof(out)), "pub4-x") == 0);
  assert(strcmp(mask(&table, "8.8.0.1", out, sizeof(out)), "pub4-1") == 0);
}

/** The ring takes whole lines or nothing, keeps them in order across the wrap, and reports how
 * much is waiting; a refused line must leave the ring as it was. */
static void test_ring_push_wrap_and_refuse(void) {
  uint8_t storage[16];
  SlogRing ring;
  slog_ring_init(&ring, storage, sizeof(storage));
  assert(slog_ring_push(&ring, "abcdefghij", 10));
  uint8_t out[32];
  uint32_t n = slog_ring_copy_out(&ring, ring.tail, slog_ring_used(&ring), out, sizeof(out));
  assert(n == 10 && memcmp(out, "abcdefghij", 10) == 0);
  ring.tail += 8;                                  /* consume "abcdefgh" */
  assert(slog_ring_push(&ring, "0123456789", 10)); /* wraps */
  assert(slog_ring_used(&ring) == 12);
  assert(!slog_ring_push(&ring, "XXXXX", 5)); /* 12 + 5 > 16 */
  assert(slog_ring_used(&ring) == 12);
  n = slog_ring_copy_out(&ring, ring.tail, slog_ring_used(&ring), out, sizeof(out));
  assert(n == 12 && memcmp(out, "ij0123456789", 12) == 0);
  n = slog_ring_copy_out(&ring, ring.tail, slog_ring_used(&ring), out, 5);
  assert(n == 5 && memcmp(out, "ij012", 5) == 0);
}

/** The writer only ever consumes whole lines. */
static void test_cut_at_line_end(void) {
  assert(slog_cut_at_line_end((const uint8_t *)"a\nbc\nde", 7) == 5);
  assert(slog_cut_at_line_end((const uint8_t *)"abc", 3) == 0);
  assert(slog_cut_at_line_end((const uint8_t *)"abc\n", 4) == 4);
}

/** Names sort by date and say the version; parts follow the first file. */
static void test_file_name(void) {
  char name[160];
  slog_file_name(name, sizeof(name), "ux0:data/VitaPlay/logs", 2026, 12, 14, 8, 5, 9, "0.1.3", 1);
  assert(strcmp(name, "ux0:data/VitaPlay/logs/vitaplay-2026-12-14_08-05-09-v0.1.3.txt") == 0);
  slog_file_name(name, sizeof(name), "d", 2026, 1, 2, 3, 4, 5, "0.1.3", 2);
  assert(strcmp(name, "d/vitaplay-2026-01-02_03-04-05-v0.1.3-part2.txt") == 0);
}

/** A part closes before it would pass the limit, never while empty; the card floor is inclusive.
 */
static void test_part_and_space_rules(void) {
  assert(!slog_needs_new_part(0, 100, 50));
  assert(!slog_needs_new_part(40, 10, 50));
  assert(slog_needs_new_part(41, 10, 50));
  assert(slog_space_ok(500, 500));
  assert(!slog_space_ok(499, 500));
}

/** Every line is counted once, by its letter, whatever a caller puts in one call. */
static void test_counts_lines(void) {
  SlogCounts c = {0};
  const char *a = "R|1|2|3\n";
  slog_count_lines(&c, a, strlen(a));
  const char *b = "D|1|2\nV|3\nS|4\nT|5\nH|6|kind=mark";
  slog_count_lines(&c, b, strlen(b));
  const char *t = "[DEBUG] 12 text that ends twice\n\n";
  slog_count_lines(&c, t, strlen(t));
  const char *odd = "P|1\n|\nR\n";
  slog_count_lines(&c, odd, strlen(odd));
  slog_count_lines(&c, "", 0);
  assert(c.r == 1 && c.d == 1 && c.v == 1 && c.s == 1 && c.t == 1 && c.h == 1 && c.text == 5);
}

int main(void) {
  test_counts_lines();
  test_masks_public_ipv4_with_stable_labels();
  test_keeps_private_and_special_ipv4();
  test_leaves_non_addresses_alone();
  test_masks_global_ipv6();
  test_table_overflow_still_masks();
  test_ring_push_wrap_and_refuse();
  test_cut_at_line_end();
  test_file_name();
  test_part_and_space_rules();
  printf("slog_tests: all passed\n");
  return 0;
}
