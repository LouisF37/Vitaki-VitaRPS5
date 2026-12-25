/**
 * @file ui_console_cards.c
 * @brief Console card rendering and state management
 *
 * Data source for the Home console list: host mapping, the cached and sorted console list and the
 * selected console. Drawing lives in
 * ui_home.c / ui_xmb_list.c.
 */

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <psp2/kernel/processmgr.h>

#include "ui/ui_internal.h"
#include "ui/ui_console_cards.h"
#include "ui/ui_console_rows.h"
#include "ui/ui_console_status.h"
#include "ui/ui_text.h"
#include "context.h"
#include "host.h"
#include "host_route.h"

// ============================================================================
// Local State
// ============================================================================

/** Currently selected console card index */
static int selected_console_index = 0;

/** Console card cache to prevent flickering during discovery updates */
static ConsoleCardCache card_cache = {0};

/** Set by ui_cards_mark_dirty() (called from host_storage.c/discovery.c/psn_remote.c on host
 * removal) to force the next ui_cards_update_cache() call to bypass the throttle. Writers just
 * do a plain `cards_dirty = true;` (safe: a single-word store is atomic on Vita's Cortex-A9,
 * matching the project's existing volatile-flag pattern, e.g. frame_ready_for_display in
 * video.c); the single reader in ui_cards_update_cache() consumes it via
 * __atomic_exchange_n(..., __ATOMIC_SEQ_CST) so its read-and-clear can't drop a concurrent
 * mark_dirty() call. `volatile` is kept alongside the atomic builtin -- redundant here since
 * the exchange already forces a real memory access, but harmless and keeps this flag visually
 * consistent with the rest of the file's volatile cross-thread flags. */
static volatile bool cards_dirty = false;

// ============================================================================
// Initialization
// ============================================================================

void ui_cards_init(void) {
  selected_console_index = 0;
  memset(&card_cache, 0, sizeof(card_cache));
  cards_dirty = false;
}

// ============================================================================
// Host Mapping
// ============================================================================

bool ui_cards_reachable_away(const ConsoleCardInfo *card) {
  return card->is_away && (card->is_saved || host_route_reachable_away(card->host));
}

UiConsoleState ui_cards_classify(const ConsoleCardInfo *card, bool cooldown,
                                 UiConsoleMessage message) {
  return ui_console_classify(card->is_registered, card->is_discovered,
                             card->state == CONSOLE_CARD_STATE_STANDBY,
                             ui_cards_reachable_away(card), cooldown, message);
}

UiConsoleMessage ui_cards_message(const ConsoleCardInfo *card) {
  const VitaChiakiHost *host = card->host;
  if (!host)
    return UI_CONSOLE_MESSAGE_NONE;
  return ui_console_message_class(host->status_hint, host->status_hint_is_error,
                                  host->status_hint_expire_us, sceKernelGetProcessTimeWide());
}

void ui_cards_map_host(VitaChiakiHost *host, ConsoleCardInfo *card) {
  if (!host || !card)
    return;

  bool discovered = (host->type & DISCOVERED) && (host->discovery_state);
  bool registered = host->type & REGISTERED;
  bool at_rest =
      discovered && host->discovery_state_snapshot == CHIAKI_DISCOVERY_HOST_STATE_STANDBY;

  /* Read only the inline snapshot fields the discovery thread snprintf's in place --
   * never discovery_state->host_name/host_addr or registered_state->server_nickname,
   * which are upstream heap structs another thread can free/re-strdup concurrently. */
  const char *label = host_label(host);
  snprintf(card->name, sizeof(card->name), "%s", label[0] ? label : "Unknown");
  snprintf(card->ip_address, sizeof(card->ip_address), "%s", host->hostname);

  if (discovered && !at_rest) {
    card->status = 0;  // Available
    card->state = CONSOLE_CARD_STATE_READY;
  } else if (at_rest) {
    card->status = 2;  // Connecting/Standby
    card->state = CONSOLE_CARD_STATE_STANDBY;
  } else {
    card->status = 1;  // Unavailable
    card->state = CONSOLE_CARD_STATE_UNKNOWN;
  }

  card->is_registered = registered;
  card->is_discovered = discovered;
  card->host = host;
  card->is_away = !discovered;
  card->is_saved = !discovered && (host->type & MANUALLY_ADDED) && host->hostname[0];
}

// ============================================================================
// Cache Management
// ============================================================================

void ui_cards_mark_dirty(void) {
  cards_dirty = true;
}

static bool mac_is_zero(const uint8_t mac[6]) {
  for (int i = 0; i < 6; i++)
    if (mac[i])
      return false;
  return true;
}

