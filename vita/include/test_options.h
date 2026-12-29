/**
 * @file test_options.h
 * @brief The options on trial, as one list (VitaPlay 0.1.31)
 *
 * Settings, Advanced, Test options holds them one by one (ui_settings.c). This list serves what
 * looks at all of them: how many are not at their usual value, putting them all back after a game
 * that ended suddenly, and the automatic test of one of them.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

/** What the automatic test can turn on and off during a game. The numbers are written in
 * config.toml: add at the end. */
typedef enum {
  AUTO_TEST_NONE = 0,
  AUTO_TEST_LATE_DRAW,
  AUTO_TEST_CATCHUP,
  AUTO_TEST_SKIP_REPEATS,
  AUTO_TEST_LATE_WAIT,
  AUTO_TEST_PLAIN_PICTURE,
  AUTO_TEST_DAMAGE_REPORTS,
  AUTO_TEST_LOSS_REPORTS,
  AUTO_TEST_FAST_DISPLAY,
  AUTO_TEST_DRAW_MARGIN,
  AUTO_TEST_AUTO_MARGIN, /* 0.1.33 */
  AUTO_TEST_DIRECT,
  AUTO_TEST_EARLY_DAMAGE,
  AUTO_TEST_REPORT_ONLY,
  AUTO_TEST_PATIENT_REQUEST,
  AUTO_TEST_OPTION_COUNT
} AutoTestOption;

/** test_options_changed() - How many are not at their usual value; their names, separated by
 * commas, go in @names (NULL for none). */
int test_options_changed(char *names, size_t size);

/** test_options_reset() - Put every one back to its usual value, now and in config.toml. */
void test_options_reset(void);

/** auto_test_option_label() - The option's name, "None" for AUTO_TEST_NONE. */
const char *auto_test_option_label(int option);

/** auto_test_option_get() / _set() - Whether the option is on; turn it on or off at once, without
 * saving. */
bool auto_test_option_get(int option);
void auto_test_option_set(int option, bool on);

#define AUTO_TEST_NEEDS_MAX 3

/** auto_test_needs_take() - Give the other options the value @option needs to do anything (Smooth
 * late draw on for the draw margins), without saving; what they were goes in @before. */
void auto_test_needs_take(int option, bool before[AUTO_TEST_NEEDS_MAX]);

/** auto_test_needs_met() - They still have that value: the player changed none of them. */
bool auto_test_needs_met(int option);

/** auto_test_needs_give_back() - Put them back as they were. */
void auto_test_needs_give_back(int option, const bool before[AUTO_TEST_NEEDS_MAX]);

/** auto_test_option_idle_text() - What to say when the option had nothing to do. */
const char *auto_test_option_idle_text(int option);
