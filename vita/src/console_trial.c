// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* One thing asked of a PS5 in another way (see console_trial.h). */

#include "context.h"

#include "console_trial.h"

#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>

#include "host.h"
#include "host_input.h"
#include "host_metrics.h"
#include "logging.h"
#include "stream_watch.h"

/* Declared bitrate: said once more when the console's target has stayed low this long, at most once
 * in that time, to see if it brings the target back. */
#define DECLARE_LOW_PCT 80u
#define DECLARE_LOW_SECONDS 15u
#define DECLARE_GAP_US (60ull * 1000000ull)
/* A stream that ends by itself sooner than this after a message of ours: the message is why. */
#define DECLARE_BLAME_US (8ull * 1000000ull)

/* The link is said to be in trouble this long after it was. */
#define TROUBLE_KEEP_US (5ull * 1000000ull)

/* Set by the session's thread when a stream ends, read by the thread that starts the next one. */
static volatile bool s_given_up = false;
/* UI thread, but for s_declared_us that the session's thread reads at the end. */
static uint32_t s_few_run = 0;
static uint32_t s_low_seconds = 0;
static uint32_t s_asked_fps = 0;
static uint32_t s_first_kbps = 0;
static volatile uint64_t s_declared_us = 0;

const char *console_trial_label(int trial) {
  static const char *const LABELS[CHIAKI_CONSOLE_TRIAL_COUNT] = {"As usual", "Declared bitrate",
                                                                 "Sony's settings", "DualSense"};
  return trial > 0 && trial < CHIAKI_CONSOLE_TRIAL_COUNT ? LABELS[trial] : LABELS[0];
}

const char *console_trial_name(int trial) {
  static const char *const NAMES[CHIAKI_CONSOLE_TRIAL_COUNT] = {"none", "declared", "official",
                                                                "dualsense"};
  return trial > 0 && trial < CHIAKI_CONSOLE_TRIAL_COUNT ? NAMES[trial] : NAMES[0];
}

static void record(const char *what, int trial, unsigned value) {
  char rec[128];
  const int n = sceClibSnprintf(rec, sizeof(rec), "H|%ju|kind=trial|what=%s|trial=%s|value=%u\n",
                                (uintmax_t)sceKernelGetProcessTimeWide(), what,
                                console_trial_name(trial), value);
  if (n > 0)
    vita_log_record(rec, (size_t)n < sizeof(rec) ? (size_t)n : sizeof(rec) - 1);
}

void console_trial_new_game(void) {
  s_given_up = false;
}

int console_trial_for_stream(bool ps5, unsigned fps) {
  s_few_run = 0;
  s_low_seconds = 0;
  s_first_kbps = 0;
  s_declared_us = 0;
  const int trial = context.config.console_trial;
  s_asked_fps = fps;
  if (!ps5 || s_given_up)
    return CHIAKI_CONSOLE_TRIAL_NONE;
  return trial;
}

bool console_trial_give_up(bool streamed, const char *why) {
  const int trial = context.stream.session.console_trial;
  if (trial == CHIAKI_CONSOLE_TRIAL_NONE || s_given_up)
    return false;
  if (streamed &&
      (s_declared_us == 0 || sceKernelGetProcessTimeWide() - s_declared_us > DECLARE_BLAME_US))
    return false; /* it had been running: something else ended it */
  s_given_up = true;
  LOGW("TRIAL/GIVE_UP trial=%s streamed=%d (%s): the next stream goes without it",
       console_trial_name(trial), streamed ? 1 : 0, why ? why : "?");
  record("give_up", trial, streamed ? 1u : 0u);
  return true;
}

/* A PS5 sends as many pictures as it was asked for, even of a still menu. In the trial of 0.1.37
 * that asked for 120 it sent 30, and the game went on so for six minutes. */
static void pictures_tick(uint32_t pictures_a_second) {
  if (host_metrics_link_in_trouble(TROUBLE_KEEP_US)) {
    s_few_run = 0; /* the network's fault, not the trial's */
    return;
  }
  if (!too_few_pictures(&s_few_run, pictures_a_second, s_asked_fps))
    return;
  const int trial = context.stream.session.console_trial;
  s_few_run = 0;
  s_given_up = true;
  LOGW("TRIAL/GIVE_UP trial=%s pictures=%u a second of %u: reconnecting without it",
       console_trial_name(trial), (unsigned)pictures_a_second, (unsigned)s_asked_fps);
  record("too_few", trial, pictures_a_second);
  if (!host_request_stream_resync_for(HOST_START_TRIAL))
    LOGW("TRIAL reconnect refused (a stop is already under way)");
}

void console_trial_damaged(void) {
  if (context.stream.stop_requested || context.stream.fast_restart_active)
    return;
  const int trial = context.stream.session.console_trial;
  bool *const live[] = {&context.config.keep_pieces, &context.config.picture_thread,
                        &context.config.low_delay_decoder};
  unsigned off = 0;
  for (unsigned i = 0; i < sizeof(live) / sizeof(live[0]); i++) {
    if (!*live[i])
      continue;
    *live[i] = false;
    off |= 1u << i;
  }
  if (trial != CHIAKI_CONSOLE_TRIAL_NONE) {
    context.config.console_trial = CHIAKI_CONSOLE_TRIAL_NONE;
    s_given_up = true;
    off |= 1u << 3;
  }
  record("damaged", trial, off);
  if (off == 0) {
    LOGW("TRIAL/DAMAGED pictures not whole, and no option on trial to blame");
    return;
  }
  LOGW("TRIAL/DAMAGED pictures not whole: trial=%s, options off 0x%x, reconnecting",
       console_trial_name(trial), off);
  context.config_persist_pending = true;
  if (!host_request_stream_resync_for(HOST_START_TRIAL))
    LOGW("TRIAL reconnect refused (a stop is already under way)");
}

static void declared_tick(void) {
  const uint32_t target = context.stream.console_target_kbps;
  if (target == 0)
    return;
  if (s_first_kbps == 0) {
    s_first_kbps = target;
    record("first_target", CHIAKI_CONSOLE_TRIAL_DECLARED_BITRATE, target);
  }
  s_low_seconds = target * 100u < s_first_kbps * DECLARE_LOW_PCT ? s_low_seconds + 1 : 0;
  const uint64_t now_us = sceKernelGetProcessTimeWide();
  if (s_low_seconds < DECLARE_LOW_SECONDS ||
      (s_declared_us != 0 && now_us - s_declared_us < DECLARE_GAP_US))
    return;
  s_low_seconds = 0;
  s_declared_us = now_us;
  record("declare_again", CHIAKI_CONSOLE_TRIAL_DECLARED_BITRATE, target);
  const ChiakiErrorCode err =
      chiaki_stream_connection_declare_again(&context.stream.session.stream_connection);
  LOGD("TRIAL/DECLARE again target=%u first=%u result=%s", (unsigned)target, (unsigned)s_first_kbps,
       chiaki_error_string(err));
}

void console_trial_tick(uint32_t pictures_a_second) {
  if (context.stream.stop_requested || context.stream.fast_restart_active)
    return;
  const int trial = context.stream.session.console_trial;
  if (trial == CHIAKI_CONSOLE_TRIAL_NONE || s_given_up)
    return;
  pictures_tick(pictures_a_second);
  if (trial == CHIAKI_CONSOLE_TRIAL_DECLARED_BITRATE)
    declared_tick();
}
