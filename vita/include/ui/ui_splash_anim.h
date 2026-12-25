/**
 * @file ui_splash_anim.h
 * @brief VitaPlay start-up animation: what is shown when (pure, host-tested)
 *
 * The design of 20/12/2026 (the animations video): the VitaPlay mark is traced in white with an
 * accent glow, then filled, the accent ribbon sweeps across it from the left, "VitaPlay" rises in
 * under it, and a thin light bar runs under the word while the app loads. When loading is done
 * (or a button skips), the mark flies to its place in the top bar while Home fades in. Nothing of
 * VitaRPS5's particle splash is left. 0.1.29 plays it in 0.7 s instead of 1.6: loading ends before
 * the animation did, so Home waited about a second for nothing. Times in milliseconds; tested in
 * test/ui_splash_anim_tests.c.
 */
#pragma once

#include <stdbool.h>

/** Every element's state at one moment. */
typedef struct {
  float trace;     /* 0..1 of the outline drawn */
  float outline;   /* 0..1 opacity of the outline (it fades as the fill comes) */
  float fill;      /* 0..1 opacity of the white mark */
  float wave;      /* 0..1 of the accent ribbon shown, from the left */
  float word;      /* 0..1 opacity of "VitaPlay" */
  float word_rise; /* pixels the word still has to rise */
  float bar;       /* 0..1 opacity of the light bar */
  float bar_phase; /* 0..1 position of the light on it */
  float fly;       /* 0..1 of the way from the centre to the top bar */
} SplashFrame;

/** When the intro has played and the mark may fly (the earliest end of the hold). */
#define SPLASH_ANIM_INTRO_MS 700.0f
/** How long the flight to the top bar takes (Home fades in over the same time). */
#define SPLASH_ANIM_FLY_MS 300.0f

/**
 * splash_anim_at() - The frame @since_start_ms after the splash started; @since_fly_ms is the time
 * since the flight began, or a negative value before it.
 */
SplashFrame splash_anim_at(float since_start_ms, float since_fly_ms);

/** The mark's outline: a closed rounded triangle in a 100 x 100 box (the top bar's mark). */
#define SPLASH_MARK_POINTS 64
void splash_mark_outline(float xs[SPLASH_MARK_POINTS], float ys[SPLASH_MARK_POINTS]);
