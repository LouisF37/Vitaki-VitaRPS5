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
