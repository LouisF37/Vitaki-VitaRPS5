// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* How long each thread of a stream ran, in the session log (see thread_watch.h). */

#include "thread_watch.h"

#include <stdint.h>
#include <string.h>

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#include <chiaki/thread.h>

#include "logging.h"
#include "thread_times.h"

#define STREAM_PERIOD_US (1000 * 1000ULL)
/* Between streams nothing is written: the threads that have ended are only taken out of the table,
 * so that failed connections do not fill it. */
#define IDLE_PERIOD_US (5 * 1000 * 1000ULL)

static ThreadTimes s_times;

void thread_watch_add(SceUID id, const char *name) {
  thread_times_add(&s_times, id, thread_kind_of_name(name));
}

void thread_watch_init(void) {
  thread_watch_add(sceKernelGetThreadId(), "VitaScreen");
  chiaki_thread_set_named_cb(thread_watch_add);
}

static bool read_run_time(int32_t id, uint64_t *run_us, void *user) {
  (void)user;
  SceKernelThreadInfo info;
  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (sceKernelGetThreadInfo(id, &info) < 0)
    return false;
  *run_us = (uint64_t)info.runClocks;
  return true;
}

/* Time each core was busy since the last call, from the time the system counts as idle, as in
 * host_metrics.c: read here too, over the same second as the threads. */
static void read_cores(uint64_t span_us, int32_t busy_us[THREAD_TIMES_CORES]) {
  static uint64_t last_idle[THREAD_TIMES_CORES];
  for (int i = 0; i < THREAD_TIMES_CORES; i++)
    busy_us[i] = -1;
  SceKernelSystemInfo info;
  memset(&info, 0, sizeof(info));
  info.size = sizeof(info);
  if (sceKernelGetSystemInfo(&info) < 0)
    return;
  for (int i = 0; i < THREAD_TIMES_CORES; i++) {
    const uint64_t idle = (uint64_t)info.cpuInfo[i].idleClock;
    if (idle >= last_idle[i]) {
      const uint64_t rest = idle - last_idle[i];
      busy_us[i] = rest >= span_us ? 0 : (int32_t)(span_us - rest);
    }
    last_idle[i] = idle;
  }
}

void thread_watch_tick(bool streaming) {
  static bool was_streaming = false;
  static uint64_t last_us = 0;
  const uint64_t now_us = sceKernelGetProcessTimeWide();
  const uint64_t span_us = now_us - last_us;
  const bool began = streaming && !was_streaming;
  if (!began && span_us < (streaming ? STREAM_PERIOD_US : IDLE_PERIOD_US))
    return;
  was_streaming = streaming;
  last_us = now_us;

  ThreadTimesWindow window;
  window.now_us = now_us;
  window.span_us = (uint32_t)span_us;
  read_cores(span_us, window.core_us);
  thread_times_sample(&s_times, read_run_time, NULL, window.run_us);
  /* The first pass of a stream only sets the starting point. More than 5 s: the app was paused. */
  if (!streaming || began || span_us > IDLE_PERIOD_US)
    return;
  char rec[384];
  const size_t len = thread_times_line(&window, __atomic_load_n(&s_times.refused, __ATOMIC_RELAXED),
                                       rec, sizeof(rec));
  if (len > 0)
    vita_log_record(rec, len);
}
