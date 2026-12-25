// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native (non-Vita) tests for the Connecting screen's rules in vita/src/ui/ui_connecting_flow.c
// (VitaPlay 0.1.29): the three steps, the route's words and the tips.

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ui/ui_connecting_flow.h"

/** Every stage the connection reports falls in a step, and a route's stages never go back. */
static void test_each_stage_has_its_step(void) {
  assert(ui_connecting_step(UI_CONNECTION_STAGE_LOOKING) == 0);
  assert(ui_connecting_step(UI_CONNECTION_STAGE_WAKING) == 0);
  assert(ui_connecting_step(UI_CONNECTION_STAGE_PSN_AUTH) == 0);
  assert(ui_connecting_step(UI_CONNECTION_STAGE_PSN_CREATE_SESSION) == 0);
  assert(ui_connecting_step(UI_CONNECTION_STAGE_CONNECTING) == 1);
  assert(ui_connecting_step(UI_CONNECTION_STAGE_PSN_PUNCH_CTRL) == 1);
  assert(ui_connecting_step(UI_CONNECTION_STAGE_PSN_PUNCH_DATA) == 1);
  assert(ui_connecting_step(UI_CONNECTION_STAGE_STARTING_STREAM) == 2);
  static const UIConnectionStage LOCAL[] = {UI_CONNECTION_STAGE_WAKING,
                                            UI_CONNECTION_STAGE_CONNECTING,
                                            UI_CONNECTION_STAGE_STARTING_STREAM};
  static const UIConnectionStage PSN[] = {
      UI_CONNECTION_STAGE_PSN_AUTH, UI_CONNECTION_STAGE_PSN_CREATE_SESSION,
      UI_CONNECTION_STAGE_PSN_PUNCH_CTRL, UI_CONNECTION_STAGE_STARTING_STREAM};
  for (int i = 1; i < 3; i++)
    assert(ui_connecting_step(LOCAL[i]) >= ui_connecting_step(LOCAL[i - 1]));
  for (int i = 1; i < 4; i++)
    assert(ui_connecting_step(PSN[i]) >= ui_connecting_step(PSN[i - 1]));
}

static void test_words(void) {
  assert(strcmp(ui_connecting_step_title(0, true), "Finding your PS5") == 0);
  assert(strcmp(ui_connecting_step_title(0, false), "Finding your PS4") == 0);
  assert(strcmp(ui_connecting_step_title(1, true), "Opening the link") == 0);
  assert(strcmp(ui_connecting_step_title(2, true), "Starting the picture") == 0);
  assert(strcmp(ui_connecting_step_detail(UI_CONNECTION_STAGE_WAKING, HOST_ROUTE_LOCAL),
                "Waking it up") == 0);
  assert(strcmp(ui_connecting_step_detail(UI_CONNECTION_STAGE_CONNECTING, HOST_ROUTE_DIRECT),
                "Direct link") == 0);
  assert(ui_connecting_step_detail(UI_CONNECTION_STAGE_CONNECTING, HOST_ROUTE_AUTO)[0] == '\0');
  /* The long route says so before the player wonders. */
  assert(strstr(ui_connecting_route_line(HOST_ROUTE_PSN, false), "minute"));
  assert(strstr(ui_connecting_route_line(HOST_ROUTE_LOCAL, true), "rest mode"));
}

static void test_tips_turn(void) {
  const int n = ui_connecting_tip_count();
  assert(n >= 3);
  for (int i = 0; i < n; i++) {
    assert(ui_connecting_tip((uint32_t)i)[0]);
    assert(ui_connecting_tip((uint32_t)i) == ui_connecting_tip((uint32_t)(i + n)));
    assert(i == 0 || ui_connecting_tip((uint32_t)i) != ui_connecting_tip((uint32_t)(i - 1)));
  }
}

int main(void) {
  test_each_stage_has_its_step();
  test_words();
  test_tips_turn();
  printf("ui_connecting_flow tests passed\n");
  return 0;
}
