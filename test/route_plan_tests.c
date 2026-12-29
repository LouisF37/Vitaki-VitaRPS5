// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for vita/src/route_plan.c (VitaPlay 0.1.30): which ways Connect tries and in which
// order, what a console's answer says, and the words of the failure card. Run with
// ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "route_plan.h"

static void check(RouteFacts f, int n, HostRoute a, HostRoute b, HostRoute c, HostRoute d) {
  const HostRoute want[ROUTE_PLAN_MAX] = {a, b, c, d};
  HostRoute got[ROUTE_PLAN_MAX];
  assert(route_plan_build(&f, got) == n);
  for (int i = 0; i < n; i++)
    assert(got[i] == want[i]);
}

/* catches: a console at home reached through the Internet, PlayStation's minute spent before the
 * direct link's seconds, or a plan that never comes back to the direct link once PlayStation has
 * woken the console and told its address. */
static void test_plan(void) {
  enum { L = HOST_ROUTE_LOCAL, D = HOST_ROUTE_DIRECT, S = HOST_ROUTE_PSN };
  check((RouteFacts){.local_seen = true, .has_address = true, .psn_ready = true}, 1, L, 0, 0, 0);
  check((RouteFacts){.has_address = true, .psn_ready = true}, 3, D, S, D, 0);
  check((RouteFacts){.has_address = true, .psn_ready = true, .direct_broken = true}, 2, S, D, 0, 0);
  check((RouteFacts){.has_address = true}, 1, D, 0, 0, 0);
  check((RouteFacts){.has_address = true, .direct_broken = true}, 1, D, 0, 0, 0); /* signed out since */
  check((RouteFacts){.psn_ready = true}, 2, S, D, 0, 0);
  check((RouteFacts){.local_saved = true, .has_address = true, .psn_ready = true}, 4, L, D, S, D);
  check((RouteFacts){0}, 0, 0, 0, 0, 0);
  /* The player's choice stands alone, ready or not. */
  check((RouteFacts){.choice = S, .local_seen = true}, 1, S, 0, 0, 0);
  check((RouteFacts){.choice = D}, 1, D, 0, 0, 0);
}

static void test_bitrate_side(void) {
  assert(!route_is_internet(HOST_ROUTE_LOCAL) && !route_is_internet(HOST_ROUTE_AUTO));
  assert(route_is_internet(HOST_ROUTE_DIRECT) && route_is_internet(HOST_ROUTE_PSN));
}

static RouteProbeState parse(const char *text, unsigned char mac[6]) {
  return route_probe_parse(text, strlen(text), mac);
}

/* catches: a console in rest mode taken for a ready one, another device's answer taken for the
 * console's, or a cut packet read past its end. */
static void test_probe(void) {
  static const unsigned char MAC[6] = {0x01, 0x23, 0x45, 0xAB, 0xCD, 0xEF};
  static const unsigned char NONE[6] = {0};
  unsigned char mac[6];
  assert(parse("HTTP/1.1 200 Ok\nhost-id:012345ABCDEF\nhost-type:PS5\n", mac) == ROUTE_PROBE_READY);
  assert(memcmp(mac, MAC, 6) == 0);
  assert(parse("HTTP/1.1 620 Server Standby\nhost-type:PS5\nhost-id:012345abcdef\n", mac) ==
         ROUTE_PROBE_STANDBY);
  assert(memcmp(mac, MAC, 6) == 0);
  assert(parse("HTTP/1.1 200 Ok\nx-host-id:012345ABCDEF\n", mac) == ROUTE_PROBE_READY);
  assert(memcmp(mac, NONE, 6) == 0);
  assert(parse("HTTP/1.1 200 Ok\nhost-id:012345ABCDE", mac) == ROUTE_PROBE_READY);
  assert(memcmp(mac, NONE, 6) == 0);
  assert(parse("HTTP/1.1 404 Not Found\n", mac) == ROUTE_PROBE_NONE);
  assert(parse("SRCH * HTTP/1.1\n", mac) == ROUTE_PROBE_NONE);
  assert(parse("HTTP/1.1 20", mac) == ROUTE_PROBE_NONE);
  assert(route_probe_parse(NULL, 0, mac) == ROUTE_PROBE_NONE);
  assert(parse("HTTP/1.1 200 Ok\n", NULL) == ROUTE_PROBE_READY);
}

static bool named(const char *text, const char *name) {
  return route_probe_has_name(text, strlen(text), name);
}

/* catches: a console paired twice not recognised by its name, or one whose name only begins the
 * same taken for it. */
static void test_probe_name(void) {
  assert(named("HTTP/1.1 200 Ok\nhost-id:012345ABCDEF\nhost-name:Console A\nhost-type:PS5\n",
               "Console A"));
  assert(named("HTTP/1.1 200 Ok\nhost-name:Console A", "Console A"));
  assert(named("HTTP/1.1 200 Ok\r\nhost-name:Console A\r\n", "Console A"));
  assert(!named("HTTP/1.1 200 Ok\nhost-name:Console AB\n", "Console A"));
  assert(!named("HTTP/1.1 200 Ok\nhost-name:Console B\n", "Console A"));
  assert(!named("HTTP/1.1 200 Ok\nx-host-name:Console A\n", "Console A"));
  assert(!named("HTTP/1.1 200 Ok\nhost-name:Consol", "Console A"));
  assert(!named("HTTP/1.1 200 Ok\nhost-name:\n", ""));
  assert(!route_probe_has_name(NULL, 0, "Console A"));
}

/* catches: a card without advice, one that offers Sign in to someone who is, or a text too long for
 * its row (13 to 14 px a character at most on 220 px). */
static void test_words(void) {
  for (int d = 0; d < ROUTE_OUTCOME_COUNT; d++) {
    const char *text = route_outcome_text((RouteOutcome)d);
    assert(text && text[0] && strlen(text) <= 32);
    for (int s = 0; s < ROUTE_OUTCOME_COUNT; s++) {
      RouteReport r = {0};
      r.outcome[HOST_ROUTE_LOCAL] = ROUTE_NOT_HERE;
      r.outcome[HOST_ROUTE_DIRECT] = (RouteOutcome)d;
      r.outcome[HOST_ROUTE_PSN] = (RouteOutcome)s;
      const RouteFailureCopy c = route_failure_copy(&r, true);
      assert(c.title && c.title[0] && strlen(c.title) <= 40);
      assert(c.advice && c.advice[0] && strlen(c.advice) <= 200);
      assert(!c.sign_in || s == ROUTE_NOT_SIGNED_IN);
    }
  }
  RouteReport blocked = {.outcome = {[HOST_ROUTE_LOCAL] = ROUTE_NOT_HERE,
                                     [HOST_ROUTE_DIRECT] = ROUTE_NO_ANSWER,
                                     [HOST_ROUTE_PSN] = ROUTE_BLOCKED}};
  assert(strstr(route_failure_copy(&blocked, true).title, "blocks"));
  for (int r = 0; r < HOST_ROUTE_COUNT; r++)
    assert(route_name((HostRoute)r)[0] && route_label((HostRoute)r)[0]);
}

int main(void) {
  test_plan();
  test_bitrate_side();
  test_probe();
  test_probe_name();
  test_words();
  printf("route_plan_tests: all passed\n");
  return 0;
}
