// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

/*
 * The console book (VitaPlay 0.1.29): what the player or VitaPlay noted about each console, kept by
 * console MAC in the config file so it survives a new pairing:
 *  - a name chosen on this Vita (Rename), shown in place of the console's own;
 *  - its address over the Internet, typed by the player or learned from a connection that went
 *    through PlayStation (docs/design/psn.md, "The routes").
 * And the route memory: on each Wi-Fi network, which route reached a console the last time.
 *
 * Pure data (no vita2d, no file access): test/console_book_tests.c.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <tomlc99/toml.h>

#include "route_plan.h"

#define CONSOLE_BOOK_MAX 16
#define CONSOLE_NAME_LEN 32    /* bytes, terminator included */
#define CONSOLE_ADDRESS_LEN 64 /* bytes, terminator included */

typedef struct console_note_t {
  uint8_t mac[6];
  char name[CONSOLE_NAME_LEN];       /* "" = the console's own name */
  char address[CONSOLE_ADDRESS_LEN]; /* "" = none known */
  bool address_typed;                /* typed by the player: never replaced by a learned one */
} ConsoleNote;

/* Networks remembered: the oldest entry makes room for a new one. */
#define ROUTE_MEMORY_MAX 24

typedef struct route_memory_entry_t {
  uint8_t mac[6];
  uint32_t network; /* route_network_id() of the Wi-Fi; its name is never stored */
  HostRoute route;
  bool direct_broken; /* the direct link answered here but brought no picture */
} RouteMemoryEntry;

typedef struct console_book_t {
  size_t count;
  ConsoleNote notes[CONSOLE_BOOK_MAX];
  size_t route_count;
  RouteMemoryEntry routes[ROUTE_MEMORY_MAX]; /* oldest first */
} ConsoleBook;

/** console_book_get() - The note of the console with this MAC, or NULL (also for a zero MAC). */
const ConsoleNote *console_book_get(const ConsoleBook *book, const uint8_t mac[6]);

/** console_book_set_name() - Name the console; "" gives back its own name. Quotes, backslashes and
 * control characters become spaces, blanks at both ends are dropped, and a name too long is cut
 * between two characters. False when the MAC is zero or the book is full. */
bool console_book_set_name(ConsoleBook *book, const uint8_t mac[6], const char *name);

/**
 * console_book_set_address() - Note the console's Internet address; "" forgets it.
 * @typed: the player typed it. A learned address (@typed false) never replaces a typed one.
 * Returns true when the book changed; every network then forgets that the direct link was broken.
 * An address that is neither an IPv4 address nor a host name
 * (letters, digits, dots and hyphens) is refused.
 */
bool console_book_set_address(ConsoleBook *book, const uint8_t mac[6], const char *address,
                              bool typed);

/** console_book_address_ok() - Whether @address can be stored (see above). */
bool console_book_address_ok(const char *address);

/** console_book_forget() - Drop everything about the console (Remove this console). */
void console_book_forget(ConsoleBook *book, const uint8_t mac[6]);

/** route_network_id() - Identity of a Wi-Fi network from its name (FNV-1a); 0 for no name. */
uint32_t route_network_id(const char *ssid);

/** console_book_route() - The route that last reached the console on this network, or
 * HOST_ROUTE_AUTO when none is known. */
HostRoute console_book_route(const ConsoleBook *book, const uint8_t mac[6], uint32_t network);

/** console_book_direct_broken() - Whether the direct link answered on this network and then brought
 * no picture. A new address for the console clears it. */
bool console_book_direct_broken(const ConsoleBook *book, const uint8_t mac[6], uint32_t network);

/** console_book_note_route() - Remember both. Returns true when the book changed. */
bool console_book_note_route(ConsoleBook *book, const uint8_t mac[6], uint32_t network,
                             HostRoute route, bool direct_broken);

/** console_book_parse() / console_book_serialize() - [[console_notes]] and [[console_routes]] of
 * the config file. Bad entries are skipped. */
void console_book_parse(ConsoleBook *book, toml_table_t *parsed);
void console_book_serialize(FILE *fp, const ConsoleBook *book);
