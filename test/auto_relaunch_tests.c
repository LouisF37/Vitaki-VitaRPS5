// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for the automatic relaunch decision, vita/include/auto_relaunch.h (VitaPlay
// beta 1, patch 17). Run with ./tools/native_tests.sh, or:
//   cc -std=c99 -Wall -Wextra -I vita/include test/auto_relaunch_tests.c -o /tmp/ar_tests

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "auto_relaunch.h"

#define SEC 1000000ull

/* n seconds at the given target, signal and packets; returns the last event. */
static AutoRelaunchEvent run(AutoRelaunch *ar, uint64_t *now, uint32_t n, uint32_t target, int rssi,
                             uint32_t received, uint32_t lost) {
  AutoRelaunchEvent e = AUTO_RELAUNCH_NONE;
  for (uint32_t i = 0; i < n; i++) {
    *now += SEC;
    e = auto_relaunch_second(ar, target, rssi, received, lost, *now);
  }
  return e;
}

static void test_fires_after_60_healthy_low_seconds(void) {
  AutoRelaunch ar;
  auto_relaunch_init(&ar);
  uint64_t now = 0;
  assert(run(&ar, &now, 1, 5825, 95, 500, 0) == AUTO_RELAUNCH_START_SEEN);
  assert(ar.start_kbps == 5825);
  // 2 912 kbps is exactly 49.99 %: low. 59 seconds watch, the 60th fires.
  assert(run(&ar, &now, 59, 2912, 95, 500, 1) == AUTO_RELAUNCH_WATCHING);
  assert(run(&ar, &now, 1, 2912, 95, 500, 1) == AUTO_RELAUNCH_FIRE);
  assert(ar.low_seconds == 0);
}

static void test_half_of_start_is_not_low(void) {
  AutoRelaunch ar;
  auto_relaunch_init(&ar);
  uint64_t now = 0;
  run(&ar, &now, 1, 6000, 95, 500, 0);
  assert(!auto_relaunch_is_low(3000, 6000, 50));
  assert(run(&ar, &now, 120, 3000, 95, 500, 0) == AUTO_RELAUNCH_NONE);
}

static void test_weak_signal_ends_the_run(void) {
  AutoRelaunch ar;
  auto_relaunch_init(&ar);
  uint64_t now = 0;
  run(&ar, &now, 1, 6000, 95, 500, 0);
  assert(run(&ar, &now, 30, 2000, 95, 500, 0) == AUTO_RELAUNCH_WATCHING);
  assert(run(&ar, &now, 1, 2000, 49, 500, 0) == AUTO_RELAUNCH_RUN_ENDED);
  assert(run(&ar, &now, 1, 2000, -1, 500, 0) == AUTO_RELAUNCH_NONE);  // unknown signal
  // A fresh run needs the full 60 s again; 50 is enough signal (beta 3).
  assert(run(&ar, &now, 59, 2000, 50, 500, 0) == AUTO_RELAUNCH_WATCHING);
  assert(run(&ar, &now, 1, 2000, 50, 500, 0) == AUTO_RELAUNCH_FIRE);
}

static void test_lossy_run_restarts(void) {
  AutoRelaunch ar;
  auto_relaunch_init(&ar);
  uint64_t now = 0;
  run(&ar, &now, 1, 6000, 95, 1000, 0);
  // 5 lost per 995 received = 0.5 % exactly: too much (the limit is under 0.5 %).
  assert(run(&ar, &now, 60, 2000, 95, 995, 5) == AUTO_RELAUNCH_RUN_LOSSY);
  // 4 per 996 = 0.4 %: fires after a new 60 s run.
  assert(run(&ar, &now, 60, 2000, 95, 996, 4) == AUTO_RELAUNCH_FIRE);
}

