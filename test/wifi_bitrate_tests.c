// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the bitrates kept for each Wi-Fi (vita/include/wifi_bitrate.h, VitaPlay 0.1.37).

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "latency_mode.h"
#include "wifi_bitrate.h"

#define HOTEL 0x11u
#define FLAT 0x22u

int main(void) {
  WifiBitrates t = {0};
  int home = 3, away = 2;
  /* No Wi-Fi: nothing happens, and nothing is forgotten. */
  assert(wifi_bitrates_step(&t, 0, &home, &away) == WIFI_BITRATE_SAME && t.count == 0);

  /* The first time on a network, what is set is its choice. */
  assert(wifi_bitrates_step(&t, FLAT, &home, &away) == WIFI_BITRATE_KEPT);
  assert(wifi_bitrates_step(&t, FLAT, &home, &away) == WIFI_BITRATE_SAME && home == 3 && away == 2);

  /* Another one, where the player asks for less. */
  assert(wifi_bitrates_step(&t, HOTEL, &home, &away) == WIFI_BITRATE_KEPT);
  home = 1;
  away = VITA_AWAY_BITRATE_AUTO;
  assert(wifi_bitrates_step(&t, HOTEL, &home, &away) == WIFI_BITRATE_KEPT);

  /* Back on the first: its own come back, once. Then the hotel's. */
  assert(wifi_bitrates_step(&t, FLAT, &home, &away) == WIFI_BITRATE_BROUGHT);
  assert(home == 3 && away == 2);
  assert(wifi_bitrates_step(&t, FLAT, &home, &away) == WIFI_BITRATE_SAME);
  /* The Wi-Fi drops for a moment: a change made meanwhile is still the player's. */
  assert(wifi_bitrates_step(&t, 0, &home, &away) == WIFI_BITRATE_SAME);
  home = 4;
  assert(wifi_bitrates_step(&t, FLAT, &home, &away) == WIFI_BITRATE_KEPT && home == 4);
  assert(wifi_bitrates_step(&t, HOTEL, &home, &away) == WIFI_BITRATE_BROUGHT);
  assert(home == 1 && away == VITA_AWAY_BITRATE_AUTO);

  /* Written, read again: the same. The first call after a launch is an arrival. */
  char text[WIFI_BITRATES_TEXT];
  assert(wifi_bitrates_format(&t, text, sizeof(text)));
  WifiBitrates again;
  wifi_bitrates_parse(&again, text);
  assert(again.count == 2 && again.here == 0);
  home = 5;
  away = 5;
  assert(wifi_bitrates_step(&again, FLAT, &home, &away) == WIFI_BITRATE_BROUGHT && home == 4);

  /* Turned off then on again: what is set now wins over what was kept. */
  wifi_bitrates_begin(&again, HOTEL, 2, 2);
  home = 2;
  away = 2;
  assert(wifi_bitrates_step(&again, HOTEL, &home, &away) == WIFI_BITRATE_SAME);

  /* A full table forgets the network used the longest ago, and fits its text. */
  memset(&t, 0, sizeof(t));
  for (uint32_t i = 1; i <= WIFI_BITRATES_MAX + 2; i++) {
    home = (int)(i % 4);
    away = VITA_AWAY_BITRATE_AUTO;
    assert(wifi_bitrates_step(&t, 0xf0000000u + i, &home, &away) == WIFI_BITRATE_KEPT);
  }
  assert(t.count == WIFI_BITRATES_MAX && t.kept[0].network == 0xf0000000u + WIFI_BITRATES_MAX + 2);
  assert(wifi_bitrates_format(&t, text, sizeof(text)));
  wifi_bitrates_parse(&again, text);
  assert(again.count == WIFI_BITRATES_MAX);
  assert(memcmp(again.kept, t.kept, sizeof(t.kept)) == 0);

  /* What makes no sense is dropped, the rest stays. */
  wifi_bitrates_parse(&again, "00000000:1:1,zz,00000005:99:0,00000006:1:99,00000007:1:-1,00000007:2:0");
  assert(again.count == 1 && again.kept[0].network == 7 && again.kept[0].home == 1);
  wifi_bitrates_parse(&again, "");
  assert(again.count == 0 && !wifi_bitrates_format(&again, text, sizeof(text)));

  printf("wifi_bitrate_tests: all passed\n");
  return 0;
}
