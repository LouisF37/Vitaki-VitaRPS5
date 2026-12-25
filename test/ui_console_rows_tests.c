// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for vita/src/ui/ui_console_rows.c: which Options rows a console offers and what the
// search for new consoles says. Run with ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "ui/ui_console_rows.h"

/** The rows of mock-up 11, in order; the last one removes the console. Without a MAC there is nothing
 * to keep a name, an address or an icon under; during the cooldown nothing that connects. */
static void test_option_rows(void) {
  UiConsoleOptionRow rows[UI_CONSOLE_OPTION_ROWS_MAX];
  assert(ui_console_option_rows(UI_CONSOLE_READY, true, rows) == UI_CONSOLE_OPTION_ROWS_MAX);
  assert(rows[0].option == UI_CONSOLE_OPTION_CONNECT_VIA && !rows[0].disabled);
  assert(rows[1].option == UI_CONSOLE_OPTION_ADDRESS);
  assert(rows[2].option == UI_CONSOLE_OPTION_RENAME);
  assert(rows[3].option == UI_CONSOLE_OPTION_CHANGE_ICON);
  assert(rows[4].option == UI_CONSOLE_OPTION_REPAIR && !rows[4].disabled);
  assert(rows[5].option == UI_CONSOLE_OPTION_REMOVE);

  assert(ui_console_option_rows(UI_CONSOLE_READY, false, rows) == 3);
  assert(rows[1].option == UI_CONSOLE_OPTION_REPAIR && rows[2].option == UI_CONSOLE_OPTION_REMOVE);

  assert(ui_console_option_rows(UI_CONSOLE_COOLDOWN, true, rows) == UI_CONSOLE_OPTION_ROWS_MAX);
  assert(rows[0].disabled && rows[4].disabled && !rows[2].disabled && !rows[5].disabled);
}

/** Off wins over everything; found consoles show whatever the clock says; with none the search
 * reads "Searching..." only for the first UI_PAIR_SEARCH_MS, then "None". */
static void test_pair_phase_follows_discovery_and_the_clock(void) {
  assert(ui_console_rows_pair_phase(false, 3, 0) == UI_PAIR_PHASE_OFF);
  assert(ui_console_rows_pair_phase(false, 0, 99999) == UI_PAIR_PHASE_OFF);
  assert(ui_console_rows_pair_phase(true, 2, 99999) == UI_PAIR_PHASE_FOUND);
  assert(ui_console_rows_pair_phase(true, 0, 0) == UI_PAIR_PHASE_SEARCHING);
  assert(ui_console_rows_pair_phase(true, 0, UI_PAIR_SEARCH_MS - 1) == UI_PAIR_PHASE_SEARCHING);
  assert(ui_console_rows_pair_phase(true, 0, UI_PAIR_SEARCH_MS) == UI_PAIR_PHASE_NONE);
}

int main(void) {
  test_option_rows();
  test_pair_phase_follows_discovery_and_the_clock();
  printf("ui_console_rows_tests: all passed\n");
  return 0;
}
