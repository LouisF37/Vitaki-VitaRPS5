// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* What is known about each console, and which route worked where (see console_book.h). */

#include "console_book.h"
#include "toml_write.h"

#include <stdlib.h>
#include <string.h>

#define MAC_BYTES 6

static bool mac_is_zero(const uint8_t mac[MAC_BYTES]) {
  for (int i = 0; i < MAC_BYTES; i++)
    if (mac[i])
      return false;
  return true;
}

static int find_note(const ConsoleBook *book, const uint8_t mac[MAC_BYTES]) {
  for (size_t i = 0; i < book->count; i++)
    if (memcmp(book->notes[i].mac, mac, MAC_BYTES) == 0)
      return (int)i;
  return -1;
}

const ConsoleNote *console_book_get(const ConsoleBook *book, const uint8_t mac[MAC_BYTES]) {
  if (!book || !mac || mac_is_zero(mac))
    return NULL;
  const int i = find_note(book, mac);
  return i < 0 ? NULL : &book->notes[i];
}

/* The console's note, made when it has none; NULL when the book is full or the MAC is zero. */
static ConsoleNote *note_for(ConsoleBook *book, const uint8_t mac[MAC_BYTES]) {
  if (!book || !mac || mac_is_zero(mac))
    return NULL;
  int i = find_note(book, mac);
  if (i < 0) {
    if (book->count >= CONSOLE_BOOK_MAX)
      return NULL;
    i = (int)book->count++;
    memset(&book->notes[i], 0, sizeof(book->notes[i]));
    memcpy(book->notes[i].mac, mac, MAC_BYTES);
  }
  return &book->notes[i];
}

/* A note that holds nothing any more leaves the book. */
static void drop_if_empty(ConsoleBook *book, ConsoleNote *note) {
  if (note->name[0] || note->address[0])
    return;
  const size_t i = (size_t)(note - book->notes);
  memmove(&book->notes[i], &book->notes[i + 1], (book->count - i - 1) * sizeof(book->notes[0]));
  book->count--;
}

/* Copy @src into @dst (@size bytes) without what the config file or a line of text cannot hold. */
static void clean_name(char *dst, size_t size, const char *src) {
  while (*src == ' ')
    src++;
  size_t n = 0;
  while (*src && n + 1 < size) {
    const unsigned char c = (unsigned char)*src++;
    dst[n++] = (c < 0x20 || c == 0x7f || c == '"' || c == '\\') ? ' ' : (char)c;
  }
  /* Cut in the middle of a UTF-8 character: drop its first bytes. */
  if (*src && ((unsigned char)*src & 0xc0) == 0x80) {
    while (n > 0 && ((unsigned char)dst[n - 1] & 0xc0) == 0x80)
      n--;
    if (n > 0)
      n--;
  }
  while (n > 0 && dst[n - 1] == ' ')
    n--;
  dst[n] = '\0';
}

bool console_book_set_name(ConsoleBook *book, const uint8_t mac[MAC_BYTES], const char *name) {
  ConsoleNote *note = note_for(book, mac);
  if (!note)
    return false;
  clean_name(note->name, sizeof(note->name), name ? name : "");
  drop_if_empty(book, note);
  return true;
}

bool console_book_address_ok(const char *address) {
  if (!address || !address[0] || strlen(address) >= CONSOLE_ADDRESS_LEN)
    return false;
  bool dot = false;
  for (const char *p = address; *p; p++) {
    const char c = *p;
    const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    c == '.' || c == '-';
    if (!ok)
      return false;
    if (c == '.') {
      if (p == address || p[1] == '\0' || p[1] == '.')
        return false;
      dot = true;
    }
  }
  if (!dot)
    return false;
  /* Only digits and dots: it must be a whole IPv4 address. */
  if (strspn(address, "0123456789.") == strlen(address)) {
    int parts = 0;
    for (const char *p = address; *p;) {
      char *end = NULL;
      const long v = strtol(p, &end, 10);
      if (end == p || end - p > 3 || v < 0 || v > 255)
        return false;
      parts++;
      p = *end == '.' ? end + 1 : end;
    }
    return parts == 4;
  }
  return true;
}

