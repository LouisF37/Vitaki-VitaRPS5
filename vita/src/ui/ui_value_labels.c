/**
 * @file ui_value_labels.c
 * @brief Words for config values and connection facts
 */

#include "ui/ui_value_labels.h"

#include <stddef.h>
#include <stdio.h>
#include <time.h>

#include "context.h"
#include "latency_policy.h"
#include "psn_auth.h"
#include "ui/ui_console_cards.h"

const char *ui_label_resolution(ChiakiVideoResolutionPreset preset) {
  switch (preset) {
    case CHIAKI_VIDEO_RESOLUTION_PRESET_360p:
      return "360p";
    case CHIAKI_VIDEO_RESOLUTION_PRESET_720p:
      return "720p";
    case CHIAKI_VIDEO_RESOLUTION_PRESET_1080p:
      return "1080p";
    case CHIAKI_VIDEO_RESOLUTION_PRESET_540p:
    default:
      /* Display default only: unknown config strings already parse to 540p
       * (parse_resolution_preset), so this is not reached by a loaded config. */
      return "540p";
  }
}

const char *ui_label_fps(ChiakiVideoFPSPreset preset) {
  switch (preset) {
    case CHIAKI_VIDEO_FPS_PRESET_30:
      return "30 fps";
    case CHIAKI_VIDEO_FPS_PRESET_60:
    default:
      return "60 fps";
  }
}

/* VitaPlay 0.1.30: the bitrate itself. The names of the steps (Max+, Extreme) said nothing. */
const char *ui_label_latency_mode(VitaChiakiLatencyMode mode) {
  switch (mode) {
    case VITA_LATENCY_MODE_ULTRA_LOW:
      return "1.5 Mbit/s";
    case VITA_LATENCY_MODE_LOW:
      return "2.5 Mbit/s";
    case VITA_LATENCY_MODE_HIGH:
      return "4.5 Mbit/s";
    case VITA_LATENCY_MODE_MAX:
      return "6 Mbit/s";
    case VITA_LATENCY_MODE_MAX_PLUS:
      return "8 Mbit/s";
    case VITA_LATENCY_MODE_EXTREME:
      return "10 Mbit/s";
    case VITA_LATENCY_MODE_EXTREME_15:
      return "15 Mbit/s";
    case VITA_LATENCY_MODE_EXTREME_20:
      return "20 Mbit/s";
    case VITA_LATENCY_MODE_BALANCED:
    default:
      return "3.5 Mbit/s";
  }
}

const char *ui_label_display_mode(int display_mode) {
  switch (display_mode) {
    case VITA_DISPLAY_MODE_SMOOTH:
      return "Smooth";
    case VITA_DISPLAY_MODE_LOWEST:
      return "Lowest latency";
    default:
      return "As VitaRPS5";
  }
}

const char *ui_label_away_bitrate(int away_bitrate, VitaChiakiLatencyMode home_mode) {
  if (away_bitrate >= 0 && away_bitrate < VITA_AWAY_BITRATE_COUNT)
    return ui_label_latency_mode((VitaChiakiLatencyMode)away_bitrate);
  /* Auto: the bitrate it gives for the current Latency Mode, e.g. "Auto · 4.5 Mbit/s". Formatted
   * into a static buffer: only the UI thread calls this, and no memory is allocated. */
  static char auto_label[32];
  const unsigned int kbps = latency_policy_away_kbps(home_mode, VITA_AWAY_BITRATE_AUTO);
  if (kbps % 1000u == 0)
    snprintf(auto_label, sizeof(auto_label), "Auto \xC2\xB7 %u Mbit/s", kbps / 1000u);
  else
    snprintf(auto_label, sizeof(auto_label), "Auto \xC2\xB7 %u.%u Mbit/s", kbps / 1000u,
             (kbps % 1000u) / 100u);
  return auto_label;
}

const char *ui_label_background(VitaChiakiBackground background) {
  switch (background) {
    case VITA_BACKGROUND_LEGACY:
      return "Legacy VitaRPS5";
    case VITA_BACKGROUND_LUMIERE:
    default:
      return "Light";
  }
}

const char *ui_label_stats(int view) {
  switch (view) {
    case 1:
      return "Light";
    case 2:
      return "Full";
    default:
      return "Off";
  }
}

const char *ui_label_loss_reports(int loss_reports) {
  switch (loss_reports) {
    case 1:
      return "Sustained only";
    case 2:
      return "None";
    default:
      return "All";
  }
}

int ui_late_draw_choice(const VitaChiakiConfig *cfg) {
  if (!cfg->smooth_late_draw)
    return 0;
  return cfg->direct_display ? 2 : 1;
}

const char *ui_label_late_draw(int choice) {
  return choice == 2 ? "Direct" : choice == 1 ? "On" : "Off";
}

const char *ui_label_dark_scenes(int dark_scenes) {
  return dark_scenes == VITA_DARK_SCENES_FINE_GRAIN ? "Fine grain" : "Off";
}

const char *ui_label_theme(VitaChiakiTheme theme) {
  switch (theme) {
    case VITA_THEME_EMBER:
      return "Ember";
    case VITA_THEME_ORCHID:
      return "Orchid";
    case VITA_THEME_MOSS:
      return "Moss";
    case VITA_THEME_GRAPHITE:
      return "Graphite";
    case VITA_THEME_OCEAN:
    default:
      return "Ocean";
  }
}
