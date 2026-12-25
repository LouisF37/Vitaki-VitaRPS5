/**
 * @file ui_home_notice.h
 * @brief What Home has to say after a game (VitaPlay 0.1.31): the last one stopped suddenly
 *        (stream_marker.h), or the automatic test of an option has an answer (auto_test_run.h)
 *
 * One popup at a time, driven by ui_home.c as ui_update.h's: tick, input, draw, hints.
 */
#pragma once

#include <stdbool.h>

#include "ui/ui_component.h"
#include "ui/ui_hint_row.h"

/** ui_home_notice_tick() - @idle: Home shows its consoles and nothing is open over it. */
void ui_home_notice_tick(bool idle);

bool ui_home_notice_open(void);
void ui_home_notice_input(const UiInput *in);
void ui_home_notice_draw(void);
int ui_home_notice_hints(UiHintItem out[UI_HINT_MAX_ITEMS]);
