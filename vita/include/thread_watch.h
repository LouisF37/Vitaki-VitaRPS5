// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

#include <stdbool.h>

#include <psp2/types.h>

/** thread_watch_init() - From here on, the threads that get a name are noted (thread_times.h), and
 * the calling one as the screen's. main(), before any other thread is created. */
void thread_watch_init(void);

/** thread_watch_add() - Notes a thread that chiaki_thread_set_name() does not name. Any thread. */
void thread_watch_add(SceUID id, const char *name);

/** thread_watch_tick() - Once a second during a stream, writes the `T|` record: how long each
 * thread ran, by what it does. The log's writer thread, at every pass: it is the last one served,
 * so that the reading never holds a picture, a packet or the sound. */
void thread_watch_tick(bool streaming);
