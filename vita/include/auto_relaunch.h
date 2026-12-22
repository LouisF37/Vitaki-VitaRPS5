/* VitaPlay beta 1, patch 17: automatic relaunch when the console's target bitrate has collapsed on
 * a healthy link (docs/design/streaming.md 11.6).
 *
 * The PS5 lowers its target bitrate after packet loss in steps far larger than it ever raises it
 * (sessions of 15-18/12/2026: about +25 to +50 kbps a second on clean stretches, drops of hundreds
 * of kbps), so over a session the target ratchets down; only a new session starts again at the
 * full rate (30/10: 4 384 back to 9 708 kbps after a reconnect). This module decides, once a
 * second, whether to reconnect. Pure: no Vita calls, no globals; the caller (host_metrics.c) feeds
 * it and carries out the decision. Tested natively in test/auto_relaunch_tests.c. */
#ifndef VITAPLAY_AUTO_RELAUNCH_H
#define VITAPLAY_AUTO_RELAUNCH_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* The target counts as collapsed below this share of the stream's first target, unless the player
 * picked 60 or 70 (Settings > Advanced, VitaPlay beta 2). */
#define AUTO_RELAUNCH_LOW_PCT 50u
/* Seconds in a row the target must stay collapsed on a healthy link. */
#define AUTO_RELAUNCH_LOW_SECONDS 60u
/* Packet loss over those seconds must stay under this, in thousandths (0.5 %). */
#define AUTO_RELAUNCH_MAX_LOSS_PER_MILLE 5u
/* Wi-Fi signal (sceNetCtl RSSI percentage) every one of those seconds. 80 until beta 3: Louis's
 * home Wi-Fi reached it in 25 of 2 136 s on 21/12/2026, so the relaunch could never fire; at 50 it
 * would have fired at 36 min in that session (streaming.md 14.2). */
#define AUTO_RELAUNCH_MIN_RSSI 50
/* At most one relaunch in this time, kept across streams. */
#define AUTO_RELAUNCH_GAP_US (5ull * 60ull * 1000000ull)

typedef enum auto_relaunch_event_t {
  AUTO_RELAUNCH_NONE = 0,   /* nothing new */
  AUTO_RELAUNCH_START_SEEN, /* the stream's first target was recorded */
  AUTO_RELAUNCH_WATCHING,   /* one more collapsed second on a healthy link */
  AUTO_RELAUNCH_RUN_ENDED,  /* a run of such seconds ended (target back up, or weak signal) */
  AUTO_RELAUNCH_RUN_LOSSY,  /* the run reached its length with too much loss: restarted */
  AUTO_RELAUNCH_COOLDOWN,   /* would relaunch, but the last one was less than 5 min ago */
  AUTO_RELAUNCH_FIRE,       /* reconnect now */
} AutoRelaunchEvent;

typedef struct auto_relaunch_t {
  uint32_t start_kbps;   /* the stream's first target, 0 until seen */
  uint32_t low_seconds;  /* collapsed healthy seconds in a row */
  uint32_t run_received; /* packets over those seconds */
  uint32_t run_lost;
  bool fired_before;     /* kept across streams */
  uint64_t last_fire_us; /* kept across streams */
  uint32_t low_pct;      /* threshold in percent; the caller may change it at any second */
} AutoRelaunch;

static inline void auto_relaunch_init(AutoRelaunch *ar) {
  memset(ar, 0, sizeof(*ar));
  ar->low_pct = AUTO_RELAUNCH_LOW_PCT;
}

static inline void auto_relaunch_end_run(AutoRelaunch *ar) {
  ar->low_seconds = 0;
  ar->run_received = 0;
  ar->run_lost = 0;
}

/* A new stream (first connect or reconnect): forget its first target, keep the last relaunch. */
static inline void auto_relaunch_new_stream(AutoRelaunch *ar) {
  ar->start_kbps = 0;
  auto_relaunch_end_run(ar);
}

static inline uint32_t auto_relaunch_sat_add(uint32_t a, uint32_t b) {
  return a > UINT32_MAX - b ? UINT32_MAX : a + b;
}

/* Whether `target_kbps` is under `low_pct` percent of `start_kbps` (0 = AUTO_RELAUNCH_LOW_PCT). */
static inline bool auto_relaunch_is_low(uint32_t target_kbps, uint32_t start_kbps,
                                        uint32_t low_pct) {
  uint32_t pct = low_pct ? low_pct : AUTO_RELAUNCH_LOW_PCT;
  return (uint64_t)target_kbps * 100u < (uint64_t)start_kbps * pct;
}

/* Once a second. target_kbps: the console's latest target (0 = none yet); rssi: Wi-Fi signal
 * percentage (negative = unknown); received and lost: packets this second. */
static inline AutoRelaunchEvent auto_relaunch_second(AutoRelaunch *ar, uint32_t target_kbps,
                                                     int rssi, uint32_t received, uint32_t lost,
                                                     uint64_t now_us) {
  if (target_kbps == 0)
    return AUTO_RELAUNCH_NONE;
  if (ar->start_kbps == 0) {
    ar->start_kbps = target_kbps;
    return AUTO_RELAUNCH_START_SEEN;
  }
  if (!auto_relaunch_is_low(target_kbps, ar->start_kbps, ar->low_pct) ||
      rssi < AUTO_RELAUNCH_MIN_RSSI) {
    bool had_run = ar->low_seconds > 0;
    auto_relaunch_end_run(ar);
    return had_run ? AUTO_RELAUNCH_RUN_ENDED : AUTO_RELAUNCH_NONE;
  }
  ar->low_seconds = auto_relaunch_sat_add(ar->low_seconds, 1u);
  ar->run_received = auto_relaunch_sat_add(ar->run_received, received);
  ar->run_lost = auto_relaunch_sat_add(ar->run_lost, lost);
  if (ar->low_seconds < AUTO_RELAUNCH_LOW_SECONDS)
    return AUTO_RELAUNCH_WATCHING;
  uint64_t total = (uint64_t)ar->run_received + ar->run_lost;
  if (total == 0 || (uint64_t)ar->run_lost * 1000u >= total * AUTO_RELAUNCH_MAX_LOSS_PER_MILLE) {
    auto_relaunch_end_run(ar);
    return AUTO_RELAUNCH_RUN_LOSSY;
  }
  if (ar->fired_before && now_us - ar->last_fire_us < AUTO_RELAUNCH_GAP_US)
    return AUTO_RELAUNCH_COOLDOWN;
  ar->fired_before = true;
  ar->last_fire_us = now_us;
  auto_relaunch_end_run(ar);
  return AUTO_RELAUNCH_FIRE;
}

#endif /* VITAPLAY_AUTO_RELAUNCH_H */
