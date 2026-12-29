// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native (non-Vita) tests for the Latency Mode start-bitrate policy (GH #420): each mode asks
// the console for its own bitrate, the Internet/PSN path starts at the Away Bitrate (Auto: three
// quarters of the mode's bitrate), and the one-time "move everyone to Max" migration fires once
// without undoing a later user choice.
// `./tools/build.sh test` only cross-compiles for arm-vita-eabi and never executes, so run
// these natively:
//
//   cc -std=c99 -Wall -Wextra -I vita/include \
//      test/latency_policy_tests.c vita/src/latency_policy.c -o /tmp/latency_policy_tests && \
//      /tmp/latency_policy_tests

#include <assert.h>
#include <stdio.h>

#include "latency_policy.h"

/* catches: a step asking for the wrong bitrate on a home network (the Max+ step's 8 Mbps and the
 * Extreme step's 10 Mbps included), or a new step added without a ladder value. Every mode asks
 * for exactly its ladder value, whatever the Away Bitrate says. */
static void test_home_network_uses_the_ladder(void) {
  const unsigned int expected[] = {1500, 2500, 3500,  4500, 6000,
                                  8000, 10000, 15000, 20000};
  assert(sizeof(expected) / sizeof(expected[0]) == VITA_LATENCY_MODE_COUNT);
  for (int mode = 0; mode < VITA_LATENCY_MODE_COUNT; mode++) {
    unsigned int home = 99;
    assert(latency_policy_start_kbps((VitaChiakiLatencyMode)mode, false, VITA_AWAY_BITRATE_AUTO,
                                     &home) == expected[mode]);
    assert(home == 0);
    assert(latency_policy_start_kbps((VitaChiakiLatencyMode)mode, false,
                                     VITA_LATENCY_MODE_ULTRA_LOW, NULL) == expected[mode]);
  }
}

/* catches: Auto away not being three quarters of the home bitrate rounded to 100 kbps (VitaMoon's
 * rule), Auto going above 10 Mbit/s with the steps meant for home (0.1.30), or the home value going unreported on the PSN path (the log uses it). */
static void test_psn_auto_is_three_quarters(void) {
  const unsigned int expected[] = {1100, 1900, 2600,  3400, 4500,
                                  6000, 7500, 10000, 10000};
  for (int mode = 0; mode < VITA_LATENCY_MODE_COUNT; mode++) {
    unsigned int home = 0;
    assert(latency_policy_start_kbps((VitaChiakiLatencyMode)mode, true, VITA_AWAY_BITRATE_AUTO,
                                     &home) == expected[mode]);
    assert(home == latency_policy_kbps((VitaChiakiLatencyMode)mode));
    assert(latency_policy_away_kbps((VitaChiakiLatencyMode)mode, VITA_AWAY_BITRATE_AUTO) ==
           expected[mode]);
  }
}

/* catches: a chosen away step being scaled or capped, or an out-of-range stored value not falling
 * back to Auto. A fixed step is used as it is, above the home bitrate too. */
static void test_psn_fixed_step_used_as_is(void) {
  unsigned int home = 0;
  assert(latency_policy_start_kbps(VITA_LATENCY_MODE_MAX, true, VITA_LATENCY_MODE_MAX_PLUS,
                                   &home) == 8000);
  assert(home == 6000);
  assert(latency_policy_start_kbps(VITA_LATENCY_MODE_LOW, true, VITA_LATENCY_MODE_EXTREME, NULL) ==
         10000);
  assert(latency_policy_start_kbps(VITA_LATENCY_MODE_EXTREME, true, VITA_LATENCY_MODE_BALANCED,
                                   NULL) == 3500);
  assert(latency_policy_away_kbps(VITA_LATENCY_MODE_MAX, VITA_LATENCY_MODE_COUNT) == 4500);
  /* 15 and 20 Mbit/s away from home only when chosen: Auto never asks more than 10. */
  assert(latency_policy_away_kbps(VITA_LATENCY_MODE_MAX, VITA_LATENCY_MODE_EXTREME_15) == 15000);
  assert(latency_policy_away_kbps(VITA_LATENCY_MODE_MAX, VITA_LATENCY_MODE_EXTREME_20) == 20000);
  assert(VITA_AWAY_BITRATE_COUNT == VITA_LATENCY_MODE_COUNT);
  assert(latency_policy_away_kbps(VITA_LATENCY_MODE_EXTREME_20, VITA_AWAY_BITRATE_AUTO) == 10000);
  assert(latency_policy_away_kbps(VITA_LATENCY_MODE_MAX, -7) == 4500);
}

/* catches: the one-time Max migration firing again and overwriting a later choice, Extreme
 * included. An old config (marker 0) with any saved mode goes to Max once; after the marker is
 * saved, the user's later choice survives every following load. */
static void test_migration_fires_once_and_choice_sticks(void) {
  VitaChiakiLatencyMode mode = VITA_LATENCY_MODE_ULTRA_LOW;
  int marker = 0;
  assert(latency_policy_migrate(&mode, &marker));
  assert(mode == VITA_LATENCY_MODE_MAX);
  assert(marker == LATENCY_MODE_MIGRATION_CURRENT);

  mode = VITA_LATENCY_MODE_EXTREME; /* user picks Extreme: later loads leave it alone */
  assert(!latency_policy_migrate(&mode, &marker));
  assert(mode == VITA_LATENCY_MODE_EXTREME);

  mode = VITA_LATENCY_MODE_LOW; /* user picks Low, config saved, next boot loads it */
  assert(!latency_policy_migrate(&mode, &marker));
  assert(mode == VITA_LATENCY_MODE_LOW);
  assert(marker == LATENCY_MODE_MIGRATION_CURRENT);
}

int main(void) {
  test_home_network_uses_the_ladder();
  test_psn_auto_is_three_quarters();
  test_psn_fixed_step_used_as_is();
  test_migration_fires_once_and_choice_sticks();
  printf("latency_policy_tests: all passed\n");
  return 0;
}
