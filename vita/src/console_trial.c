// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* One thing asked of a PS5 in another way (see console_trial.h). */

#include "context.h"

#include "console_trial.h"

#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>

#include "host.h"
#include "host_input.h"
#include "logging.h"
#include "stream_watch.h"

/* Declared bitrate: said once more when the console's target has stayed low this long, at most once
 * in that time, to see if it brings the target back. */
#define DECLARE_LOW_PCT 80u
#define DECLARE_LOW_SECONDS 15u
#define DECLARE_GAP_US (60ull * 1000000ull)
/* A stream that ends by itself sooner than this after a message of ours: the message is why. */
#define DECLARE_BLAME_US (8ull * 1000000ull)

/* Set by the session's thread when a stream ends, read by the thread that starts the next one. */
static volatile bool s_given_up = false;
/* UI thread, but for s_declared_us that the session's thread reads at the end. */
static uint32_t s_many_run = 0;
static uint32_t s_low_seconds = 0;
static uint32_t s_first_kbps = 0;
static volatile uint64_t s_declared_us = 0;

const char *console_trial_label(int trial) {
  static const char *const LABELS[CHIAKI_CONSOLE_TRIAL_COUNT] = {
      "As usual", "Fast sending", "Declared bitrate", "Sony's settings", "DualSense"};
  return trial > 0 && trial < CHIAKI_CONSOLE_TRIAL_COUNT ? LABELS[trial] : LABELS[0];
}

const char *console_trial_name(int trial) {
  static const char *const NAMES[CHIAKI_CONSOLE_TRIAL_COUNT] = {"none", "fast_sending", "declared",
                                                                "official", "dualsense"};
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
  s_many_run = 0;
  s_low_seconds = 0;
  s_first_kbps = 0;
  s_declared_us = 0;
  const int trial = context.config.console_trial;
  if (!ps5 || s_given_up || (trial == CHIAKI_CONSOLE_TRIAL_FAST_SENDING && fps != 60))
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

uint32_t console_trial_kbps(uint32_t console_kbps) {
  const ChiakiSession *session = &context.stream.session;
  const unsigned int asked = chiaki_session_asked_kbps(session);
  const unsigned int wanted = session->connect_info.video_profile.bitrate;
  if (asked == wanted || asked == 0)
    return console_kbps;
  return (uint32_t)((uint64_t)console_kbps * wanted / asked);
}

static void fast_sending_tick(uint32_t pictures_a_second) {
  if (!too_many_pictures(&s_many_run, pictures_a_second))
    return;
  s_many_run = 0;
  s_given_up = true;
  LOGW("TRIAL/GIVE_UP trial=fast_sending pictures=%u a second: reconnecting without it",
       (unsigned)pictures_a_second);
  record("too_many", CHIAKI_CONSOLE_TRIAL_FAST_SENDING, pictures_a_second);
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
  switch (context.stream.session.console_trial) {
    case CHIAKI_CONSOLE_TRIAL_FAST_SENDING:
      fast_sending_tick(pictures_a_second);
      break;
    case CHIAKI_CONSOLE_TRIAL_DECLARED_BITRATE:
      declared_tick();
      break;
    default:
      break;
  }
}
