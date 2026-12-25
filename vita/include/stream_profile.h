// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

/*
 * Profiles (VitaPlay 0.1.29): one choice that sets the five picture settings together, for players
 * who do not want to learn them. The profile shown is read from the settings, never stored: it is
 * the one whose values they hold, or Custom. The player's own values are kept when a profile
 * replaces them, so choosing Custom brings them back. Pure: test/stream_profile_tests.c.
 */

#include <stdbool.h>

typedef enum stream_profile_t {
  STREAM_PROFILE_SMOOTH = 0, /* every picture, one per refresh */
  STREAM_PROFILE_LOWEST,     /* the newest picture at once */
  STREAM_PROFILE_WEAK_WIFI,  /* a lower bitrate, fewer freezes */
  STREAM_PROFILE_CUSTOM,
  STREAM_PROFILE_COUNT
} StreamProfile;

/* The settings a profile holds, as the values of config.h (ChiakiVideoResolutionPreset,
 * ChiakiVideoFPSPreset, VitaChiakiLatencyMode, away_bitrate, VitaDisplayMode). */
typedef struct stream_profile_values_t {
  int resolution;
  int fps;
  int home_bitrate;
  int away_bitrate;
  int display_mode;
} StreamProfileValues;

/** stream_profile_values() - What @profile sets; Smooth's for Custom, which sets nothing. */
StreamProfileValues stream_profile_values(StreamProfile profile);

/** stream_profile_of() - The profile whose values are exactly @values, or Custom. */
StreamProfile stream_profile_of(const StreamProfileValues *values);

/** stream_profile_label() - "Smooth", "Lowest latency", "Weak Wi-Fi", "Custom". */
const char *stream_profile_label(StreamProfile profile);
