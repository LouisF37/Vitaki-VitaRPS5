// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for vita/src/stream_alert.c (VitaPlay 0.1.30): which warning shows over the game,
// and for how long. Run with ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "stream_alert.h"

static const StreamAlertFacts GOOD = {.network = true,
                                      .wifi_percent = 80,
                                      .incoming_fps = 60,
                                      .target_fps = 60,
                                      .battery_percent = 70,
                                      .battery_minutes = 200};

static StreamAlert run(StreamAlerts *a, StreamAlertFacts f, int from_s, int seconds) {
  StreamAlert last = STREAM_ALERT_NONE;
  for (int s = from_s; s < from_s + seconds; s++)
    last = stream_alerts_tick(a, &f, 1000ULL * (uint64_t)s);
  return last;
}

/* catches: the same words whatever happened, which is what the alert replaced. */
static void test_causes(void) {
  StreamAlerts a;
  StreamAlertFacts f = GOOD;
  stream_alerts_reset(&a);
  assert(run(&a, f, 1, 30) == STREAM_ALERT_NONE);

  f.losing = true;
  f.wifi_percent = 38;
  assert(run(&a, f, 40, 1) == STREAM_ALERT_WEAK_WIFI && strstr(a.text, "38 %"));

  stream_alerts_reset(&a);
  f.wifi_percent = 80;
  assert(run(&a, f, 1, 1) == STREAM_ALERT_BUSY_WIFI);
  stream_alerts_reset(&a);
  f.internet = true;
  assert(run(&a, f, 1, 1) == STREAM_ALERT_INTERNET);
  stream_alerts_reset(&a);
  f.wifi_percent = -1; /* not known: not called weak */
  assert(run(&a, f, 1, 1) == STREAM_ALERT_INTERNET);

  stream_alerts_reset(&a);
  f = GOOD;
  f.quality_drop = true;
  assert(run(&a, f, 1, 1) == STREAM_ALERT_QUALITY);
}

/* The console is called late only after five seconds in a row, and never while packets are lost. */
static void test_late_console(void) {
  StreamAlerts a;
  StreamAlertFacts f = GOOD;
  stream_alerts_reset(&a);
  f.incoming_fps = 45;
  assert(run(&a, f, 1, 4) == STREAM_ALERT_NONE);
  assert(run(&a, GOOD, 5, 1) == STREAM_ALERT_NONE);
  assert(run(&a, f, 6, 4) == STREAM_ALERT_NONE);
  assert(run(&a, f, 10, 1) == STREAM_ALERT_CONSOLE && strstr(a.text, "45"));
  stream_alerts_reset(&a);
  f.incoming_fps = 0; /* not known yet */
  assert(run(&a, f, 1, 20) == STREAM_ALERT_NONE);
}

/* VitaPlay 0.1.35: packets that wait in the box are not lost, and the console was blamed for them. */
static void test_behind(void) {
  StreamAlerts a;
  StreamAlertFacts f = GOOD;
  f.behind = true;
  f.incoming_fps = 30;
  f.wifi_percent = 26;
  stream_alerts_reset(&a);
  assert(run(&a, f, 1, 30) != STREAM_ALERT_CONSOLE);
  stream_alerts_reset(&a);
  assert(run(&a, f, 1, 1) == STREAM_ALERT_WEAK_WIFI);
  f.wifi_percent = 80;
  stream_alerts_reset(&a);
  assert(run(&a, f, 1, 1) == STREAM_ALERT_BUSY_WIFI && strstr(a.text, "comes late"));
  /* back at a lower bitrate: said once, before the rest */
  f.lowered_kbps = 5000;
  stream_alerts_reset(&a);
  assert(run(&a, f, 1, 1) == STREAM_ALERT_LOWERED && strcmp(a.title, "Now at 5 Mbit/s") == 0);
  assert(run(&a, f, 8, 1) == STREAM_ALERT_BUSY_WIFI);
  assert(run(&a, f, 9, 300) != STREAM_ALERT_LOWERED);
}

/* catches: a warning that stays on the screen, or that comes back as soon as it left. */
static void test_time_on_screen(void) {
  StreamAlerts a;
  StreamAlertFacts f = GOOD;
  f.losing = true;
  stream_alerts_reset(&a);
  assert(run(&a, f, 1, 5) == STREAM_ALERT_BUSY_WIFI);
  assert(run(&a, f, 7, 50) == STREAM_ALERT_NONE);
  assert(run(&a, f, 61, 1) == STREAM_ALERT_BUSY_WIFI);
}

/* 15 % and 5 % are said once each, before anything else, and never while it charges. */
static void test_battery(void) {
  StreamAlerts a;
  StreamAlertFacts f = GOOD;
  f.battery_percent = 15;
  f.battery_minutes = 35;
  f.charging = true;
  stream_alerts_reset(&a);
  assert(run(&a, f, 1, 5) == STREAM_ALERT_NONE);
  f.charging = false;
  f.losing = true;
  assert(run(&a, f, 6, 1) == STREAM_ALERT_BATTERY_LOW);
  assert(strcmp(a.title, "Battery 15 %") == 0 && strstr(a.text, "35 min"));
  assert(run(&a, f, 13, 1) == STREAM_ALERT_BUSY_WIFI);
  f.battery_percent = 5;
  f.battery_minutes = -1;
  assert(run(&a, f, 14, 1) == STREAM_ALERT_BATTERY_EMPTY && a.text[0]);
  assert(run(&a, f, 21, 200) != STREAM_ALERT_BATTERY_EMPTY);
}

/* Off means off. */
static void test_setting(void) {
  StreamAlerts a;
  StreamAlertFacts f = GOOD;
  f.network = false;
  f.losing = f.quality_drop = true;
  f.battery_percent = 3;
  stream_alerts_reset(&a);
  assert(run(&a, f, 1, 30) == STREAM_ALERT_NONE);
}

int main(void) {
  test_causes();
  test_late_console();
  test_behind();
  test_time_on_screen();
  test_battery();
  test_setting();
  printf("stream_alert_tests: all passed\n");
  return 0;
}
