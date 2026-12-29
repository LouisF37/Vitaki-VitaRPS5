// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

/*
 * Which ways to try to reach a console, and in which order (VitaPlay 0.1.30, docs/design/psn.md
 * "The routes"). One Connect button: VitaPlay tries the home network, then the direct link through
 * the ports opened on the box, then PlayStation's servers, and starts with what worked last on
 * this Wi-Fi. Pure: test/route_plan_tests.c.
 */

#include <stdbool.h>
#include <stddef.h>

typedef enum host_route_t {
  HOST_ROUTE_AUTO = 0, /* let VitaPlay choose */
  HOST_ROUTE_LOCAL,    /* the console answered on this network */
  HOST_ROUTE_DIRECT,   /* its Internet address, ports opened on its box */
  HOST_ROUTE_PSN,      /* through PlayStation's servers (hole punching) */
  HOST_ROUTE_COUNT
} HostRoute;

/* What the plan is made from. */
typedef struct route_facts_t {
  HostRoute choice;   /* what the player asked for; HOST_ROUTE_AUTO: Connect */
  bool local_seen;    /* found on this network now */
  bool local_saved;   /* not found, but saved with an address typed at pairing */
  bool has_address;   /* its Internet address is known */
  bool psn_ready;     /* signed in, Play over the Internet on, and a PS5 */
  bool direct_broken; /* on this Wi-Fi, the direct link answered but brought no picture */
} RouteFacts;

/* The longest plan: saved address, direct, PlayStation, direct again. */
#define ROUTE_PLAN_MAX 4

/**
 * route_plan_build() - The routes to try, in order; returns how many (0: nothing can be tried).
 *
 * A route chosen by the player stands alone, even when it is not ready: trying it says why. A
 * console on this network is reached there and nowhere else: another route would only come back to
 * the same box. One saved with an address (a console the search cannot see) is tried there first.
 * Away, the direct link comes before PlayStation (it answers or not within 3 s;
 * PlayStation takes up to a minute), even when it did not answer the last time: asking again costs
 * little and the box may have changed. Only a direct link that answered on this Wi-Fi and then
 * brought no picture (a port is missing), which takes long to fail, goes behind PlayStation. After
 * PlayStation comes the direct link again, because the attempt woke the console and told us its
 * address.
 */
int route_plan_build(const RouteFacts *facts, HostRoute out[ROUTE_PLAN_MAX]);

/** route_name() - "local", "direct", "psn" or "auto", for the logs. */
const char *route_name(HostRoute route);

/** route_label() - "Home network", "Direct link", "PlayStation" or "Automatic", for the player. */
const char *route_label(HostRoute route);

/** route_is_internet() - The bitrate away applies on this route. */
bool route_is_internet(HostRoute route);

/* Why a route did not work, in the few cases a player can act on. */
typedef enum route_outcome_t {
  ROUTE_NOT_TRIED = 0,
  ROUTE_NOT_HERE,       /* local: not on this network */
  ROUTE_NO_ADDRESS,     /* direct: no address known */
  ROUTE_NO_ANSWER,      /* nothing answered */
  ROUTE_ASLEEP,         /* direct: it is in rest mode and did not wake */
  ROUTE_REFUSED,        /* the console answered and refused the session */
  ROUTE_BLOCKED,        /* PlayStation: this network stops the direct packets */
  ROUTE_NOT_SIGNED_IN,  /* PlayStation: no sign-in, or it expired */
  ROUTE_PSN_WAIT,       /* PlayStation: Sony asks to wait before another try */
  ROUTE_PSN_FAILED,     /* PlayStation: another failure of its servers */
  ROUTE_PSN_NOT_LISTED, /* PlayStation: the console is not on the account */
  ROUTE_PS5_ONLY,       /* PlayStation: Sony's servers do this for a PS5 only */
  ROUTE_OUTCOME_COUNT
} RouteOutcome;

/** What was tried, for the failure card: one outcome per route. */
typedef struct route_report_t {
  RouteOutcome outcome[HOST_ROUTE_COUNT];
  int wait_s; /* with ROUTE_PSN_WAIT: how long Sony asked for */
} RouteReport;

/** route_outcome_text() - "Not here", "No answer", "Blocked by this Wi-Fi"... */
const char *route_outcome_text(RouteOutcome outcome);

/** The failure card's words, chosen from what each route answered. */
typedef struct route_failure_copy_t {
  const char *title;
  const char *advice;
  bool sign_in; /* offer Sign in rather than Connect via */
} RouteFailureCopy;

/** route_failure_copy() - Words for @report on a PS5 (@ps5) or a PS4. */
RouteFailureCopy route_failure_copy(const RouteReport *report, bool ps5);

/* What a console answers to a search ("SRCH * HTTP/1.1"): its state and its MAC address. */
typedef enum route_probe_state_t {
  ROUTE_PROBE_NONE = 0, /* no answer, or not one of a console */
  ROUTE_PROBE_READY,
  ROUTE_PROBE_STANDBY,
} RouteProbeState;

/**
 * route_probe_parse() - Read a console's answer.
 * @mac: receives the MAC of its "host-id" line, zero when it has none; may be NULL.
 */
RouteProbeState route_probe_parse(const char *text, size_t size, unsigned char mac[6]);

/** route_probe_has_name() - The answer comes from a console called @name (its "host-name" line). A
 * console can have been paired several times under one name, with other MAC addresses. */
bool route_probe_has_name(const char *text, size_t size, const char *name);