bool console_book_set_address(ConsoleBook *book, const uint8_t mac[MAC_BYTES], const char *address,
                              bool typed) {
  if (!address)
    address = "";
  if (address[0] && !console_book_address_ok(address))
    return false;
  const ConsoleNote *known = console_book_get(book, mac);
  if (!typed && (!address[0] || (known && known->address_typed && known->address[0])))
    return false;
  if (!known && !address[0])
    return false;
  if (known && strcmp(known->address, address) == 0 && known->address_typed == typed)
    return false;
  ConsoleNote *note = note_for(book, mac);
  if (!note)
    return false;
  snprintf(note->address, sizeof(note->address), "%s", address);
  note->address_typed = typed && address[0];
  drop_if_empty(book, note);
  for (size_t r = 0; r < book->route_count; r++)
    if (memcmp(book->routes[r].mac, mac, MAC_BYTES) == 0)
      book->routes[r].direct_broken = false;
  return true;
}

void console_book_forget(ConsoleBook *book, const uint8_t mac[MAC_BYTES]) {
  if (!book || !mac)
    return;
  const int i = find_note(book, mac);
  if (i >= 0) {
    book->notes[i].name[0] = '\0';
    book->notes[i].address[0] = '\0';
    drop_if_empty(book, &book->notes[i]);
  }
  size_t kept = 0;
  for (size_t r = 0; r < book->route_count; r++)
    if (memcmp(book->routes[r].mac, mac, MAC_BYTES) != 0)
      book->routes[kept++] = book->routes[r];
  book->route_count = kept;
}

uint32_t route_network_id(const char *ssid) {
  if (!ssid || !ssid[0])
    return 0;
  uint32_t h = 2166136261u;
  for (const char *p = ssid; *p; p++) {
    h ^= (unsigned char)*p;
    h *= 16777619u;
  }
  return h ? h : 1u;
}

static int find_route(const ConsoleBook *book, const uint8_t mac[MAC_BYTES], uint32_t network) {
  for (size_t i = 0; i < book->route_count; i++)
    if (book->routes[i].network == network && memcmp(book->routes[i].mac, mac, MAC_BYTES) == 0)
      return (int)i;
  return -1;
}

HostRoute console_book_route(const ConsoleBook *book, const uint8_t mac[MAC_BYTES],
                             uint32_t network) {
  if (!book || !mac || mac_is_zero(mac) || network == 0)
    return HOST_ROUTE_AUTO;
  const int i = find_route(book, mac, network);
  return i < 0 ? HOST_ROUTE_AUTO : book->routes[i].route;
}

bool console_book_direct_broken(const ConsoleBook *book, const uint8_t mac[MAC_BYTES],
                                uint32_t network) {
  if (!book || !mac || mac_is_zero(mac) || network == 0)
    return false;
  const int i = find_route(book, mac, network);
  return i >= 0 && book->routes[i].direct_broken;
}

bool console_book_note_route(ConsoleBook *book, const uint8_t mac[MAC_BYTES], uint32_t network,
                             HostRoute route, bool direct_broken) {
  if (!book || !mac || mac_is_zero(mac) || network == 0 || route <= HOST_ROUTE_AUTO ||
      route >= HOST_ROUTE_COUNT)
    return false;
  const int i = find_route(book, mac, network);
  if (i >= 0) {
    if (book->routes[i].route == route && book->routes[i].direct_broken == direct_broken)
      return false;
    book->routes[i].route = route;
    book->routes[i].direct_broken = direct_broken;
    return true;
  }
  if (book->route_count >= ROUTE_MEMORY_MAX) {
    memmove(&book->routes[0], &book->routes[1], (ROUTE_MEMORY_MAX - 1) * sizeof(book->routes[0]));
    book->route_count = ROUTE_MEMORY_MAX - 1;
  }
  RouteMemoryEntry *e = &book->routes[book->route_count++];
  memcpy(e->mac, mac, MAC_BYTES);
  e->network = network;
  e->route = route;
  e->direct_broken = direct_broken;
  return true;
}

