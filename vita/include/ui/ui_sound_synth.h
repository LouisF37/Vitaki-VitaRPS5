/**
 * @file ui_sound_synth.h
 * @brief VitaPlay navigation sounds: the waveforms (pure, host-tested)
 *
 * Three short, quiet sounds, synthesised (no audio files): Move, a soft 2 kHz tick of 18 ms; Open,
 * two rising notes (880 then 1320 Hz, 70 ms); Back, two falling notes (660 then 440 Hz, 70 ms).
 * Sines with a fast attack and an exponential release, peak about 15 % of full scale, 48 kHz
 * mono, padded with silence to a whole number of 256-sample grains. Tested in
 * test/ui_sound_synth_tests.c.
 */
#pragma once

#include <stdint.h>

typedef enum { UI_SOUND_MOVE = 0, UI_SOUND_OPEN, UI_SOUND_BACK, UI_SOUND_COUNT } UiSound;

#define UI_SOUND_RATE 48000
#define UI_SOUND_GRAIN 256
/** The longest sound fits this many samples (whole grains). */
#define UI_SOUND_MAX_SAMPLES (UI_SOUND_GRAIN * 16)

/** ui_sound_synth() - Write @sound into @out; returns the sample count (a multiple of the grain).
 */
int ui_sound_synth(UiSound sound, int16_t out[UI_SOUND_MAX_SAMPLES]);
