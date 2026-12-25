/**
 * @file ui_splash_timeline.c
 * @brief The splash's timeline maths (see ui_splash_timeline.h)
 */

#include "ui/ui_splash_timeline.h"

#include <math.h>

/** The larger of two floats. */
/* Ease-out cubic on 0..1 (clamped). */
static float ui_splash_ease_out_cubic(float u) {
  u = u < 0.0f ? 0.0f : (u > 1.0f ? 1.0f : u);
  const float v = 1.0f - u;
  return 1.0f - v * v * v;
}

static float max_f(float a, float b) {
  return a > b ? a : b;
}

float ui_splash_dissolve_start_ms(const UiSplashTiming *t, float loaded_ms) {
  return max_f(loaded_ms, t->min_hold_ms);
}

float ui_splash_skip_dissolve_start_ms(const UiSplashTiming *t, float now_ms,
                                       float dissolve_start_ms) {
  const float skipped = max_f(now_ms, t->logo_in_ms);
  return skipped < dissolve_start_ms ? skipped : dissolve_start_ms;
}

bool ui_splash_dissolve_done(const UiSplashTiming *t, float since_d_ms) {
  return since_d_ms >= t->dissolve_ms;
}

float ui_splash_timeline_home_opacity(const UiSplashTiming *t, float since_d_ms) {
  if (since_d_ms <= t->ui_start_ms)
    return 0.0f;
  return ui_splash_ease_out_cubic((since_d_ms - t->ui_start_ms) / t->ui_fade_ms);
}

bool ui_splash_timeline_home_input_enabled(const UiSplashTiming *t, float since_d_ms) {
  return since_d_ms >= t->ui_start_ms + t->ui_fade_ms;
}
