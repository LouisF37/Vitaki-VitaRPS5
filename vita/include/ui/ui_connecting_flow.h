/**
 * @file ui_connecting_flow.h
 * @brief Pure rules for the Connecting screen (VitaPlay 0.1.30): the three steps a player reads,
 *        which one is current, the route and the tip
 *
 * The connection reports nine stages (ui_connection_stage.h); a player needs three. "Finding your
 * PS5" covers looking for it, waking it and asking PlayStation for it; "Opening the link" the hole
 * punch and the session request; "Starting the picture" the rest. When a route fails and the next
 * one starts, the steps begin again and the words at the right say which route it is.
 *
 * No Vita dependency: test/ui_connecting_flow_tests.c.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "route_plan.h"
#include "ui/ui_connection_stage.h"

#define UI_CONNECTING_STEPS 3

/** ui_connecting_step() - The step (0 to 2) that is current while the connection is at @stage. */
int ui_connecting_step(UIConnectionStage stage);

/** ui_connecting_step_title() - "Finding your PS5", "Opening the link", "Starting the picture". */
const char *ui_connecting_step_title(int step, bool ps5);

/** ui_connecting_step_detail() - The words at the right of the current step: "Waking it up" while
 * the console wakes, else the route. */
const char *ui_connecting_step_detail(UIConnectionStage stage, HostRoute route);

/** ui_connecting_route_line() - The line under the console's name: how VitaPlay is going there, and
 * how long it can take. */
const char *ui_connecting_route_line(HostRoute route, bool waking);

/** ui_connecting_tip() - A tip to read while waiting; @serial (the number of the connection) turns
 * them. */
const char *ui_connecting_tip(uint32_t serial);
int ui_connecting_tip_count(void);