/* ============================================================================
 * Config file
 * ============================================================================ */

static int hex_digit(char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  return -1;
}

/* The entry's "mac" (12 hex digits); false when it is missing, malformed or zero. */
static bool read_mac(toml_table_t *entry, uint8_t mac[MAC_BYTES]) {
  toml_datum_t d = toml_string_in(entry, "mac");
  if (!d.ok)
    return false;
  bool ok = strlen(d.u.s) == MAC_BYTES * 2;
  for (int i = 0; ok && i < MAC_BYTES; i++) {
    const int hi = hex_digit(d.u.s[i * 2]), lo = hex_digit(d.u.s[i * 2 + 1]);
    ok = hi >= 0 && lo >= 0;
    if (ok)
      mac[i] = (uint8_t)((hi << 4) | lo);
  }
  free(d.u.s);
  return ok && !mac_is_zero(mac);
}

void console_book_parse(ConsoleBook *book, toml_table_t *parsed) {
  memset(book, 0, sizeof(*book));
  toml_array_t *notes = toml_array_in(parsed, "console_notes");
  const int note_count = notes && toml_array_kind(notes) == 't' ? toml_array_nelem(notes) : 0;
  for (int i = 0; i < note_count; i++) {
    toml_table_t *entry = toml_table_at(notes, i);
    uint8_t mac[MAC_BYTES];
    if (!entry || !read_mac(entry, mac))
      continue;
    toml_datum_t d = toml_string_in(entry, "name");
    if (d.ok) {
      console_book_set_name(book, mac, d.u.s);
      free(d.u.s);
    }
    const toml_datum_t typed = toml_bool_in(entry, "address_typed");
    d = toml_string_in(entry, "address");
    if (d.ok) {
      console_book_set_address(book, mac, d.u.s, typed.ok && typed.u.b);
      free(d.u.s);
    }
  }
  toml_array_t *routes = toml_array_in(parsed, "console_routes");
  const int route_count = routes && toml_array_kind(routes) == 't' ? toml_array_nelem(routes) : 0;
  for (int i = 0; i < route_count; i++) {
    toml_table_t *entry = toml_table_at(routes, i);
    uint8_t mac[MAC_BYTES];
    if (!entry || !read_mac(entry, mac))
      continue;
    const toml_datum_t net = toml_int_in(entry, "network");
    const toml_datum_t route = toml_int_in(entry, "route");
    const toml_datum_t broken = toml_bool_in(entry, "direct_broken");
    if (net.ok && route.ok && net.u.i > 0 && net.u.i <= 0xffffffffLL && route.u.i > 0 &&
        route.u.i < HOST_ROUTE_COUNT)
      console_book_note_route(book, mac, (uint32_t)net.u.i, (HostRoute)route.u.i,
                              broken.ok && broken.u.b);
  }
}

static void write_mac(FILE *fp, const uint8_t mac[MAC_BYTES]) {
  fprintf(fp, "mac = \"%02x%02x%02x%02x%02x%02x\"\n", mac[0], mac[1], mac[2], mac[3], mac[4],
          mac[5]);
}

void console_book_serialize(FILE *fp, const ConsoleBook *book) {
  for (size_t i = 0; i < book->count; i++) {
    const ConsoleNote *n = &book->notes[i];
    fprintf(fp, "\n\n[[console_notes]]\n");
    write_mac(fp, n->mac);
    if (n->name[0])
      toml_write_string(fp, "name", n->name);
    if (n->address[0]) {
      toml_write_string(fp, "address", n->address);
      fprintf(fp, "address_typed = %s\n", n->address_typed ? "true" : "false");
    }
  }
  for (size_t i = 0; i < book->route_count; i++) {
    const RouteMemoryEntry *e = &book->routes[i];
    fprintf(fp, "\n\n[[console_routes]]\n");
    write_mac(fp, e->mac);
    fprintf(fp, "network = %u\nroute = %d\n", (unsigned)e->network, (int)e->route);
    if (e->direct_broken)
      fprintf(fp, "direct_broken = true\n");
  }
}
