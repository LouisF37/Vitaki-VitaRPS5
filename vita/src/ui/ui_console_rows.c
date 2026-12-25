/**
 * @file ui_console_rows.c
 * @brief Pure rules for the Consoles list (see ui_console_rows.h)
 */

#include "ui/ui_console_rows.h"

int ui_console_option_rows(UiConsoleStatus status, bool has_mac,
                           UiConsoleOptionRow out[UI_CONSOLE_OPTION_ROWS_MAX]) {
  int n = 0;
  const bool cooldown = status == UI_CONSOLE_COOLDOWN;
  out[n++] = (UiConsoleOptionRow){UI_CONSOLE_OPTION_CONNECT_VIA, cooldown};
  if (has_mac) {
    out[n++] = (UiConsoleOptionRow){UI_CONSOLE_OPTION_ADDRESS, false};
    out[n++] = (UiConsoleOptionRow){UI_CONSOLE_OPTION_RENAME, false};
    out[n++] = (UiConsoleOptionRow){UI_CONSOLE_OPTION_CHANGE_ICON, false};
  }
  out[n++] = (UiConsoleOptionRow){UI_CONSOLE_OPTION_REPAIR, cooldown};
  out[n++] = (UiConsoleOptionRow){UI_CONSOLE_OPTION_REMOVE, false};
  return n;
}

UiPairPhase ui_console_rows_pair_phase(bool discovery_running, int found, uint32_t elapsed_ms) {
  if (!discovery_running)
    return UI_PAIR_PHASE_OFF;
  if (found > 0)
    return UI_PAIR_PHASE_FOUND;
  return elapsed_ms < UI_PAIR_SEARCH_MS ? UI_PAIR_PHASE_SEARCHING : UI_PAIR_PHASE_NONE;
}