static void test_no_packets_is_not_healthy(void) {
  AutoRelaunch ar;
  auto_relaunch_init(&ar);
  uint64_t now = 0;
  run(&ar, &now, 1, 6000, 95, 0, 0);
  assert(run(&ar, &now, 60, 2000, 95, 0, 0) == AUTO_RELAUNCH_RUN_LOSSY);
}

static void test_cooldown_across_streams(void) {
  AutoRelaunch ar;
  auto_relaunch_init(&ar);
  uint64_t now = 0;
  run(&ar, &now, 1, 6000, 95, 500, 0);
  assert(run(&ar, &now, 60, 2000, 95, 500, 0) == AUTO_RELAUNCH_FIRE);
  // The reconnect: a new stream, its own first target.
  auto_relaunch_new_stream(&ar);
  assert(ar.fired_before && ar.start_kbps == 0);
  assert(run(&ar, &now, 1, 5000, 95, 500, 0) == AUTO_RELAUNCH_START_SEEN);
  // Collapsed again: 60 s later the 5 minutes since the last relaunch are not over.
  assert(run(&ar, &now, 60, 2000, 95, 500, 0) == AUTO_RELAUNCH_COOLDOWN);
  // Still collapsed: it waits, then fires once 5 minutes have passed since the last one.
  uint64_t fired_at = ar.last_fire_us;
  AutoRelaunchEvent e = AUTO_RELAUNCH_NONE;
  while (e != AUTO_RELAUNCH_FIRE) {
    now += SEC;
    e = auto_relaunch_second(&ar, 2000, 95, 500, 0, now);
    assert(e == AUTO_RELAUNCH_COOLDOWN || e == AUTO_RELAUNCH_FIRE);
  }
  assert(now - fired_at == AUTO_RELAUNCH_GAP_US);
}

static void test_no_target_changes_nothing(void) {
  AutoRelaunch ar;
  auto_relaunch_init(&ar);
  uint64_t now = 0;
  assert(run(&ar, &now, 10, 0, 95, 500, 0) == AUTO_RELAUNCH_NONE);
  assert(ar.start_kbps == 0);
  run(&ar, &now, 1, 6000, 95, 500, 0);
  run(&ar, &now, 10, 2000, 95, 500, 0);
  // A second without a target (no quality message yet) neither counts nor ends the run.
  assert(run(&ar, &now, 1, 0, 95, 500, 0) == AUTO_RELAUNCH_NONE);
  assert(ar.low_seconds == 10);
}

/* VitaPlay beta 2: the threshold is 50, 60 or 70 percent of the start target. */
static void test_threshold_60_and_70(void) {
  assert(auto_relaunch_is_low(3500, 6000, 60));
  assert(!auto_relaunch_is_low(3600, 6000, 60));
  assert(auto_relaunch_is_low(4100, 6000, 70));
  assert(!auto_relaunch_is_low(4200, 6000, 70));
  assert(!auto_relaunch_is_low(3500, 6000, 0));  // 0 means the default 50
  AutoRelaunch ar;
  auto_relaunch_init(&ar);
  assert(ar.low_pct == AUTO_RELAUNCH_LOW_PCT);
  ar.low_pct = 70;
  uint64_t now = 0;
  run(&ar, &now, 1, 6000, 95, 500, 0);
  // 4 000 kbps is 67 % of the start: low at 70 %, so a healthy minute there relaunches.
  assert(run(&ar, &now, 59, 4000, 95, 500, 0) == AUTO_RELAUNCH_WATCHING);
  assert(run(&ar, &now, 1, 4000, 95, 500, 0) == AUTO_RELAUNCH_FIRE);
}

int main(void) {
  test_fires_after_60_healthy_low_seconds();
  test_threshold_60_and_70();
  test_half_of_start_is_not_low();
  test_weak_signal_ends_the_run();
  test_lossy_run_restarts();
  test_no_packets_is_not_healthy();
  test_cooldown_across_streams();
  test_no_target_changes_nothing();
  printf("auto_relaunch_tests: all passed\n");
  return 0;
}
