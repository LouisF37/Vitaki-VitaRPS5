/**
 * @file ui_console_rows.h
 * @brief Pure rules for a console: what its Options offer, and what the search for new ones says
 *
 * No Vita dependency, so the rules can be checked natively (test/ui_console_rows_tests.c).
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "ui/ui_console_status.h"

/** How long after discovery starts, or after the pairing popup opens, "nothing found yet" still
 * reads "Searching..." (SPEC 3.1a, C29). */
#define UI_PAIR_SEARCH_MS 5000

/** What the Options column can do for a console (VitaPlay 0.1.29, mock-up 11). Connect is the large
 * button of the console's card, so it is not repeated here. */
typedef enum ui_console_option_t {
  UI_CONSOLE_OPTION_CONNECT_VIA = 0,
  UI_CONSOLE_OPTION_ADDRESS,
  UI_CONSOLE_OPTION_RENAME,
  UI_CONSOLE_OPTION_CHANGE_ICON,
  UI_CONSOLE_OPTION_REPAIR,
  UI_CONSOLE_OPTION_REMOVE,
} UiConsoleOption;

/** One row of the Options column. */
typedef struct ui_console_option_row_t {
  UiConsoleOption option;
  bool disabled;
} UiConsoleOptionRow;

/** Most rows ui_console_option_rows() returns. */
#define UI_CONSOLE_OPTION_ROWS_MAX 6

/**
 * ui_console_option_rows() - The Options rows for a console, in order.
 * @status:  The console's status.
 * @has_mac: The console has a MAC address, under which its name, address and icon are kept; without
 *           one they are not offered.
 * @out:     Receives the rows.
 *
 * Connect via and Pair again wait while the console releases the last session (cooldown).
 *
 * @return the number of rows
 */
int ui_console_option_rows(UiConsoleStatus status, bool has_mac,
                           UiConsoleOptionRow out[UI_CONSOLE_OPTION_ROWS_MAX]);

/** What the Pair new device item and its popup say about discovery (SPEC 3.1a, C29). */
typedef enum ui_pair_phase_t {
  UI_PAIR_PHASE_FOUND = 0,  ///< at least one unpaired console is listed
  UI_PAIR_PHASE_SEARCHING,  ///< none yet, and the search just started
  UI_PAIR_PHASE_NONE,       ///< none, and the search has had time to find some
  UI_PAIR_PHASE_OFF,        ///< Auto Discovery is not running
} UiPairPhase;

/**
 * ui_console_rows_pair_phase() - Which phase the item and the popup are in.
 * @discovery_running: Discovery is running.
 * @found:             Unpaired consoles listed.
 * @elapsed_ms:        Time since discovery started (the item) or since the popup opened.
 *
 * Off wins, then Found; with none, Searching holds for UI_PAIR_SEARCH_MS and then reads None.
 */
UiPairPhase ui_console_rows_pair_phase(bool discovery_running, int found, uint32_t elapsed_ms);
