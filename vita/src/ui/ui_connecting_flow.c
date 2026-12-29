/**
 * @file ui_connecting_flow.c
 * @brief Pure rules for the Connecting screen (see ui_connecting_flow.h)
 */

#include "ui/ui_connecting_flow.h"

int ui_connecting_step(UIConnectionStage stage) {
  switch (stage) {
    case UI_CONNECTION_STAGE_CONNECTING:
    case UI_CONNECTION_STAGE_PSN_PUNCH_CTRL:
    case UI_CONNECTION_STAGE_PSN_PUNCH_DATA:
    case UI_CONNECTION_STAGE_BUSY:
      return 1;
    case UI_CONNECTION_STAGE_STARTING_STREAM:
      return 2;
    default:
      return 0;
  }
}

const char *ui_connecting_step_title(int step, bool ps5) {
  switch (step) {
    case 0:
      return ps5 ? "Finding your PS5" : "Finding your PS4";
    case 1:
      return "Opening the link";
    default:
      return "Starting the picture";
  }
}

const char *ui_connecting_step_detail(UIConnectionStage stage, HostRoute route) {
  if (stage == UI_CONNECTION_STAGE_WAKING)
    return "Waking it up";
  if (stage == UI_CONNECTION_STAGE_BUSY)
    return "It is still ending the last session";
  return route == HOST_ROUTE_AUTO ? "" : route_label(route);
}

const char *ui_connecting_route_line(HostRoute route, bool waking) {
  switch (route) {
    case HOST_ROUTE_DIRECT:
      return waking ? "It is in rest mode: 10 to 30 s to wake up" : "Straight to your box at home";
    case HOST_ROUTE_PSN:
      return "Through PlayStation: up to a minute";
    default:
      return waking ? "It is in rest mode: 10 to 30 s to wake up" : "On your home network";
  }
}

static const char *const TIPS[] = {
    "L + R + Start, or three fingers on the screen, opens the menu during the game.",
    "Select + Start is the PS button. The stream menu has it too, with the touchpad click.",
    "The front screen is the touchpad. The rear one gives L2 and R2.",
    "Under 50 % of Wi-Fi signal the picture freezes more: come closer to the box.",
    "Picture less sharp than at the start? Stream menu, Restore full quality.",
    "Bluetooth shares the Wi-Fi's antenna: turn it off when nothing uses it.",
};

int ui_connecting_tip_count(void) {
  return (int)(sizeof(TIPS) / sizeof(TIPS[0]));
}

const char *ui_connecting_tip(uint32_t serial) {
  return TIPS[serial % (uint32_t)ui_connecting_tip_count()];
}
