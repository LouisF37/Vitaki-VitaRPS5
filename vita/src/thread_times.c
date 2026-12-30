// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* How long each thread of a stream ran (see thread_times.h). */

#include "thread_times.h"

#include <stdio.h>
#include <string.h>

#define ENTRY_FREE 0
#define ENTRY_BEING_WRITTEN (-1)

/* The names given when the threads are created: chiaki_thread_set_name(), and thread_watch_add()
 * for those that are not Chiaki's. */
static const struct {
  const char *name;
  ThreadKind kind;
} NAMES[] = {
    {"Chiaki Takion", THREAD_KIND_RECEIVE},
    {"Chiaki GKCrypt", THREAD_KIND_KEYS},
    {"VitaDecode", THREAD_KIND_DECODE},
    {"VitaPicture", THREAD_KIND_PICTURE},
    {"VitaAudio", THREAD_KIND_SOUND},
    {"VitaAudioDec", THREAD_KIND_SOUND_DECODE},
    {"VitaInput", THREAD_KIND_CONTROLS},
    {"VitaPlayCtrl", THREAD_KIND_WAKE},
    {"Chiaki Feedback Sender", THREAD_KIND_SEND},
    {"VitaScreen", THREAD_KIND_SCREEN},
    {"VitaLogWriter", THREAD_KIND_LOG},
    {"Chiaki Session", THREAD_KIND_CORE},
    {"Chiaki Ctrl", THREAD_KIND_CORE},
    {"Chiaki Congestion Control", THREAD_KIND_CORE},
    {"Chiaki Takion Send Buffer", THREAD_KIND_CORE},
    {"Chiaki Rudp Send Buffer", THREAD_KIND_CORE},
    {"Chiaki Holepunch WS", THREAD_KIND_CORE},
};

/* The fields of the line, in the order of ThreadKind. */
static const char *const FIELDS[THREAD_KIND_COUNT] = {
    "receive",  "keys", "decode", "picture", "sound", "sound_decode",
    "controls", "wake", "send",   "screen",  "log",   "core"};

ThreadKind thread_kind_of_name(const char *name) {
  for (size_t i = 0; name && i < sizeof(NAMES) / sizeof(NAMES[0]); i++) {
    if (strcmp(name, NAMES[i].name) == 0)
      return NAMES[i].kind;
  }
  return THREAD_KIND_NONE;
}

bool thread_times_add(ThreadTimes *times, int32_t id, ThreadKind kind) {
  if (id <= 0 || kind <= THREAD_KIND_NONE || kind >= THREAD_KIND_COUNT)
    return false;
  /* The number of a thread that has ended, given again before the table was read. */
  for (int i = 0; i < THREAD_TIMES_ENTRIES; i++) {
    ThreadTimesEntry *e = &times->entries[i];
    if (__atomic_load_n(&e->id, __ATOMIC_ACQUIRE) == id) {
      __atomic_store_n(&e->kind, (int32_t)kind, __ATOMIC_RELAXED);
      return true;
    }
  }
  for (int i = 0; i < THREAD_TIMES_ENTRIES; i++) {
    ThreadTimesEntry *e = &times->entries[i];
    int32_t expected = ENTRY_FREE;
    if (!__atomic_compare_exchange_n(&e->id, &expected, ENTRY_BEING_WRITTEN, false,
                                     __ATOMIC_ACQ_REL, __ATOMIC_RELAXED))
      continue;
    __atomic_store_n(&e->kind, (int32_t)kind, __ATOMIC_RELAXED);
    __atomic_store_n(&e->id, id, __ATOMIC_RELEASE);
    return true;
  }
  __atomic_fetch_add(&times->refused, 1, __ATOMIC_RELAXED);
  return false;
}

void thread_times_sample(ThreadTimes *times, ThreadTimesRead read, void *user,
                         uint32_t run_us[THREAD_KIND_COUNT]) {
  memset(run_us, 0, sizeof(run_us[0]) * THREAD_KIND_COUNT);
  for (int i = 0; i < THREAD_TIMES_ENTRIES; i++) {
    ThreadTimesEntry *e = &times->entries[i];
    const int32_t id = __atomic_load_n(&e->id, __ATOMIC_ACQUIRE);
    if (id <= 0)
      continue;
    uint64_t now_us = 0;
    if (!read(id, &now_us, user)) {
      e->seen_id = ENTRY_FREE;
      __atomic_store_n(&e->id, ENTRY_FREE, __ATOMIC_RELEASE);
      continue;
    }
    /* A smaller time: another thread that was given the same number. */
    if (e->seen_id == id && now_us >= e->seen_us)
      run_us[__atomic_load_n(&e->kind, __ATOMIC_RELAXED)] += (uint32_t)(now_us - e->seen_us);
    e->seen_id = id;
    e->seen_us = now_us;
  }
}

size_t thread_times_line(const ThreadTimesWindow *window, uint32_t refused, char *out,
                         size_t size) {
  int n =
      snprintf(out, size, "T|%llu|span_us=%u|cores=%d,%d,%d,%d", (unsigned long long)window->now_us,
               (unsigned)window->span_us, (int)window->core_us[0], (int)window->core_us[1],
               (int)window->core_us[2], (int)window->core_us[3]);
  size_t len = n > 0 ? (size_t)n : size;
  for (int i = 0; i < THREAD_KIND_COUNT && len < size; i++) {
    n = snprintf(out + len, size - len, "|%s=%u", FIELDS[i], (unsigned)window->run_us[i]);
    len = n > 0 ? len + (size_t)n : size;
  }
  if (len < size) {
    n = snprintf(out + len, size - len, "|refused=%u\n", (unsigned)refused);
    len = n > 0 ? len + (size_t)n : size;
  }
  return len < size ? len : 0;
}
