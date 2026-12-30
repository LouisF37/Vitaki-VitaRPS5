// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

/* The bitrates ("Latency Mode" in VitaRPS5), lowest to highest. Since VitaPlay 0.1.35 six are
 * offered, 3, 5, 8, 10, 15 and 20 Mbit/s, and 25 with its switch in Test options
 * (latency_policy_steps()). The values are saved (custom_profile), so none is ever renumbered: the
 * three marked "retired" are only read, and become the nearest one offered
 * (latency_policy_offered()). Kept in its own header so the pure policy in latency_policy.h can be
 * built without the rest of config.h. */
typedef enum vita_chiaki_latency_mode_t {
  VITA_LATENCY_MODE_ULTRA_LOW = 0,  // retired (1.5 Mbit/s): 3 now
  VITA_LATENCY_MODE_LOW,            // retired (2.5 Mbit/s): 3 now
  VITA_LATENCY_MODE_BALANCED,       // 3 Mbit/s (3.5 until 0.1.33)
  VITA_LATENCY_MODE_HIGH,           // 5 Mbit/s (4.5 until 0.1.33)
  VITA_LATENCY_MODE_MAX,            // retired (6 Mbit/s): 5 now, 8 in the profile Lowest latency
  VITA_LATENCY_MODE_MAX_PLUS,       // 8 Mbit/s, the default
  VITA_LATENCY_MODE_EXTREME,        // 10 Mbit/s, the most Auto asks for away from home
  VITA_LATENCY_MODE_EXTREME_15,     // 15 Mbit/s
  VITA_LATENCY_MODE_EXTREME_20,     // 20 Mbit/s
  VITA_LATENCY_MODE_EXTREME_25,     // 25 Mbit/s, on trial (0.1.35)
  VITA_LATENCY_MODE_COUNT
} VitaChiakiLatencyMode;

/* The Settings "Away Bitrate" value (config key away_bitrate): the bitrate a connection over the
 * Internet (the PSN path) starts at. VITA_AWAY_BITRATE_AUTO, the default, is three quarters of the
 * Latency Mode bitrate, as VitaMoon's Away bitrate does; any other value is a VitaChiakiLatencyMode
 * step, whose bitrate is used as it is. */
#define VITA_AWAY_BITRATE_AUTO (-1)
/* Every step is offered away from home since 0.1.33 (streaming.md 19.12); Auto stays at 10 Mbps at
 * most. */
#define VITA_AWAY_BITRATE_COUNT VITA_LATENCY_MODE_COUNT
