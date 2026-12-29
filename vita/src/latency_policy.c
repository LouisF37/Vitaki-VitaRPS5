// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "latency_policy.h"

#define LATENCY_KBPS_ULTRA_LOW 1500
#define LATENCY_KBPS_LOW 2500
#define LATENCY_KBPS_BALANCED 3500
#define LATENCY_KBPS_HIGH 4500
#define LATENCY_KBPS_MAX 6000
#define LATENCY_KBPS_MAX_PLUS 8000
#define LATENCY_KBPS_EXTREME 10000
#define LATENCY_KBPS_EXTREME_15 15000
#define LATENCY_KBPS_EXTREME_20 20000

unsigned int latency_policy_kbps(VitaChiakiLatencyMode mode) {
  switch (mode) {
    case VITA_LATENCY_MODE_ULTRA_LOW:
      return LATENCY_KBPS_ULTRA_LOW;
    case VITA_LATENCY_MODE_LOW:
      return LATENCY_KBPS_LOW;
    case VITA_LATENCY_MODE_HIGH:
      return LATENCY_KBPS_HIGH;
    case VITA_LATENCY_MODE_MAX:
      return LATENCY_KBPS_MAX;
    case VITA_LATENCY_MODE_MAX_PLUS:
      return LATENCY_KBPS_MAX_PLUS;
    case VITA_LATENCY_MODE_EXTREME:
      return LATENCY_KBPS_EXTREME;
    case VITA_LATENCY_MODE_EXTREME_15:
      return LATENCY_KBPS_EXTREME_15;
    case VITA_LATENCY_MODE_EXTREME_20:
      return LATENCY_KBPS_EXTREME_20;
    case VITA_LATENCY_MODE_BALANCED:
    default:
      return LATENCY_KBPS_BALANCED;
  }
}

/* Auto away bitrate: three quarters of the home bitrate, rounded to the nearest 100 kbps, and never
 * above 10 Mbps: 15 and 20 are a choice of the player's. */
#define AWAY_AUTO_NUM 3
#define AWAY_AUTO_DEN 4
#define AWAY_ROUND_KBPS 100

unsigned int latency_policy_away_kbps(VitaChiakiLatencyMode mode, int away_bitrate) {
  if (away_bitrate >= 0 && away_bitrate < VITA_AWAY_BITRATE_COUNT)
    return latency_policy_kbps((VitaChiakiLatencyMode)away_bitrate);
  const unsigned int scaled = latency_policy_kbps(mode) * AWAY_AUTO_NUM / AWAY_AUTO_DEN;
  const unsigned int rounded = (scaled + AWAY_ROUND_KBPS / 2) / AWAY_ROUND_KBPS * AWAY_ROUND_KBPS;
  return rounded > LATENCY_KBPS_EXTREME ? LATENCY_KBPS_EXTREME : rounded;
}

unsigned int latency_policy_start_kbps(VitaChiakiLatencyMode mode, bool psn_remote,
                                       int away_bitrate, unsigned int *home_kbps) {
  if (home_kbps)
    *home_kbps = 0;
  if (!psn_remote)
    return latency_policy_kbps(mode);
  if (home_kbps)
    *home_kbps = latency_policy_kbps(mode);
  return latency_policy_away_kbps(mode, away_bitrate);
}

bool latency_policy_migrate(VitaChiakiLatencyMode *mode, int *marker) {
  if (*marker >= LATENCY_MODE_MIGRATION_CURRENT)
    return false;
  *mode = VITA_LATENCY_MODE_MAX;
  *marker = LATENCY_MODE_MIGRATION_CURRENT;
  return true;
}
