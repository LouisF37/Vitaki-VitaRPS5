// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* Pure helpers of the session log. See vita/include/slog.h. */

#include "slog.h"

#include <stdio.h>
#include <string.h>

void slog_ring_init(SlogRing *ring, uint8_t *buf, uint32_t cap) {
  ring->buf = buf;
  ring->cap = cap;
  ring->head = 0;
  ring->tail = 0;
}

uint32_t slog_ring_used(const SlogRing *ring) {
  return ring->head - ring->tail;
}

bool slog_ring_push(SlogRing *ring, const void *data, uint32_t len) {
  if (!ring->buf || len == 0)
    return len == 0;
  if (len > ring->cap - slog_ring_used(ring))
    return false;
  uint32_t mask = ring->cap - 1;
  uint32_t start = ring->head & mask;
  uint32_t first = ring->cap - start;
  if (first > len)
    first = len;
  memcpy(ring->buf + start, data, first);
  if (len > first)
    memcpy(ring->buf, (const uint8_t *)data + first, len - first);
  ring->head += len;
  return true;
}

void slog_count_lines(SlogCounts *counts, const char *data, size_t len) {
  size_t at = 0;
  while (at < len) {
    uint32_t *which = &counts->text;
    if (at + 1 < len && data[at + 1] == '|') {
      switch (data[at]) {
        case 'R':
          which = &counts->r;
          break;
        case 'D':
          which = &counts->d;
          break;
        case 'V':
          which = &counts->v;
          break;
        case 'S':
          which = &counts->s;
          break;
        case 'T':
          which = &counts->t;
          break;
        case 'H':
          which = &counts->h;
          break;
        default:
          break;
      }
    }
    (*which)++;
    const char *end = memchr(data + at, '\n', len - at);
    at = end ? (size_t)(end - data) + 1 : len;
  }
}

uint32_t slog_ring_copy_out(const SlogRing *ring, uint32_t tail, uint32_t avail, uint8_t *out,
                            uint32_t out_cap) {
  uint32_t n = avail < out_cap ? avail : out_cap;
  if (!ring->buf || n == 0)
    return 0;
  uint32_t mask = ring->cap - 1;
  uint32_t start = tail & mask;
  uint32_t first = ring->cap - start;
  if (first > n)
    first = n;
  memcpy(out, ring->buf + start, first);
  if (n > first)
    memcpy(out + first, ring->buf, n - first);
  return n;
}

uint32_t slog_cut_at_line_end(const uint8_t *data, uint32_t len) {
  while (len > 0 && data[len - 1] != '\n')
    len--;
  return len;
}

bool slog_ipv4_is_public(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
  (void)c;
  (void)d;
  if (a == 0 || a == 10 || a == 127)
    return false;
  if (a == 169 && b == 254)
    return false;
  if (a == 172 && b >= 16 && b <= 31)
    return false;
  if (a == 192 && b == 168)
    return false;
  if (a >= 224) /* multicast, reserved, broadcast */
    return false;
  return true;
}

static bool is_digit(char ch) {
  return ch >= '0' && ch <= '9';
}

static bool is_hex(char ch) {
  return is_digit(ch) || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
}

static bool is_alpha(char ch) {
  return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
}

static bool is_word(char ch) {
  return is_digit(ch) || is_alpha(ch) || ch == '_';
}

static int hex_value(char ch) {
  if (is_digit(ch))
    return ch - '0';
  if (ch >= 'a' && ch <= 'f')
    return ch - 'a' + 10;
  return ch - 'A' + 10;
}

/* Reads a dotted IPv4 address at in[i..len). On success returns its length and fills the octets;
 * returns 0 when the text there is not exactly an address (1.2.3, 1.2.3.4.5, 256.1.1.1, 1.2.3.4x).
 */
static size_t parse_ipv4(const char *in, size_t len, size_t i, uint8_t octets[4]) {
  size_t p = i;
  for (int part = 0; part < 4; part++) {
    if (part > 0) {
      if (p >= len || in[p] != '.')
        return 0;
      p++;
    }
    unsigned value = 0;
    size_t digits = 0;
    while (p < len && is_digit(in[p]) && digits < 4) {
      value = value * 10 + (unsigned)(in[p] - '0');
      p++;
      digits++;
    }
    if (digits == 0 || digits > 3 || value > 255)
      return 0;
    octets[part] = (uint8_t)value;
  }
  if (p < len) {
    char next = in[p];
    if (is_word(next))
      return 0;
    if (next == '.' && p + 1 < len && is_digit(in[p + 1]))
      return 0;
  }
  return p - i;
}

/* Reads an IPv6 address at in[i..len) whose first group is global unicast (2000::/3). Returns its
 * length, or 0 when the text there is not one (a clock time, a MAC address, a hex dump). */
