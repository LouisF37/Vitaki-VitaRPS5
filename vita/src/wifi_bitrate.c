// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* The bitrates kept for each Wi-Fi (see wifi_bitrate.h). */

#include "wifi_bitrate.h"

#include <stdio.h>
#include <string.h>

#include "latency_mode.h"

static int find(const WifiBitrates *t, uint32_t network) {
  for (int i = 0; i < t->count; i++) {
    if (t->kept[i].network == network)
      return i;
  }
  return -1;
}

/* Puts the network in front, with these bitrates; the oldest leaves a full table. */
static void keep(WifiBitrates *t, uint32_t network, int home, int away) {
  int at = find(t, network);
  if (at < 0) {
    if (t->count < WIFI_BITRATES_MAX)
      t->count++;
    at = t->count - 1;
  }
  memmove(&t->kept[1], &t->kept[0], (size_t)at * sizeof(t->kept[0]));
  t->kept[0] = (WifiBitrate){network, home, away};
}

void wifi_bitrates_begin(WifiBitrates *t, uint32_t network, int home, int away) {
  t->here = network;
  if (network != 0)
    keep(t, network, home, away);
}

WifiBitrateStep wifi_bitrates_step(WifiBitrates *t, uint32_t network, int *home, int *away) {
  if (network == 0)
    return WIFI_BITRATE_SAME;
  const bool arrived = network != t->here;
  t->here = network;
  const int at = find(t, network);
  if (at >= 0 && t->kept[at].home == *home && t->kept[at].away == *away)
    return WIFI_BITRATE_SAME;
  if (at < 0 || !arrived) {
    keep(t, network, *home, *away);
    return WIFI_BITRATE_KEPT;
  }
  const WifiBitrate was = t->kept[at];
  keep(t, network, was.home, was.away);
  *home = was.home;
  *away = was.away;
  return WIFI_BITRATE_BROUGHT;
}

bool wifi_bitrates_format(const WifiBitrates *t, char *out, size_t size) {
  size_t used = 0;
  out[0] = '\0';
  for (int i = 0; i < t->count; i++) {
    const int n = snprintf(out + used, size - used, "%s%08x:%d:%d", i ? "," : "",
                           (unsigned)t->kept[i].network, t->kept[i].home, t->kept[i].away);
    if (n < 0 || (size_t)n >= size - used) {
      out[used] = '\0';
      break;
    }
    used += (size_t)n;
  }
  return used > 0;
}

void wifi_bitrates_parse(WifiBitrates *t, const char *text) {
  memset(t, 0, sizeof(*t));
  while (text && *text && t->count < WIFI_BITRATES_MAX) {
    unsigned network = 0;
    int home = 0, away = 0;
    if (sscanf(text, "%8x:%d:%d", &network, &home, &away) == 3 && network != 0 && home >= 0 &&
        home < VITA_LATENCY_MODE_COUNT && away >= VITA_AWAY_BITRATE_AUTO &&
        away < VITA_AWAY_BITRATE_COUNT && find(t, network) < 0)
      t->kept[t->count++] = (WifiBitrate){network, home, away};
    text = strchr(text, ',');
    if (text)
      text++;
  }
}
