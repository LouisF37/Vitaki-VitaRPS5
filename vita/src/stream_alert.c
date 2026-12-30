// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* What VitaPlay says over the game when something is wrong (see stream_alert.h). Pure code. */

#include "stream_alert.h"

#include <stdio.h>
#include <string.h>

#define SHOW_MS 6000
#define AGAIN_MS (60 * 1000)
#define WEAK_WIFI_PERCENT 50
#define BATTERY_LOW 15
#define BATTERY_EMPTY 5
/* The console sends 10 pictures a second too few, for this long, while nothing is lost. */
#define LATE_FPS 10
#define LATE_SECONDS 5

void stream_alerts_reset(StreamAlerts *a) {
  memset(a, 0, sizeof(*a));
}

static void write_text(StreamAlerts *a, StreamAlert alert, const StreamAlertFacts *f) {
  const char *title = "";
  a->text[0] = '\0';
  switch (alert) {
    case STREAM_ALERT_BATTERY_LOW:
    case STREAM_ALERT_BATTERY_EMPTY:
      snprintf(a->title, sizeof(a->title), "Battery %d %%", f->battery_percent);
      if (f->battery_minutes > 0)
        snprintf(a->text, sizeof(a->text), "About %d min left", f->battery_minutes);
      else
        snprintf(a->text, sizeof(a->text), "Plug the Vita in soon");
      return;
    case STREAM_ALERT_WEAK_WIFI:
      title = "Weak Wi-Fi";
      snprintf(a->text, sizeof(a->text), "Signal %d %%: come closer to the box", f->wifi_percent);
      break;
    case STREAM_ALERT_INTERNET:
      title = "Slow Internet";
      snprintf(a->text, sizeof(a->text), "%s: Stream menu, Bitrate",
               f->losing ? "Packets are lost on the way" : "The picture comes late");
      break;
    case STREAM_ALERT_BUSY_WIFI:
      title = "Busy Wi-Fi";
      snprintf(a->text, sizeof(a->text), "%s: other devices share this channel",
               f->losing ? "Packets are lost" : "The picture comes late");
      break;
    case STREAM_ALERT_CONSOLE:
      title = "Your console is late";
      snprintf(a->text, sizeof(a->text), "It sends %d pictures a second, nothing to do here",
               f->incoming_fps);
      break;
    case STREAM_ALERT_LOWERED:
      snprintf(a->title, sizeof(a->title), "Now at %d Mbit/s", (f->lowered_kbps + 500) / 1000);
      snprintf(a->text, sizeof(a->text),
               "The Wi-Fi was too slow. Stream menu: Restore full quality");
      return;
    case STREAM_ALERT_QUALITY:
      title = "Picture quality dropped";
      snprintf(a->text, sizeof(a->text), "Stream menu: Restore full quality");
      break;
    default:
      break;
  }
  snprintf(a->title, sizeof(a->title), "%s", title);
}

/* The most useful alert these facts call for. */
static StreamAlert wanted(const StreamAlerts *a, const StreamAlertFacts *f) {
  if (!f->network)
    return STREAM_ALERT_NONE;
  if (!f->charging && f->battery_percent >= 0) {
    if (f->battery_percent <= BATTERY_EMPTY)
      return STREAM_ALERT_BATTERY_EMPTY;
    if (f->battery_percent <= BATTERY_LOW && a->last_ms[STREAM_ALERT_BATTERY_LOW] == 0)
      return STREAM_ALERT_BATTERY_LOW;
  }
  if (f->lowered_kbps > 0 && a->last_ms[STREAM_ALERT_LOWERED] == 0)
    return STREAM_ALERT_LOWERED;
  if (f->losing || f->behind) {
    if (f->wifi_percent >= 0 && f->wifi_percent < WEAK_WIFI_PERCENT)
      return STREAM_ALERT_WEAK_WIFI;
    return f->internet ? STREAM_ALERT_INTERNET : STREAM_ALERT_BUSY_WIFI;
  }
  if (f->quality_drop)
    return STREAM_ALERT_QUALITY;
  if (a->late_seconds >= LATE_SECONDS)
    return STREAM_ALERT_CONSOLE;
  return STREAM_ALERT_NONE;
}

StreamAlert stream_alerts_tick(StreamAlerts *a, const StreamAlertFacts *f, uint64_t now_ms) {
  if (!f->losing && !f->behind && f->incoming_fps > 0 &&
      f->incoming_fps + LATE_FPS <= f->target_fps)
    a->late_seconds++;
  else
    a->late_seconds = 0;
  if (a->shown != STREAM_ALERT_NONE && now_ms >= a->until_ms)
    a->shown = STREAM_ALERT_NONE;

  const StreamAlert next = wanted(a, f);
  if (next == STREAM_ALERT_NONE || next == a->shown)
    return a->shown;
  /* One at a time; only the battery interrupts. */
  const bool battery = next == STREAM_ALERT_BATTERY_LOW || next == STREAM_ALERT_BATTERY_EMPTY;
  if (a->shown != STREAM_ALERT_NONE && !battery)
    return a->shown;
  /* 5 % is said once a game, as 15 % is. */
  const uint64_t last = a->last_ms[next];
  if (last != 0 && (battery || now_ms - last < AGAIN_MS))
    return a->shown;
  a->shown = next;
  a->last_ms[next] = now_ms > 0 ? now_ms : 1;
  a->until_ms = now_ms + SHOW_MS;
  write_text(a, next, f);
  return a->shown;
}
