// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* The time each thread ran, summed by what it does (vita/include/thread_times.h). */

#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>

#include "thread_times.h"

/* A made-up system: thread n exists when alive[n], and has run run[n] us. */
#define SYSTEM_THREADS 4096
static bool alive[SYSTEM_THREADS];
static uint64_t run[SYSTEM_THREADS];

static bool read_thread(int32_t id, uint64_t *run_us, void *user) {
  (void)user;
  assert(id > 0 && id < SYSTEM_THREADS);
  if (!alive[id])
    return false;
  *run_us = run[id];
  return true;
}

static void start(ThreadTimes *t, int32_t id, const char *name) {
  alive[id] = true;
  run[id] = 0;
  assert(thread_times_add(t, id, thread_kind_of_name(name)));
}

static int used(const ThreadTimes *t) {
  int n = 0;
  for (int i = 0; i < THREAD_TIMES_ENTRIES; i++)
    n += t->entries[i].id != 0;
  return n;
}

static void test_names(void) {
  assert(thread_kind_of_name("Chiaki Takion") == THREAD_KIND_RECEIVE);
  assert(thread_kind_of_name("Chiaki Takion Send Buffer") == THREAD_KIND_CORE);
  assert(thread_kind_of_name("VitaAudio") == THREAD_KIND_SOUND);
  assert(thread_kind_of_name("VitaAudioDec") == THREAD_KIND_SOUND_DECODE);
  assert(thread_kind_of_name("Chiaki Discovery") == THREAD_KIND_NONE);
  assert(thread_kind_of_name("") == THREAD_KIND_NONE);
  assert(thread_kind_of_name(NULL) == THREAD_KIND_NONE);
}

static void test_times(void) {
  static ThreadTimes t;
  uint32_t us[THREAD_KIND_COUNT];
  start(&t, 10, "Chiaki Takion");
  start(&t, 11, "Chiaki GKCrypt");
  start(&t, 12, "Chiaki GKCrypt");
  run[10] = 5000000; /* long before the first reading: not counted */
  thread_times_sample(&t, read_thread, NULL, us);
  for (int i = 0; i < THREAD_KIND_COUNT; i++)
    assert(us[i] == 0);

  run[10] += 300000;
  run[11] += 40000;
  run[12] += 2000;
  thread_times_sample(&t, read_thread, NULL, us);
  assert(us[THREAD_KIND_RECEIVE] == 300000);
  assert(us[THREAD_KIND_KEYS] == 42000); /* both key streams together */
  assert(us[THREAD_KIND_DECODE] == 0);

  thread_times_sample(&t, read_thread, NULL, us);
  assert(us[THREAD_KIND_RECEIVE] == 0);

  /* It ends: forgotten, and its place serves again. */
  alive[10] = false;
  thread_times_sample(&t, read_thread, NULL, us);
  assert(us[THREAD_KIND_RECEIVE] == 0 && used(&t) == 2);

  /* A number given again before the table was read: the new thread's kind, and no jump in time. */
  alive[11] = false;
  start(&t, 11, "VitaDecode");
  assert(used(&t) == 2);
  run[11] = 700;
  thread_times_sample(&t, read_thread, NULL, us);
  assert(us[THREAD_KIND_DECODE] == 0 && us[THREAD_KIND_KEYS] == 0);
  run[11] = 1700;
  thread_times_sample(&t, read_thread, NULL, us);
  assert(us[THREAD_KIND_DECODE] == 1000);
}

