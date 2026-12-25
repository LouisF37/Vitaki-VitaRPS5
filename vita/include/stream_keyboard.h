// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/*
 * The Vita's keyboard for the PS5 (VitaPlay 0.1.30, Settings, Advanced, Test options, off by
 * default): when a game or the PS5 waits for text, the Vita's own keyboard opens over the picture,
 * and what is typed goes to the console.
 *
 * The console's messages come on the control thread, which holds its own lock while it calls: they
 * are only noted there. The UI thread opens the keyboard and answers.
 */
#pragma once

#include <stdbool.h>

/** Control thread: the console waits for text (@text is what the field holds, may be NULL), or no
 * longer does. */
void stream_keyboard_note_open(const char *text);
void stream_keyboard_note_close(void);

/** stream_keyboard_tick() - UI thread, once per pass of the stream. */
void stream_keyboard_tick(void);

/** stream_keyboard_stop() - UI thread, when the stream ends: closes the keyboard. */
void stream_keyboard_stop(void);

/** stream_keyboard_before_swap() - UI thread: the system draws the keyboard into the picture about
 * to be shown. Nothing when it is closed. */
void stream_keyboard_before_swap(void);
