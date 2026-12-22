// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native (non-Vita) test for the stream stats FPS value rule in vita/src/ui/ui_stream_stats.c
// (tickets #306, #293). `./tools/build.sh test` only cross-compiles, so run it on the host:
//   cc -std=c99 -I vita/include test/ui_stream_stats_tests.c vita/src/ui/ui_stream_stats.c \
//      -o /tmp/ui_stream_stats_tests && /tmp/ui_stream_stats_tests

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "ui/ui_stream_stats.h"

/** FPS reads "in / target"; the target falls back to the negotiated rate; no target shows "in". */
static void test_fps_shows_incoming_against_target(void) {
  char fps[32];

  ui_stream_stats_format(57, 60, 30, fps, sizeof(fps));
  assert(strcmp(fps, "57 / 60") == 0);

  ui_stream_stats_format(29, 0, 30, fps, sizeof(fps));
  assert(strcmp(fps, "29 / 30") == 0);

  ui_stream_stats_format(29, 0, 0, fps, sizeof(fps));
  assert(strcmp(fps, "29") == 0);
}

/** Nothing coming in reads N/A, even when a target is known. */
static void test_fps_is_na_without_incoming_frames(void) {
  char fps[32];

  ui_stream_stats_format(0, 60, 60, fps, sizeof(fps));
  assert(strcmp(fps, "N/A") == 0);
}

/** VitaPlay: the delay row, and the bitrate row with and without the console's target. */
static void test_delay_and_bitrate_rows(void) {
  char v[32];
  ui_stream_stats_delay(72, v, sizeof(v));
  assert(strcmp(v, "72 ms") == 0);
  ui_stream_stats_delay(0, v, sizeof(v));
  assert(strcmp(v, UI_STREAM_STATS_NA) == 0);
  ui_stream_stats_bitrate(4623, 5825, v, sizeof(v));
  assert(strcmp(v, "4.6 / 5.8 Mbps") == 0);
  ui_stream_stats_bitrate(2840, 0, v, sizeof(v));
  assert(strcmp(v, "2.8 Mbps") == 0);
  ui_stream_stats_bitrate(49, 6000, v, sizeof(v)); /* rounds to 0.0 but is not nothing */
  assert(strcmp(v, "0.0 / 6.0 Mbps") == 0);
  ui_stream_stats_bitrate(0, 6000, v, sizeof(v));
  assert(strcmp(v, UI_STREAM_STATS_NA) == 0);
  ui_stream_stats_bitrate(10050, 9708, v, sizeof(v));
  assert(strcmp(v, "10.1 / 9.7 Mbps") == 0);
}

/** VitaPlay: the round-trip row rounds to the nearest ms and never shows "0 ms". */
static void test_round_trip_row(void) {
  char v[32];
  ui_stream_stats_round_trip(0, v, sizeof(v));
  assert(strcmp(v, UI_STREAM_STATS_NA) == 0);
  ui_stream_stats_round_trip(300, v, sizeof(v));
  assert(strcmp(v, "<1 ms") == 0);
  ui_stream_stats_round_trip(4499, v, sizeof(v));
  assert(strcmp(v, "4 ms") == 0);
  ui_stream_stats_round_trip(4500, v, sizeof(v));
  assert(strcmp(v, "5 ms") == 0);
  ui_stream_stats_round_trip(38200, v, sizeof(v));
  assert(strcmp(v, "38 ms") == 0);
}

/** VitaPlay beta 3: damaged pictures per minute and the Wi-Fi row. */
static void test_damaged_and_wifi_rows(void) {
  char v[48];
  ui_stream_stats_damaged(3, 59, v, sizeof(v));
  assert(strcmp(v, UI_STREAM_STATS_NA) == 0);
  ui_stream_stats_damaged(0, 60, v, sizeof(v));
  assert(strcmp(v, "0 / min") == 0);
  ui_stream_stats_damaged(12, 600, v, sizeof(v));
  assert(strcmp(v, "12 / min") == 0);
  ui_stream_stats_wifi(-1, 6, v, sizeof(v));
  assert(strcmp(v, UI_STREAM_STATS_NA) == 0);
  ui_stream_stats_wifi(72, 0, v, sizeof(v));
  assert(strcmp(v, "72 %") == 0);
  ui_stream_stats_wifi(72, 6, v, sizeof(v));
  assert(strcmp(v, "72 % \xC2\xB7 ch 6") == 0);
  ui_stream_stats_wifi(55, 36, v, sizeof(v));
  assert(strcmp(v, "55 % \xC2\xB7 ch 36 \xC2\xB7 5 GHz") == 0);
}

int main(void) {
  test_damaged_and_wifi_rows();
  test_delay_and_bitrate_rows();
  test_round_trip_row();
  test_fps_shows_incoming_against_target();
  test_fps_is_na_without_incoming_frames();
  printf("ui_stream_stats_tests: ok\n");
  return 0;
}