static size_t parse_global_ipv6(const char *in, size_t len, size_t i) {
  size_t p = i;
  while (p < len && (is_hex(in[p]) || in[p] == ':'))
    p++;
  size_t n = p - i;
  if (n < 3 || n >= SLOG_IPV6_TEXT_MAX)
    return 0;
  if (p < len && (is_word(in[p]) || in[p] == '.'))
    return 0;
  int colons = 0;
  int double_colons = 0;
  int groups = 0;
  size_t group_len = 0;
  unsigned first_group = 0;
  bool first_done = false;
  for (size_t k = i; k < p; k++) {
    if (in[k] == ':') {
      colons++;
      if (k + 1 < p && in[k + 1] == ':') {
        if (k + 2 < p && in[k + 2] == ':')
          return 0;
        double_colons++;
      }
      if (group_len > 0) {
        groups++;
        first_done = true;
      }
      group_len = 0;
      continue;
    }
    if (++group_len > 4)
      return 0;
    if (!first_done)
      first_group = first_group * 16 + (unsigned)hex_value(in[k]);
  }
  if (group_len > 0)
    groups++;
  if (in[i] == ':' || colons < 2 || double_colons > 1 || groups > 8)
    return 0;
  if (double_colons == 0 && groups != 8)
    return 0;
  if (first_group < 0x2000 || first_group > 0x3fff)
    return 0;
  return n;
}

static void put(char *out, size_t out_cap, size_t *o, const char *src, size_t n) {
  if (*o >= out_cap)
    return;
  if (n > out_cap - *o)
    n = out_cap - *o;
  memcpy(out + *o, src, n);
  *o += n;
}

static void put_label(char *out, size_t out_cap, size_t *o, const char *kind, uint32_t index,
                      bool known) {
  char label[24];
  int n = known ? snprintf(label, sizeof(label), "%s-%u", kind, (unsigned)index)
                : snprintf(label, sizeof(label), "%s-x", kind);
  if (n > 0)
    put(out, out_cap, o, label, (size_t)n);
}

static uint32_t ipv4_label(SlogIpTable *table, uint32_t value, bool *known) {
  for (uint32_t k = 0; k < table->v4_count; k++) {
    if (table->v4[k] == value) {
      *known = true;
      return k + 1;
    }
  }
  if (table->v4_count < SLOG_IP_TABLE_MAX) {
    table->v4[table->v4_count++] = value;
    *known = true;
    return table->v4_count;
  }
  *known = false;
  return 0;
}

static uint32_t ipv6_label(SlogIpTable *table, const char *text, size_t n, bool *known) {
  char lower[SLOG_IPV6_TEXT_MAX];
  for (size_t k = 0; k < n; k++) {
    char ch = text[k];
    lower[k] = (ch >= 'A' && ch <= 'F') ? (char)(ch - 'A' + 'a') : ch;
  }
  lower[n] = '\0';
  for (uint32_t k = 0; k < table->v6_count; k++) {
    if (strcmp(table->v6[k], lower) == 0) {
      *known = true;
      return k + 1;
    }
  }
  if (table->v6_count < SLOG_IP_TABLE_MAX) {
    memcpy(table->v6[table->v6_count], lower, n + 1);
    table->v6_count++;
    *known = true;
    return table->v6_count;
  }
  *known = false;
  return 0;
}

size_t slog_mask_line(const char *in, size_t len, char *out, size_t out_cap, SlogIpTable *table) {
  size_t o = 0;
  size_t i = 0;
  while (i < len) {
    char ch = in[i];
    bool word_start = i == 0 || !(is_word(in[i - 1]) || in[i - 1] == '.');
    if (word_start && is_digit(ch)) {
      uint8_t oc[4];
      size_t n = parse_ipv4(in, len, i, oc);
      if (n > 0) {
        if (slog_ipv4_is_public(oc[0], oc[1], oc[2], oc[3])) {
          uint32_t value = ((uint32_t)oc[0] << 24) | ((uint32_t)oc[1] << 16) |
                           ((uint32_t)oc[2] << 8) | (uint32_t)oc[3];
          bool known = false;
          uint32_t index = ipv4_label(table, value, &known);
          put_label(out, out_cap, &o, "pub4", index, known);
          table->masked_total++;
        } else {
          put(out, out_cap, &o, in + i, n);
        }
        i += n;
        continue;
      }
    }
    if (word_start && in[i - (i > 0 ? 1 : 0)] != ':' && is_hex(ch)) {
      size_t n = parse_global_ipv6(in, len, i);
      if (n > 0) {
        bool known = false;
        uint32_t index = ipv6_label(table, in + i, n, &known);
        put_label(out, out_cap, &o, "pub6", index, known);
        table->masked_total++;
        i += n;
        continue;
      }
    }
    /* Copy the rest of a word in one go, so a long hex dump is not re-examined byte by byte. */
    size_t start = i;
    i++;
    if (is_word(ch)) {
      while (i < len && is_word(in[i]))
        i++;
    }
    put(out, out_cap, &o, in + start, i - start);
  }
  return o;
}

void slog_file_name(char *out, size_t out_cap, const char *dir, unsigned year, unsigned month,
                    unsigned day, unsigned hour, unsigned minute, unsigned second,
                    const char *version, unsigned part) {
  if (part <= 1)
    snprintf(out, out_cap, "%s/vitaplay-%04u-%02u-%02u_%02u-%02u-%02u-v%s.txt", dir, year, month,
             day, hour, minute, second, version);
  else
    snprintf(out, out_cap, "%s/vitaplay-%04u-%02u-%02u_%02u-%02u-%02u-v%s-part%u.txt", dir, year,
             month, day, hour, minute, second, version, part);
}

bool slog_needs_new_part(uint64_t written, uint32_t next_len, uint64_t limit) {
  return written > 0 && written + next_len > limit;
}

bool slog_space_ok(uint64_t free_bytes, uint64_t floor_bytes) {
  return free_bytes >= floor_bytes;
}
