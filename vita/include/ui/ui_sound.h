/**
 * @file ui_sound.h
 * @brief VitaPlay navigation sounds: playing them (Settings > Appearance > Navigation Sounds)
 *
 * Off by default (config ui_sounds). The first sound starts a low-priority thread that owns one
 * 48 kHz mono audio port; ui_sound_play() only leaves a request for it, so the UI thread never
 * waits on audio. Nothing plays during a stream. The waveforms are ui_sound_synth.c.
 */
#pragma once

#include "ui/ui_sound_synth.h"

/** ui_sound_play() - Play @sound if Navigation Sounds is on and no stream runs. UI thread. */
void ui_sound_play(UiSound sound);
