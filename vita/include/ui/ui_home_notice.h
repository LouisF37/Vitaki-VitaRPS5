/**
 * @file ui_home_notice.h
 * @brief What Home has to say after a game (VitaPlay 0.1.31): the last one stopped suddenly
 *        (stream_marker.h), or the automatic test of an option has an answer (auto_test_run.h);
 *        and what it asks before one (0.1.35): the Wi-Fi is weak for the bitrate chosen; or before
 *        a session is deleted (0.1.37)
 *
 * One popup at a time, driven by ui_home.c as ui_update.h's: tick, input, draw, hints.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "session_history.h"
#include "ui/ui_component.h"
#include "ui/ui_hint_row.h"

/** ui_home_notice_tick() - @idle: Home shows its consoles and nothing is open over it. */
void ui_home_notice_tick(bool idle);

/** ui_home_notice_weak_wifi() - Before a connection at @kbps: opens the question "Weak Wi-Fi" when
 * the signal may not carry it, and returns true: the connection waits. Not asked again until the
 * app closes once the player kept his bitrate. */
bool ui_home_notice_weak_wifi(uint32_t kbps);

/** ui_home_notice_take_connect() - True once when that question was answered: connect now. A lower
 * bitrate, if chosen, is already in held_kbps (stream_state.h). */
bool ui_home_notice_take_connect(void);

/** ui_home_notice_delete_session() - Asks before @s leaves the Sessions page (0.1.37); @when: its
 * day and hour, as the page says them. */
void ui_home_notice_delete_session(const SessionRecord *s, const char *when);

bool ui_home_notice_open(void);
void ui_home_notice_input(const UiInput *in);
void ui_home_notice_draw(void);
int ui_home_notice_hints(UiHintItem out[UI_HINT_MAX_ITEMS]);
