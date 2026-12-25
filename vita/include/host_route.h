// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

/*
 * The routes to a console, Vita side (VitaPlay 0.1.30; the rules are in route_plan.h, the whole in
 * docs/design/psn.md "The routes"). host_stream() (host.c) goes through the plan on the connection
 * worker; when a session ends before its first picture, the UI thread starts the worker again for
 * the next route.
 */

#include <stdbool.h>
#include <stdint.h>

#include <chiaki/session.h>

#include "host.h"
#include "route_plan.h"

/** host_route_network() - Identity of the Wi-Fi the Vita is on, 0 when unknown (read once every
 * 3 s at most, any thread). */
uint32_t host_route_network(void);

/** host_route_address() - The console's Internet address, or "" (UI thread). */
const char *host_route_address(const VitaChiakiHost *host);

/** host_route_reachable_away() - Something can be tried when the console is not on this network:
 * its address is known, or PlayStation is ready for it (UI thread). */
bool host_route_reachable_away(const VitaChiakiHost *host);

/**
 * host_route_prepare() - Before the connection worker starts: build the plan for @host and empty
 * the report. @choice: the route the player asked for, or HOST_ROUTE_AUTO. UI thread.
 * Returns the first route, or HOST_ROUTE_AUTO when nothing can be tried (the report says why).
 */
HostRoute host_route_prepare(VitaChiakiHost *host, HostRoute choice);

/** host_route_repeat() - Prepare a plan of one route, the one of the connection that just ended: a
 * reconnection, a relaunch, a retry while the console is busy. */
void host_route_repeat(HostRoute route);

/** host_route_next() - Take the next route of the plan, or HOST_ROUTE_AUTO when it is over. */
HostRoute host_route_next(void);

/** host_route_again() - Put the route just taken back at the head of the plan. */
void host_route_again(void);

/** host_route_has_next() - The plan has another route. */
bool host_route_has_next(void);

/** host_route_note() - Record how a route went. */
void host_route_note(HostRoute route, RouteOutcome outcome);

/** host_route_cancel() / host_route_cancelled() - The player pressed Cancel while the worker had no
 * session yet: it stops at its next step, and a wait on PlayStation's servers ends at once. */
void host_route_cancel(void);
bool host_route_cancelled(void);

/** host_route_open_direct() - Worker: find the console at its Internet address, waking it when it
 * is in rest mode. @address receives the numeric address to connect to. */
RouteOutcome host_route_open_direct(VitaChiakiHost *host, char *address, size_t size);

/** host_route_open_saved() - Worker: the same at the address the console was saved with. */
RouteOutcome host_route_open_saved(VitaChiakiHost *host, char *address, size_t size);

/** host_route_learn_address() - Worker: PlayStation told us the console's public address. Kept for
 * the direct link; the UI thread writes it in the config (host_route_ui_tick()). */
void host_route_learn_address(const VitaChiakiHost *host, const char *address);

/** host_route_ui_tick() - UI thread, every loop: remember the route that shows a picture, and store
 * a learned address. */
void host_route_ui_tick(void);

/** host_route_post_failure() - Every route failed: open the failure card with the report. */
void host_route_post_failure(VitaChiakiHost *host);
