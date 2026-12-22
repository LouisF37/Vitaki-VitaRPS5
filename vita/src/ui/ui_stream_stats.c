/**
 * @file ui_stream_stats.c
 * @brief FPS value rule of the stream stats panel (SPEC.md C25)
 */

#include "ui/ui_stream_stats.h"

#include <stdio.h>

void ui_stream_stats_format(uint32_t incoming_fps, uint32_t target_fps, uint32_t negotiated_fps,
                            char *fps, size_t fps_size) {
  if (!fps || fps_size == 0)
    return;

  const uint32_t target = target_fps ? target_fps : negotiated_fps;
  if (incoming_fps > 0 && target > 0)
    snprintf(fps, fps_size, "%u / %u", (unsigned)incoming_fps, (unsigned)target);
  else if (incoming_fps > 0)
    snprintf(fps, fps_size, "%u", (unsigned)incoming_fps);
  else
    snprintf(fps, fps_size, "%s", UI_STREAM_STATS_NA);
}

void ui_stream_stats_delay(uint32_t delay_ms, char *out, size_t out_size) {
  if (!out || out_size == 0)
    return;
  if (delay_ms == 0)
    snprintf(out, out_size, "%s", UI_STREAM_STATS_NA);
  else
    snprintf(out, out_size, "%u ms", (unsigned)delay_ms);
}

void ui_stream_stats_round_trip(uint32_t round_trip_us, char *out, size_t out_size) {
  if (!out || out_size == 0)
    return;
  if (round_trip_us == 0)
    snprintf(out, out_size, "%s", UI_STREAM_STATS_NA);
  else if (round_trip_us < 500u)
    snprintf(out, out_size, "<1 ms");
  else
    snprintf(out, out_size, "%u ms", (unsigned)((round_trip_us + 500u) / 1000u));
}

/* Tenths of a Mbps, rounded to the nearest. */
static unsigned tenths_of_mbps(uint32_t kbps) {
  return (unsigned)((kbps + 50u) / 100u);
}

void ui_stream_stats_bitrate(uint32_t received_kbps, uint32_t target_kbps, char *out,
                             size_t out_size) {
  if (!out || out_size == 0)
    return;
  if (received_kbps == 0) {
    snprintf(out, out_size, "%s", UI_STREAM_STATS_NA);
    return;
  }
  unsigned r = tenths_of_mbps(received_kbps);
  if (target_kbps == 0) {
    snprintf(out, out_size, "%u.%u Mbps", r / 10u, r % 10u);
    return;
  }
  unsigned t = tenths_of_mbps(target_kbps);
  snprintf(out, out_size, "%u.%u / %u.%u Mbps", r / 10u, r % 10u, t / 10u, t % 10u);
}

void ui_stream_stats_damaged(uint32_t per_minute, uint32_t seconds_known, char *out,
                             size_t out_size) {
  if (!out || out_size == 0)
    return;
  if (seconds_known < 60u)
    snprintf(out, out_size, "%s", UI_STREAM_STATS_NA);
  else
    snprintf(out, out_size, "%u / min", (unsigned)per_minute);
}

void ui_stream_stats_wifi(int rssi_pct, uint32_t channel, char *out, size_t out_size) {
  if (!out || out_size == 0)
    return;
  if (rssi_pct < 0)
    snprintf(out, out_size, "%s", UI_STREAM_STATS_NA);
  else if (channel == 0)
    snprintf(out, out_size, "%d %%", rssi_pct);
  else if (channel >= 32u)
    snprintf(out, out_size, "%d %% \xC2\xB7 ch %u \xC2\xB7 5 GHz", rssi_pct, (unsigned)channel);
  else
    snprintf(out, out_size, "%d %% \xC2\xB7 ch %u", rssi_pct, (unsigned)channel);
}