static void test_refusals(void) {
  static ThreadTimes t;
  uint32_t us[THREAD_KIND_COUNT];
  assert(!thread_times_add(&t, 0, THREAD_KIND_SEND));
  assert(!thread_times_add(&t, -2147483647, THREAD_KIND_SEND));
  assert(!thread_times_add(&t, 5, THREAD_KIND_NONE));
  assert(!thread_times_add(&t, 5, THREAD_KIND_COUNT));
  assert(used(&t) == 0 && t.refused == 0);
  for (int i = 0; i < THREAD_TIMES_ENTRIES; i++)
    start(&t, 100 + i, "Chiaki Session");
  assert(!thread_times_add(&t, 99, THREAD_KIND_SEND) && t.refused == 1);
  /* Ten sessions one after the other never fill it, as long as it is read between them. */
  for (int i = 0; i < THREAD_TIMES_ENTRIES; i++)
    alive[100 + i] = false;
  for (int s = 0; s < 10; s++) {
    thread_times_sample(&t, read_thread, NULL, us);
    assert(used(&t) == 0);
    for (int i = 0; i < 20; i++)
      start(&t, 200 + 20 * s + i, "Chiaki Ctrl");
    for (int i = 0; i < 20; i++)
      alive[200 + 20 * s + i] = false;
  }
  assert(t.refused == 1);
}

static void test_line(void) {
  ThreadTimesWindow w;
  memset(&w, 0, sizeof(w));
  w.now_us = 123456789012ULL;
  w.span_us = 1000250;
  w.core_us[0] = 490000;
  w.core_us[1] = 270000;
  w.core_us[2] = 290000;
  w.core_us[3] = -1;
  for (int i = 0; i < THREAD_KIND_COUNT; i++)
    w.run_us[i] = 100u + (unsigned)i;
  char line[384];
  const size_t len = thread_times_line(&w, 0, line, sizeof(line));
  assert(len == strlen(line));
  assert(strcmp(line,
                "T|123456789012|span_us=1000250|cores=490000,270000,290000,-1|receive=100|keys=101|"
                "decode=102|picture=103|sound=104|sound_decode=105|controls=106|wake=107|send=108|"
                "screen=109|log=110|core=111|refused=0\n") == 0);
  /* The largest values fit in what thread_watch.c gives it, and a line cut short is no line. */
  w.now_us = UINT64_MAX;
  w.span_us = UINT32_MAX;
  for (int i = 0; i < THREAD_TIMES_CORES; i++)
    w.core_us[i] = INT32_MIN;
  for (int i = 0; i < THREAD_KIND_COUNT; i++)
    w.run_us[i] = UINT32_MAX;
  const size_t longest = thread_times_line(&w, UINT32_MAX, line, sizeof(line));
  assert(longest > 0);
  for (size_t size = 0; size <= longest; size++)
    assert(thread_times_line(&w, UINT32_MAX, line, size) == 0);
  assert(thread_times_line(&w, UINT32_MAX, line, longest + 1) == longest);
}

/* Several threads add while one reads: nothing lost, nothing counted twice. */
#define ADDERS 4
#define EACH 10
static ThreadTimes shared;

static void *adder(void *arg) {
  const int base = 1000 + 100 * *(const int *)arg;
  for (int i = 0; i < EACH; i++)
    assert(thread_times_add(&shared, base + i, THREAD_KIND_CORE));
  return NULL;
}

static void test_together(void) {
  pthread_t threads[ADDERS];
  int numbers[ADDERS];
  uint32_t us[THREAD_KIND_COUNT];
  for (int i = 0; i < ADDERS * 100; i++)
    alive[1000 + i] = true;
  for (int i = 0; i < ADDERS; i++) {
    numbers[i] = i;
    assert(pthread_create(&threads[i], NULL, adder, &numbers[i]) == 0);
  }
  for (int i = 0; i < 1000; i++) {
    thread_times_sample(&shared, read_thread, NULL, us);
    assert(us[THREAD_KIND_CORE] == 0);
  }
  for (int i = 0; i < ADDERS; i++)
    pthread_join(threads[i], NULL);
  thread_times_sample(&shared, read_thread, NULL, us);
  for (int i = 0; i < ADDERS * 100; i++)
    run[1000 + i] = 7;
  thread_times_sample(&shared, read_thread, NULL, us);
  assert(us[THREAD_KIND_CORE] == 7 * ADDERS * EACH && used(&shared) == ADDERS * EACH);
}

int main(void) {
  test_names();
  test_times();
  test_refusals();
  test_line();
  test_together();
  printf("thread times tests: all passed\n");
  return 0;
}
