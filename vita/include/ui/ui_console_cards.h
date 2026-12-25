/**
 * @file ui_console_cards.h
 * @brief Console list data for the Home screen
 *
 * - Card cache (paired consoles only, sorted by name) that prevents flicker
 *   during discovery updates
 * - Host-to-card mapping logic
 * - The selected console
 */

#pragma once

#include <stdbool.h>
#include "ui_console_status.h"
#include "ui_types.h"

// ============================================================================
// Initialization
// ============================================================================

/**
 * ui_cards_init() - Initialize console card system
 *
 * Sets up the card cache.
 * Call once during UI initialization.
 */
void ui_cards_init(void);

// ============================================================================
// Selection & State
// ============================================================================

/**
 * ui_cards_get_selected_index() - Get the currently selected card index
 *
 * Returns: Index of the selected console card (0-based)
 */
int ui_cards_get_selected_index(void);

/**
 * ui_cards_set_selected_index() - Set the selected card index
 * @index: New selected card index
 *
 * Clamps the index to the cache and records it as the selected console.
 */
void ui_cards_set_selected_index(int index);

/**
 * ui_cards_get_count() - Get the number of valid console cards
 *
 * Returns: Number of cards in the current cache
 */
int ui_cards_get_count(void);

// ============================================================================
// Cache Management
// ============================================================================

/**
 * ui_cards_update_cache() - Update the console card cache
 * @force_update: If true, bypass the 10-second throttle
 *
 * Refreshes the card cache from the global host list.
 * Normally throttled to every 10 seconds to prevent flickering during
 * discovery updates. Use force_update=true when a manual refresh is needed
 * (e.g., after host registration or deletion).
 */
void ui_cards_update_cache(bool force_update);

/**
 * ui_cards_mark_dirty() - Flag the card cache as stale
 *
 * Called by host-removal code paths outside the UI module (host_storage.c's
 * update_context_hosts(), discovery.c's remove_lost_discovered_hosts(),
 * psn_remote.c's remove_existing_psn_hosts()) after a host is freed/removed from
 * context.hosts[]. Makes the next ui_cards_update_cache() call rebuild immediately
 * instead of waiting out the normal CARD_CACHE_UPDATE_INTERVAL_US throttle, so a
 * removed host's card disappears within one frame rather than lingering up to 10s.
 * Safe to call from any thread: sets a single volatile bool.
 */
void ui_cards_mark_dirty(void);

/**
 * ui_cards_map_host() - Map a host to a console card
 * @host: Source host data
 * @card: Destination card info (output)
 *
 * Converts a VitaChiakiHost into a ConsoleCardInfo for the Home list.
 * Extracts name, IP, status, and state information from the host.
 */
void ui_cards_map_host(VitaChiakiHost *host, ConsoleCardInfo *card);

/**
 * ui_cards_get_card() - Get a cached card by position
 * @index: Position in the cache (sorted order)
 * Returns: Pointer to the card, or NULL if @index is out of range
 */
ConsoleCardInfo *ui_cards_get_card(int index);

/** ui_cards_reachable_away() - The console is not on this network and something can reach it: its
 * saved or Internet address, or PlayStation. */
bool ui_cards_reachable_away(const ConsoleCardInfo *card);

/**
 * ui_cards_classify() - The status of @card for Home (ui_console_classify()): ready also when it is
 * away and something can reach it, with the Internet route.
 */
UiConsoleState ui_cards_classify(const ConsoleCardInfo *card, bool cooldown,
                                 UiConsoleMessage message);

/**
 * ui_cards_message() - What the status message of a cached console counts as right now:
 * none (no message or expired), Error or Retrying (see ui_console_message_class()).
 */
UiConsoleMessage ui_cards_message(const ConsoleCardInfo *card);
