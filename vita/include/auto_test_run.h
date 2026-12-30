/**
 * @file auto_test_run.h
 * @brief Runs the automatic test of an option (auto_test.h) on the stream. UI thread only.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "auto_test.h"

/** auto_test_run_second() - Once a second of stream: starts the test chosen in Test options, turns
 * the option on and off at its time, and stops it if the player changes the option himself. */
void auto_test_run_second(uint32_t delay_ms, uint32_t shown, uint32_t target, uint32_t freezes);

/** auto_test_run_text() - Where the test stands, for the stream menu; NULL when none runs. */
const char *auto_test_run_text(void);

/** auto_test_run_notice() - "Automatic test done", for a few seconds after its end, else NULL. */
const char *auto_test_run_notice(void);

/** auto_test_run_held() - The game was cut before the end of the test: it goes on with the next
 * game, for ten minutes. Home says so once. */
bool auto_test_run_held(void);

/** auto_test_run_take_result() - On Home, once the game is over: ends the test, puts the option
 * back as it was and gives what was measured. False when there is nothing to say, or when the
 * player did not end the game himself (auto_test_run_held()). */
bool auto_test_run_take_result(int *option, AutoTestResult *result);
