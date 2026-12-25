// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

/** VitaPlay beta 1: how decoded pictures reach the screen (docs/design/streaming.md, 11.3). In its
 * own header so the profiles (stream_profile.h) build without the rest of config.h. */
typedef enum vita_display_mode_t {
  VITA_DISPLAY_MODE_CURRENT = 0,  ///< as VitaRPS5 4.2.2: the newest picture once per UI pass
  VITA_DISPLAY_MODE_SMOOTH = 1,   ///< every picture, oldest first, one per screen refresh
  VITA_DISPLAY_MODE_LOWEST = 2,   ///< the newest picture as soon as it is decoded
  VITA_DISPLAY_MODE_COUNT
} VitaDisplayMode;
