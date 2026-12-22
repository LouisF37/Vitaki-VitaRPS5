/**
 * @file ui_steps.h
 * @brief One stage of a connect flow, as the Connecting screen lists it (ui_connecting.c draws
 *        them; UI_STEPS_MAX is the most a flow has).
 */

#pragma once

/** One step. Strings are borrowed; they must stay valid and unchanged while they are shown
 * (the width of the current step's title is cached by pointer). */
typedef struct ui_step_t {
  const char *title;
  const char *detail;
} UiStep;
