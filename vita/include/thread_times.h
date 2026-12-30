// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/**
 * @file thread_times.h
 * @brief How long each thread of a stream ran, by what it does (VitaPlay 0.1.36,
 *        docs/design/streaming.md 21.1)
 *
 * The load of the cores (`cpu=` of `S|`) says that a core is busy, not with what: a third of it had
 * no known owner in the logs of December 2026. The threads are told to a small table when they are
 * created; once a second the time each has run is read and summed by kind.
 *
 * Adding is for any thread, without a lock; sampling is for one thread, always the same. Pure: no
 * Vita call, tested in test/thread_times_tests.c. thread_watch.c does the reading.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** Room for the threads of two streams: those of the last one are only forgotten when they are
 * read.
 */
#define THREAD_TIMES_ENTRIES 48
/** The application's three cores, then the system's. */
#define THREAD_TIMES_CORES 4

typedef enum thread_kind_t {
  THREAD_KIND_RECEIVE = 0,  /**< the network's packets: seal, decryption, pictures put together */
  THREAD_KIND_KEYS,         /**< the key streams, computed ahead */
  THREAD_KIND_DECODE,       /**< hands the pictures to the decoder and waits for them */
  THREAD_KIND_PICTURE,      /**< Picture thread */
  THREAD_KIND_SOUND,        /**< plays the sound; decodes it too with Light reception */
  THREAD_KIND_SOUND_DECODE, /**< decodes it with Light reception and Sound reserve */
  THREAD_KIND_CONTROLS,     /**< reads the buttons, the touch panels and the motion sensors */
  THREAD_KIND_WAKE,         /**< waits for the buttons' next reading (Faster display) */
  THREAD_KIND_SEND,         /**< sends the controls */
  THREAD_KIND_SCREEN,       /**< draws, and what is done once a second */
  THREAD_KIND_LOG,          /**< writes the session log */
  THREAD_KIND_CORE,         /**< the other threads of the core: session, control, resends... */
  THREAD_KIND_COUNT,
  THREAD_KIND_NONE = -1
} ThreadKind;

typedef struct thread_times_entry_t {
  int32_t id;   /**< 0 free, -1 being written, otherwise the thread */
  int32_t kind; /**< ThreadKind */
  /* The sampling thread's own. */
  int32_t seen_id;
  uint64_t seen_us;
} ThreadTimesEntry;

/** All zeroes is a valid empty table. */
typedef struct thread_times_t {
  ThreadTimesEntry entries[THREAD_TIMES_ENTRIES];
  uint32_t refused; /**< threads there was no room for */
} ThreadTimes;

/** One line of the log. */
typedef struct thread_times_window_t {
  uint64_t now_us;
  uint32_t span_us;
  int32_t core_us[THREAD_TIMES_CORES]; /**< time each core was busy, -1 unknown */
  uint32_t run_us[THREAD_KIND_COUNT];
} ThreadTimesWindow;

/** Time a thread has run since it was created. False: there is no such thread any more. */
typedef bool (*ThreadTimesRead)(int32_t id, uint64_t *run_us, void *user);

/** What a thread of this name does; THREAD_KIND_NONE for one that has nothing to do with a stream.
 */
ThreadKind thread_kind_of_name(const char *name);

/** Any thread. False when nothing was added: a bad id, no kind, or no room. */
bool thread_times_add(ThreadTimes *times, int32_t id, ThreadKind kind);

/** The time each kind ran since the last call, into run_us. A thread seen for the first time counts
 *  from the next call on; one that has ended is forgotten. */
void thread_times_sample(ThreadTimes *times, ThreadTimesRead read, void *user,
                         uint32_t run_us[THREAD_KIND_COUNT]);

/** The `T|` line, with its '\n'. Returns its length, 0 when it does not fit. */
size_t thread_times_line(const ThreadTimesWindow *window, uint32_t refused, char *out, size_t size);