void ui_cards_update_cache(bool force_update) {
  uint64_t current_time = sceKernelGetProcessTimeWide();

  /* Atomically consume-and-clear the dirty flag now, before the rebuild loop below reads
   * context.hosts[] -- not after the rebuild completes. A plain read-then-clear ("bool
   * was_dirty = cards_dirty; cards_dirty = false;") has a window between the two statements:
   * a ui_cards_mark_dirty() call from another thread landing in that window would be silently
   * clobbered by the unconditional `= false` write, losing the removal until the next 10s
   * throttle window. __atomic_exchange_n reads and clears in one indivisible step, so any
   * ui_cards_mark_dirty() call is either captured in was_dirty here, or happens strictly after
   * the exchange and leaves cards_dirty true for the next ui_cards_update_cache() call to pick
   * up -- no mutation is ever lost. */
  bool was_dirty = __atomic_exchange_n(&cards_dirty, false, __ATOMIC_SEQ_CST);

  // Only update cache if enough time has passed, or if forced/dirty
  if (!force_update && !was_dirty &&
      (current_time - card_cache.last_update_time) < CARD_CACHE_UPDATE_INTERVAL_US) {
    return;
  }

  /* Count current valid hosts */
  int num_hosts = 0;
  ConsoleCardInfo temp_cards[MAX_CONTEXT_HOSTS];

  for (int i = 0; i < MAX_CONTEXT_HOSTS; i++) {
    /* The entries of the PlayStation list are only read for their id (psn_remote.c): the console's
     * own card, below, stands for it. */
    if (context.hosts[i] && context.hosts[i]->source != VITA_HOST_SOURCE_PSN_REMOTE) {
      ConsoleCardInfo temp = {0};
      ui_cards_map_host(context.hosts[i], &temp);
      /* Home lists paired consoles only; unpaired ones live in the Pair new device popup. */
      if (!temp.is_registered)
        continue;
      temp_cards[num_hosts] = temp;
      num_hosts++;
    }
  }

  /* A paired console that is not on this network has its card too, so Home never says "No console
   * yet" for a Vita that has one. A card is listed already when one has its MAC or its name, so an
   * old registration of a console found under the same name, or a second registration of the same
   * name, adds no card (0.1.26 showed two "Not found" beside the real one). */
  for (size_t r = 0; r < context.config.num_registered_hosts && num_hosts < MAX_CONTEXT_HOSTS;
       r++) {
    VitaChiakiHost *reg = context.config.registered_hosts[r];
    if (!reg)
      continue;
    ConsoleCardInfo temp = {0};
    ui_cards_map_host(reg, &temp);
    bool listed = false;
    for (int i = 0; i < num_hosts && !listed; i++) {
      const VitaChiakiHost *h = temp_cards[i].host;
      const bool mac_known = !mac_is_zero(reg->server_mac) && !mac_is_zero(h->server_mac);
      if ((mac_known && memcmp(h->server_mac, reg->server_mac, 6) == 0) ||
          strcmp(temp_cards[i].name, temp.name) == 0)
        listed = true;
    }
    if (listed)
      continue;
    temp.is_registered = true;
    temp_cards[num_hosts++] = temp;
  }

  /* Stable insertion sort: paired consoles first, then by name (ui_console_order_before). */
  for (int i = 1; i < num_hosts; i++) {
    ConsoleCardInfo key = temp_cards[i];
    int j = i - 1;
    while (j >= 0 && ui_console_order_before(key.is_registered, key.name,
                                             temp_cards[j].is_registered, temp_cards[j].name)) {
      temp_cards[j + 1] = temp_cards[j];
      j--;
    }
    temp_cards[j + 1] = key;
  }

  /* Update cache — allow 0 results when
   * this rebuild was explicitly requested (force_update) or triggered by a dirty-flagged
   * host removal (was_dirty). Without those two, a removal that empties the list would hit
   * neither condition below, so the write (and last_update_time) would be skipped and the
   * stale, now-empty-list-worthy cache would keep re-triggering a rebuild every frame
   * instead of converging. Bare `num_hosts > 0` stays as the unforced throttle path so
   * ordinary polling doesn't flicker the grid to empty on a transient zero-host read. */
  if (num_hosts > 0 || force_update || was_dirty) {
    card_cache.num_cards = num_hosts;
    if (num_hosts > 0)
      memcpy(card_cache.cards, temp_cards, sizeof(ConsoleCardInfo) * num_hosts);
    card_cache.last_update_time = current_time;

    /* Clamp selection to valid range */
    if (card_cache.num_cards == 0) {
      selected_console_index = 0;
    } else if (selected_console_index >= card_cache.num_cards) {
      selected_console_index = card_cache.num_cards - 1;
    }
  }
}

// ============================================================================
// Selection & State Accessors
// ============================================================================

int ui_cards_get_selected_index(void) {
  return selected_console_index;
}

void ui_cards_set_selected_index(int index) {
  if (card_cache.num_cards == 0) {
    selected_console_index = 0;
    return;
  }
  if (index < 0)
    index = 0;
  if (index >= card_cache.num_cards)
    index = card_cache.num_cards - 1;
  selected_console_index = index;
}

int ui_cards_get_count(void) {
  return card_cache.num_cards;
}

ConsoleCardInfo *ui_cards_get_card(int index) {
  if (index < 0 || index >= card_cache.num_cards)
    return NULL;
  return &card_cache.cards[index];
}
