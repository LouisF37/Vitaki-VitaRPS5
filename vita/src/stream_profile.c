// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* Profiles: what each one sets (see stream_profile.h). */

#include "stream_profile.h"

#include <chiaki/session.h>

#include "display_mode.h"
#include "latency_mode.h"

static const StreamProfileValues VALUES[STREAM_PROFILE_COUNT] = {
    [STREAM_PROFILE_SMOOTH] = {CHIAKI_VIDEO_RESOLUTION_PRESET_540p, CHIAKI_VIDEO_FPS_PRESET_60,
                               VITA_LATENCY_MODE_MAX_PLUS, VITA_AWAY_BITRATE_AUTO,
                               VITA_DISPLAY_MODE_SMOOTH},
    [STREAM_PROFILE_LOWEST] = {CHIAKI_VIDEO_RESOLUTION_PRESET_540p, CHIAKI_VIDEO_FPS_PRESET_60,
                               VITA_LATENCY_MODE_MAX_PLUS, VITA_AWAY_BITRATE_AUTO,
                               VITA_DISPLAY_MODE_LOWEST},
    [STREAM_PROFILE_WEAK_WIFI] = {CHIAKI_VIDEO_RESOLUTION_PRESET_540p, CHIAKI_VIDEO_FPS_PRESET_60,
                                  VITA_LATENCY_MODE_BALANCED, VITA_AWAY_BITRATE_AUTO,
                                  VITA_DISPLAY_MODE_SMOOTH},
    [STREAM_PROFILE_CUSTOM] = {CHIAKI_VIDEO_RESOLUTION_PRESET_540p, CHIAKI_VIDEO_FPS_PRESET_60,
                               VITA_LATENCY_MODE_MAX_PLUS, VITA_AWAY_BITRATE_AUTO,
                               VITA_DISPLAY_MODE_SMOOTH},
};

static bool valid(StreamProfile profile) {
  return (int)profile >= 0 && profile < STREAM_PROFILE_COUNT;
}

StreamProfileValues stream_profile_values(StreamProfile profile) {
  return VALUES[valid(profile) ? profile : STREAM_PROFILE_SMOOTH];
}

StreamProfile stream_profile_of(const StreamProfileValues *values) {
  for (int i = 0; i < STREAM_PROFILE_CUSTOM; i++) {
    const StreamProfileValues *v = &VALUES[i];
    if (v->resolution == values->resolution && v->fps == values->fps &&
        v->home_bitrate == values->home_bitrate && v->away_bitrate == values->away_bitrate &&
        v->display_mode == values->display_mode)
      return (StreamProfile)i;
  }
  return STREAM_PROFILE_CUSTOM;
}

const char *stream_profile_label(StreamProfile profile) {
  static const char *const LABELS[STREAM_PROFILE_COUNT] = {"Smooth", "Lowest latency", "Weak Wi-Fi",
                                                           "Custom"};
  return LABELS[valid(profile) ? profile : STREAM_PROFILE_CUSTOM];
}
