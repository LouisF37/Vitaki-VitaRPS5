// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/**
 * @file console_trial.h
 * @brief One thing asked of a PS5 in another way (VitaPlay 0.1.37, docs/design/streaming.md 22.4)
 *
 * The choice is ChiakiConsoleTrial (chiaki/session.h), in Settings, Advanced, Test options. What a
 * PS5 does with it is not known: when the stream does not start with it, ends by itself, sends
 * fewer pictures or damages them, the game goes on without it.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/** console_trial_label() - The choice's name in the settings; _name(), in the session log. */
const char *console_trial_label(int trial);
const char *console_trial_name(int trial);

/** console_trial_new_game() - The player pressed Connect: a choice given up may be tried again. */
void console_trial_new_game(void);

/** console_trial_for_stream() - What the stream about to start asks for; ChiakiConsoleTrial. */
int console_trial_for_stream(bool ps5, unsigned fps);

/** console_trial_give_up() - The stream ended by itself, before (@streamed false) or after its
 * first picture. True when a trial was on and may be why: the next stream goes without it. */
bool console_trial_give_up(bool streamed, const char *why);

/** console_trial_tick() - Once a second while a stream runs (UI thread). */
void console_trial_tick(uint32_t pictures_a_second);

/** console_trial_damaged() - Several pictures in a row were not whole though nothing was lost (UI
 * thread, VitaPlay 0.1.38): the options on trial that touch the picture are put back to their usual
 * value, and the stream comes back without them. Nothing happens when none is on. */
void console_trial_damaged(void);
