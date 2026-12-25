// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for vita/src/console_book.c (VitaPlay 0.1.30): the name and the Internet address of
// each console, and the route that worked on each Wi-Fi. Run with ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "console_book.h"

static const uint8_t A[6] = {2, 0, 0, 0, 0, 1}, B[6] = {2, 0, 0, 0, 0, 2}, ZERO[6] = {0};

static const char *name_of(const ConsoleBook *b, const uint8_t mac[6]) {
  const ConsoleNote *n = console_book_get(b, mac);
  return n ? n->name : "";
}

static const char *address_of(const ConsoleBook *b, const uint8_t mac[6]) {
  const ConsoleNote *n = console_book_get(b, mac);
  return n ? n->address : "";
}

/* catches: a name that breaks the config file, one cut inside a character, or an empty note kept. */
static void test_names(void) {
  ConsoleBook b = {0};
  assert(!console_book_set_name(&b, ZERO, "x"));
  assert(console_book_set_name(&b, A, "  Living \"room\"\\\n "));
  assert(!strpbrk(name_of(&b, A), "\"\\\n") && name_of(&b, A)[0] == 'L');
  assert(name_of(&b, A)[strlen(name_of(&b, A)) - 1] != ' ');
  /* 20 two-byte characters: 40 bytes, cut at 31 or fewer, on a character. */
  assert(console_book_set_name(&b, B, "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9"
                                      "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9"
                                      "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9"));
  assert(strlen(name_of(&b, B)) == 30);
  assert(b.count == 2);
  assert(console_book_set_name(&b, A, "") && b.count == 1);
  for (int i = 0; i < CONSOLE_BOOK_MAX + 3; i++) {
    const uint8_t mac[6] = {4, 0, 0, 0, 0, (uint8_t)(i + 1)};
    console_book_set_name(&b, mac, "n");
  }
  assert(b.count == CONSOLE_BOOK_MAX);
}

/* catches: a learned address that replaces the one the player typed, or anything but an address or
 * a host name stored and later handed to the resolver. */
static void test_addresses(void) {
  ConsoleBook b = {0};
  assert(console_book_address_ok("203.0.113.7") && console_book_address_ok("home.example.net"));
  assert(!console_book_address_ok("") && !console_book_address_ok("a b.c"));
  assert(!console_book_address_ok("http://x.y") && !console_book_address_ok("999.1.1.1"));
  assert(console_book_set_address(&b, A, "203.0.113.7", false));
  assert(!console_book_set_address(&b, A, "203.0.113.7", false)); /* nothing changed */
  assert(console_book_set_address(&b, A, "203.0.113.8", false));
  assert(console_book_set_address(&b, A, "home.example.net", true));
  assert(!console_book_set_address(&b, A, "203.0.113.9", false));
  assert(strcmp(address_of(&b, A), "home.example.net") == 0);
  assert(console_book_set_address(&b, A, "", true) && address_of(&b, A)[0] == '\0');
  assert(console_book_set_address(&b, A, "203.0.113.9", false)); /* learned again after that */
}

static void test_routes(void) {
  ConsoleBook b = {0};
  const uint32_t home = route_network_id("Home"), away = route_network_id("Hotel");
  assert(home && away && home != away && route_network_id("") == 0 && route_network_id(NULL) == 0);
  assert(console_book_route(&b, A, home) == HOST_ROUTE_AUTO);
  assert(console_book_note_route(&b, A, away, HOST_ROUTE_PSN, false));
  assert(!console_book_note_route(&b, A, away, HOST_ROUTE_PSN, false));
  assert(console_book_note_route(&b, A, home, HOST_ROUTE_LOCAL, false));
  assert(console_book_route(&b, A, away) == HOST_ROUTE_PSN);
  assert(console_book_route(&b, B, away) == HOST_ROUTE_AUTO);
  assert(console_book_note_route(&b, A, away, HOST_ROUTE_DIRECT, false));
  assert(console_book_route(&b, A, away) == HOST_ROUTE_DIRECT);
  /* The direct link answered but brought no picture: kept until the console's address changes. */
  assert(!console_book_direct_broken(&b, A, away));
  assert(console_book_note_route(&b, A, away, HOST_ROUTE_PSN, true));
  assert(!console_book_note_route(&b, A, away, HOST_ROUTE_PSN, true));
  assert(console_book_direct_broken(&b, A, away));
  assert(!console_book_direct_broken(&b, A, home));
  assert(!console_book_direct_broken(&b, B, away));
  assert(console_book_set_address(&b, A, "203.0.113.77", false));
  assert(!console_book_direct_broken(&b, A, away));
  assert(console_book_route(&b, A, away) == HOST_ROUTE_PSN);
  assert(console_book_set_address(&b, A, "", true));
  /* Full: the oldest goes. */
  for (uint32_t i = 0; i < ROUTE_MEMORY_MAX; i++)
    assert(console_book_note_route(&b, B, 1000 + i, HOST_ROUTE_PSN, false));
  assert(b.route_count == ROUTE_MEMORY_MAX);
  assert(console_book_route(&b, A, home) == HOST_ROUTE_AUTO);
  assert(console_book_route(&b, B, 1000 + ROUTE_MEMORY_MAX - 1) == HOST_ROUTE_PSN);
  console_book_set_name(&b, B, "Bedroom");
  console_book_forget(&b, B);
  assert(b.route_count == 0 && b.count == 0);
}

/* catches: a book that does not come back from the config file as it was written. */
static void test_file(void) {
  ConsoleBook b = {0}, r = {0};
  console_book_set_name(&b, A, "Living room");
  console_book_set_address(&b, A, "home.example.net", true);
  console_book_set_address(&b, B, "203.0.113.9", false);
  console_book_note_route(&b, B, 0xFEDCBA98u, HOST_ROUTE_PSN, true);
  char *text = NULL;
  size_t size = 0;
  FILE *f = open_memstream(&text, &size);
  console_book_serialize(f, &b);
  fclose(f);
  char err[128];
  toml_table_t *t = toml_parse(text, err, sizeof(err));
  assert(t);
  console_book_parse(&r, t);
  toml_free(t);
  free(text);
  assert(r.count == 2 && strcmp(name_of(&r, A), "Living room") == 0);
  assert(console_book_get(&r, A)->address_typed && !console_book_get(&r, B)->address_typed);
  assert(strcmp(address_of(&r, B), "203.0.113.9") == 0);
  assert(console_book_route(&r, B, 0xFEDCBA98u) == HOST_ROUTE_PSN);
  assert(console_book_direct_broken(&r, B, 0xFEDCBA98u));

  char bad[] = "[[console_notes]]\nmac = \"zz\"\nname = \"x\"\n"
               "[[console_notes]]\nmac = \"020000000001\"\naddress = \"a b\"\n"
               "[[console_routes]]\nmac = \"020000000001\"\nnetwork = \"1\"\nroute = \"warp\"\n";
  ConsoleBook n = {0};
  t = toml_parse(bad, err, sizeof(err));
  assert(t);
  console_book_parse(&n, t);
  toml_free(t);
  assert(n.count == 0 && n.route_count == 0);
}

int main(void) {
  test_names();
  test_addresses();
  test_routes();
  test_file();
  printf("console_book_tests: all passed\n");
  return 0;
}
