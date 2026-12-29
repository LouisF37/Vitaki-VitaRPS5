// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* Which ways to try to reach a console, and in which order (see route_plan.h). */

#include "route_plan.h"

#include <string.h>

int route_plan_build(const RouteFacts *facts, HostRoute out[ROUTE_PLAN_MAX]) {
  if (facts->choice != HOST_ROUTE_AUTO) {
    out[0] = facts->choice;
    return 1;
  }
  if (facts->local_seen) {
    out[0] = HOST_ROUTE_LOCAL;
    return 1;
  }
  int n = 0;
  if (facts->local_saved)
    out[n++] = HOST_ROUTE_LOCAL;
  if (facts->has_address && !(facts->psn_ready && facts->direct_broken))
    out[n++] = HOST_ROUTE_DIRECT;
  if (facts->psn_ready) {
    out[n++] = HOST_ROUTE_PSN;
    out[n++] = HOST_ROUTE_DIRECT;
  }
  return n;
}

const char *route_name(HostRoute route) {
  switch (route) {
    case HOST_ROUTE_LOCAL:
      return "local";
    case HOST_ROUTE_DIRECT:
      return "direct";
    case HOST_ROUTE_PSN:
      return "psn";
    default:
      return "auto";
  }
}

const char *route_label(HostRoute route) {
  switch (route) {
    case HOST_ROUTE_LOCAL:
      return "Home network";
    case HOST_ROUTE_DIRECT:
      return "Direct link";
    case HOST_ROUTE_PSN:
      return "PlayStation";
    default:
      return "Automatic";
  }
}

bool route_is_internet(HostRoute route) {
  return route == HOST_ROUTE_DIRECT || route == HOST_ROUTE_PSN;
}

const char *route_outcome_text(RouteOutcome outcome) {
  switch (outcome) {
    case ROUTE_NOT_HERE:
      return "Not here";
    case ROUTE_NO_ADDRESS:
      return "No address yet";
    case ROUTE_NO_ANSWER:
      return "No answer";
    case ROUTE_ASLEEP:
      return "Did not wake up";
    case ROUTE_REFUSED:
      return "Refused by the console";
    case ROUTE_BLOCKED:
      return "Blocked by this Wi-Fi";
    case ROUTE_NOT_SIGNED_IN:
      return "Not signed in";
    case ROUTE_PSN_WAIT:
      return "Sony asks to wait";
    case ROUTE_PSN_FAILED:
      return "Servers not reached";
    case ROUTE_PSN_NOT_LISTED:
      return "Not on your account";
    case ROUTE_PS5_ONLY:
      return "PS5 only";
    case ROUTE_NOT_TRIED:
    default:
      return "Not tried";
  }
}

