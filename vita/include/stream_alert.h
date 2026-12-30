// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/*
 * What VitaPlay says over the game when something is wrong (VitaPlay 0.1.30): the cause in plain
 * words and what to do, instead of "Network Unstable" whatever happened. Pure rules, fed once a
 * second, tested natively (test/stream_alert_tests.c); video_overlay.c draws the pill.
 *
 * One alert at a time, for a few seconds, and the same one not again before a minute: a warning
 * that never leaves the screen is not read any more.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum stream_alert_t {
  STREAM_ALERT_NONE = 0,
  STREAM_ALERT_BATTERY_LOW,    ///< 15 %, not charging
  STREAM_ALERT_BATTERY_EMPTY,  ///< 5 %
  STREAM_ALERT_WEAK_WIFI,      ///< pictures lost or late, and the Wi-Fi signal is low
  STREAM_ALERT_INTERNET,       ///< pictures lost over the Internet with a good signal
  STREAM_ALERT_BUSY_WIFI,      ///< pictures lost at home with a good signal
  STREAM_ALERT_CONSOLE,        ///< nothing lost, but the console sends too few pictures
  STREAM_ALERT_QUALITY,        ///< the console keeps a low bitrate
  STREAM_ALERT_LOWERED,        ///< 0.1.35: the stream came back at a lower bitrate
  STREAM_ALERT_COUNT
} StreamAlert;

typedef struct stream_alert_facts_t {
  bool network;       ///< the alerts are on (Settings, On screen)
  bool losing;        ///< pictures were lost in the last seconds
  bool internet;      ///< the stream comes over the Internet
  bool quality_drop;  ///< the console's bitrate stayed low
  bool behind;        ///< 0.1.35: nothing is lost, but the stream comes late (late_link.h)
  int lowered_kbps;   ///< 0.1.35: this stream came back at that bitrate, 0 no
  int wifi_percent;   ///< -1 not known
  int incoming_fps;   ///< pictures received in the last second, 0 not known
  int target_fps;
  int battery_percent;  ///< -1 not known
  int battery_minutes;  ///< -1 not known
  bool charging;
} StreamAlertFacts;

typedef struct stream_alerts_t {
  StreamAlert shown;
  uint64_t until_ms;
  uint64_t last_ms[STREAM_ALERT_COUNT];  ///< when each was last shown, 0 never
  int late_seconds;                      ///< seconds in a row with too few pictures and no loss
  char title[32];
  char text[80];
} StreamAlerts;

/** stream_alerts_reset() - A new game. */
void stream_alerts_reset(StreamAlerts *a);

/** stream_alerts_tick() - Once a second: which alert is on the screen. */
StreamAlert stream_alerts_tick(StreamAlerts *a, const StreamAlertFacts *facts, uint64_t now_ms);
