// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "latency_policy.h"

#define KBPS_LOWEST 3000

unsigned int latency_policy_kbps(VitaChiakiLatencyMode mode) {
  switch (mode) {
    case VITA_LATENCY_MODE_HIGH:
    case VITA_LATENCY_MODE_MAX:
      return 5000;
    case VITA_LATENCY_MODE_MAX_PLUS:
      return 8000;
    case VITA_LATENCY_MODE_EXTREME:
      return 10000;
    case VITA_LATENCY_MODE_EXTREME_15:
      return 15000;
    case VITA_LATENCY_MODE_EXTREME_20:
      return 20000;
    case VITA_LATENCY_MODE_EXTREME_25:
      return 25000;
    case VITA_LATENCY_MODE_ULTRA_LOW:
    case VITA_LATENCY_MODE_LOW:
    case VITA_LATENCY_MODE_BALANCED:
    default:
      return KBPS_LOWEST;
  }
}

int latency_policy_steps(bool with_25, VitaChiakiLatencyMode *steps) {
  static const VitaChiakiLatencyMode ALL[LATENCY_POLICY_STEPS_MAX] = {
      VITA_LATENCY_MODE_BALANCED,   VITA_LATENCY_MODE_HIGH,       VITA_LATENCY_MODE_MAX_PLUS,
      VITA_LATENCY_MODE_EXTREME,    VITA_LATENCY_MODE_EXTREME_15, VITA_LATENCY_MODE_EXTREME_20,
      VITA_LATENCY_MODE_EXTREME_25,
  };
  const int count = with_25 ? LATENCY_POLICY_STEPS_MAX : LATENCY_POLICY_STEPS_MAX - 1;
  for (int i = 0; i < count; i++)
    steps[i] = ALL[i];
  return count;
}

/* A retired step already asks for the bitrate of the one that replaces it. */
int latency_policy_index(VitaChiakiLatencyMode mode, bool with_25) {
  VitaChiakiLatencyMode steps[LATENCY_POLICY_STEPS_MAX];
  const int count = latency_policy_steps(with_25, steps);
  const unsigned int kbps = latency_policy_kbps(mode);
  int i = 0;
  while (i + 1 < count && latency_policy_kbps(steps[i]) < kbps)
    i++;
  return i;
}

VitaChiakiLatencyMode latency_policy_offered(VitaChiakiLatencyMode mode, bool with_25) {
  VitaChiakiLatencyMode steps[LATENCY_POLICY_STEPS_MAX];
  latency_policy_steps(with_25, steps);
  return steps[latency_policy_index(mode, with_25)];
}

unsigned int latency_policy_lower_kbps(unsigned int kbps) {
  VitaChiakiLatencyMode steps[LATENCY_POLICY_STEPS_MAX];
  unsigned int lower = kbps > KBPS_LOWEST ? KBPS_LOWEST : 0;
  for (int i = 0, count = latency_policy_steps(false, steps); i < count; i++)
    if (latency_policy_kbps(steps[i]) * 2 <= kbps)
      lower = latency_policy_kbps(steps[i]);
  return lower;
}

/* Auto away bitrate: three quarters of the home bitrate, rounded to the nearest 100 kbps, and never
 * above 10 Mbps: 15 and 20 are a choice of the player's. */
#define AWAY_AUTO_NUM 3
#define AWAY_AUTO_DEN 4
#define AWAY_ROUND_KBPS 100
#define AWAY_AUTO_MAX_KBPS 10000

unsigned int latency_policy_away_kbps(VitaChiakiLatencyMode mode, int away_bitrate) {
  if (away_bitrate >= 0 && away_bitrate < VITA_AWAY_BITRATE_COUNT)
    return latency_policy_kbps((VitaChiakiLatencyMode)away_bitrate);
  const unsigned int scaled = latency_policy_kbps(mode) * AWAY_AUTO_NUM / AWAY_AUTO_DEN;
  const unsigned int rounded = (scaled + AWAY_ROUND_KBPS / 2) / AWAY_ROUND_KBPS * AWAY_ROUND_KBPS;
  return rounded > AWAY_AUTO_MAX_KBPS ? AWAY_AUTO_MAX_KBPS : rounded;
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
  *mode = VITA_LATENCY_MODE_MAX_PLUS;
  *marker = LATENCY_MODE_MIGRATION_CURRENT;
  return true;
}
