// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native (non-Vita) tests for the Latency Mode start-bitrate policy (GH #420): each mode asks
// the console for its own bitrate, the Internet/PSN path starts at the Away Bitrate (Auto: three
// quarters of the mode's bitrate), and the one-time "move everyone to the default" migration fires once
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

/* What each saved value asks for. The retired steps (1.5, 2.5 and 6 Mbit/s until 0.1.33) ask for
 * what the nearest one offered does. */
static const unsigned int KBPS[] = {3000, 3000, 3000, 5000, 5000, 8000, 10000, 15000, 20000, 25000};

/* catches: a step asking for the wrong bitrate on a home network, or a new step added without a
 * ladder value. Every mode asks for exactly its ladder value, whatever the Away Bitrate says. */
static void test_home_network_uses_the_ladder(void) {
  assert(sizeof(KBPS) / sizeof(KBPS[0]) == VITA_LATENCY_MODE_COUNT);
  for (int mode = 0; mode < VITA_LATENCY_MODE_COUNT; mode++) {
    unsigned int home = 99;
    assert(latency_policy_start_kbps((VitaChiakiLatencyMode)mode, false, VITA_AWAY_BITRATE_AUTO,
                                     &home) == KBPS[mode]);
    assert(home == 0);
    assert(latency_policy_start_kbps((VitaChiakiLatencyMode)mode, false,
                                     VITA_LATENCY_MODE_EXTREME_20, &home) == KBPS[mode]);
  }
}

/* The list of the settings and of the stream menu (0.1.34): 3, 5, 8, 10, 15, 20, and 25 on demand;
 * each value saved by an older VitaPlay has its place in it. */
static void test_steps(void) {
  VitaChiakiLatencyMode steps[LATENCY_POLICY_STEPS_MAX];
  static const unsigned int OFFERED[] = {3000, 5000, 8000, 10000, 15000, 20000, 25000};
  assert(latency_policy_steps(false, steps) == 6);
  assert(latency_policy_steps(true, steps) == 7);
  for (int i = 0; i < 7; i++) {
    assert(latency_policy_kbps(steps[i]) == OFFERED[i]);
    assert(latency_policy_offered(steps[i], true) == steps[i]);
    assert(latency_policy_index(steps[i], true) == i);
  }
  assert(latency_policy_offered(VITA_LATENCY_MODE_ULTRA_LOW, false) == VITA_LATENCY_MODE_BALANCED);
  assert(latency_policy_offered(VITA_LATENCY_MODE_LOW, false) == VITA_LATENCY_MODE_BALANCED);
  assert(latency_policy_offered(VITA_LATENCY_MODE_MAX, false) == VITA_LATENCY_MODE_HIGH);
  /* 25 Mbit/s once its switch is off again */
  assert(latency_policy_offered(VITA_LATENCY_MODE_EXTREME_25, false) ==
         VITA_LATENCY_MODE_EXTREME_20);
}

/* What a link that cannot carry its bitrate falls back to: half or less, and always one of the
 * list; nothing under the lowest. */
static void test_lower(void) {
  assert(latency_policy_lower_kbps(25000) == 10000);
  assert(latency_policy_lower_kbps(20000) == 10000);
  assert(latency_policy_lower_kbps(15000) == 5000);
  assert(latency_policy_lower_kbps(10000) == 5000);
  assert(latency_policy_lower_kbps(8000) == 3000);
  assert(latency_policy_lower_kbps(6000) == 3000);
  assert(latency_policy_lower_kbps(5000) == 3000);
  assert(latency_policy_lower_kbps(3000) == 0);
}

/* catches: the Internet path starting at the home bitrate with Auto. */
static void test_psn_auto_is_three_quarters(void) {
  const unsigned int expected[] = {2300, 2300, 2300, 3800,  3800,
                                   6000, 7500, 10000, 10000, 10000};
  for (int mode = 0; mode < VITA_LATENCY_MODE_COUNT; mode++) {
    unsigned int home = 0;
    assert(latency_policy_start_kbps((VitaChiakiLatencyMode)mode, true, VITA_AWAY_BITRATE_AUTO,
                                     &home) == expected[mode]);
    assert(home == KBPS[mode]);
    assert(latency_policy_away_kbps((VitaChiakiLatencyMode)mode, VITA_AWAY_BITRATE_AUTO) ==
           expected[mode]);
  }
}

/* catches: a chosen away step being scaled or capped, or an out-of-range stored value not falling
 * back to Auto. A fixed step is used as it is, above the home bitrate too. */
static void test_psn_fixed_step_used_as_is(void) {
  unsigned int home = 0;
  assert(latency_policy_start_kbps(VITA_LATENCY_MODE_HIGH, true, VITA_LATENCY_MODE_MAX_PLUS,
                                   &home) == 8000);
  assert(home == 5000);
  assert(latency_policy_start_kbps(VITA_LATENCY_MODE_EXTREME, true, VITA_LATENCY_MODE_BALANCED,
                                   NULL) == 3000);
  assert(latency_policy_away_kbps(VITA_LATENCY_MODE_MAX_PLUS, VITA_LATENCY_MODE_COUNT) == 6000);
  /* 15 and 20 Mbit/s away from home only when chosen: Auto never asks more than 10. */
  assert(latency_policy_away_kbps(VITA_LATENCY_MODE_HIGH, VITA_LATENCY_MODE_EXTREME_15) == 15000);
  assert(latency_policy_away_kbps(VITA_LATENCY_MODE_HIGH, VITA_LATENCY_MODE_EXTREME_20) == 20000);
  assert(VITA_AWAY_BITRATE_COUNT == VITA_LATENCY_MODE_COUNT);
  assert(latency_policy_away_kbps(VITA_LATENCY_MODE_EXTREME_20, VITA_AWAY_BITRATE_AUTO) == 10000);
  assert(latency_policy_away_kbps(VITA_LATENCY_MODE_MAX_PLUS, -7) == 6000);
}

/* catches: the one-time migration to the default firing again and overwriting a later choice, Extreme
 * included. An old config (marker 0) with any saved mode goes to it once; after the marker is
 * saved, the user's later choice survives every following load. */
static void test_migration_fires_once_and_choice_sticks(void) {
  VitaChiakiLatencyMode mode = VITA_LATENCY_MODE_ULTRA_LOW;
  int marker = 0;
  assert(latency_policy_migrate(&mode, &marker));
  assert(mode == VITA_LATENCY_MODE_MAX_PLUS);
  assert(marker == LATENCY_MODE_MIGRATION_CURRENT);

  mode = VITA_LATENCY_MODE_EXTREME; /* user picks Extreme: later loads leave it alone */
  assert(!latency_policy_migrate(&mode, &marker));
  assert(mode == VITA_LATENCY_MODE_EXTREME);

  mode = VITA_LATENCY_MODE_BALANCED; /* user picks 3 Mbit/s, config saved, next boot loads it */
  assert(!latency_policy_migrate(&mode, &marker));
  assert(mode == VITA_LATENCY_MODE_BALANCED);
  assert(marker == LATENCY_MODE_MIGRATION_CURRENT);
}

int main(void) {
  test_home_network_uses_the_ladder();
  test_steps();
  test_lower();
  test_psn_auto_is_three_quarters();
  test_psn_fixed_step_used_as_is();
  test_migration_fires_once_and_choice_sticks();
  printf("latency_policy_tests: all passed\n");
  return 0;
}