RouteFailureCopy route_failure_copy(const RouteReport *report, bool ps5) {
  const RouteOutcome direct = report->outcome[HOST_ROUTE_DIRECT];
  const RouteOutcome psn = report->outcome[HOST_ROUTE_PSN];
  RouteFailureCopy copy = {0};
  if (direct == ROUTE_REFUSED || psn == ROUTE_REFUSED ||
      report->outcome[HOST_ROUTE_LOCAL] == ROUTE_REFUSED) {
    copy.title = "Your console refused the connection";
    copy.advice =
        "Check that Remote Play is on in its settings, then try again. If it goes on, pair it "
        "again in Options.";
  } else if (psn == ROUTE_BLOCKED) {
    copy.title = "This Wi-Fi blocks the way to your PS5";
    copy.advice =
        "Try your phone's hotspot. For good: open the PS5's ports on your box at home (Help, "
        "Open your box's ports).";
  } else if (psn == ROUTE_PSN_WAIT) {
    copy.title = "PlayStation asks to wait";
    copy.advice = "Too many tries in a short time. Try again a little later.";
  } else if (psn == ROUTE_NOT_SIGNED_IN) {
    copy.title = "Your console is not on this network";
    copy.advice =
        "To play away from home, sign in to PlayStation once, in Settings, Account. At home, "
        "check that the console is on, or in rest mode.";
    copy.sign_in = true;
  } else if (psn == ROUTE_NO_ANSWER || direct == ROUTE_ASLEEP ||
             report->outcome[HOST_ROUTE_LOCAL] == ROUTE_ASLEEP) {
    copy.title = ps5 ? "Your PS5 did not answer" : "Your PS4 did not answer";
    copy.advice =
        "It must be on, or in rest mode with \"Stay connected to the Internet\" on. Someone at "
        "home can turn it on.";
  } else if (psn == ROUTE_PSN_FAILED) {
    copy.title = "PlayStation did not answer";
    copy.advice = "Check that this Wi-Fi reaches the Internet, then try again.";
  } else if (psn == ROUTE_PSN_NOT_LISTED && ps5) {
    copy.title = "PlayStation does not list this PS5";
    copy.advice =
        "Sign in with the account used on the PS5, and turn Remote Play on in the PS5's "
        "settings.";
  } else if (psn == ROUTE_PS5_ONLY) {
    copy.title = "Your PS4 is not on this network";
    copy.advice =
        "Away from home a PS4 needs its ports opened on the box and its address in Options, "
        "Direct address (Help, Open your box's ports).";
  } else {
    copy.title = "Your console is not on this network";
    copy.advice =
        "At home, check that the console is on, or in rest mode, on the same network as the Vita.";
  }
  return copy;
}

static int hex_value(char c) {
  if (c >= '0' && c <= '9')
    return c - '0';
  if (c >= 'a' && c <= 'f')
    return c - 'a' + 10;
  if (c >= 'A' && c <= 'F')
    return c - 'A' + 10;
  return -1;
}

bool route_probe_has_name(const char *text, size_t size, const char *name) {
  static const char HOST_NAME[] = "host-name:";
  const size_t key_len = sizeof(HOST_NAME) - 1, name_len = name ? strlen(name) : 0;
  if (!text || name_len == 0)
    return false;
  for (size_t i = 0; i + key_len + name_len <= size; i++) {
    if ((i > 0 && text[i - 1] != '\n') || memcmp(text + i, HOST_NAME, key_len) != 0)
      continue;
    const size_t end = i + key_len + name_len;
    return memcmp(text + i + key_len, name, name_len) == 0 &&
           (end == size || text[end] == '\n' || text[end] == '\r' || text[end] == '\0');
  }
  return false;
}

RouteProbeState route_probe_parse(const char *text, size_t size, unsigned char mac[6]) {
  static const char STATUS[] = "HTTP/1.1 ";
  static const char HOST_ID[] = "host-id:";
  const size_t status_len = sizeof(STATUS) - 1, id_len = sizeof(HOST_ID) - 1;
  if (mac)
    memset(mac, 0, 6);
  if (!text || size < status_len + 3 || memcmp(text, STATUS, status_len) != 0)
    return ROUTE_PROBE_NONE;
  const char *code = text + status_len;
  RouteProbeState state = ROUTE_PROBE_NONE;
  if (memcmp(code, "200", 3) == 0)
    state = ROUTE_PROBE_READY;
  else if (memcmp(code, "620", 3) == 0)
    state = ROUTE_PROBE_STANDBY;
  if (state == ROUTE_PROBE_NONE || !mac)
    return state;
  for (size_t i = 0; i + id_len + 12 <= size; i++) {
    if ((i > 0 && text[i - 1] != '\n') || memcmp(text + i, HOST_ID, id_len) != 0)
      continue;
    const char *hex = text + i + id_len;
    unsigned char found[6];
    int n = 0;
    while (n < 6) {
      const int hi = hex_value(hex[n * 2]), lo = hex_value(hex[n * 2 + 1]);
      if (hi < 0 || lo < 0)
        break;
      found[n++] = (unsigned char)((hi << 4) | lo);
    }
    if (n == 6)
      memcpy(mac, found, 6);
    break;
  }
  return state;
}
