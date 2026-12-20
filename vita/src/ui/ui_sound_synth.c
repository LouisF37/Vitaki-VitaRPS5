/**
 * @file ui_sound_synth.c
 * @brief VitaPlay navigation sounds: the waveforms (see ui_sound_synth.h)
 */

#include "ui/ui_sound_synth.h"

#include <math.h>
#include <string.h>

#define TWO_PI 6.2831853f
#define PEAK 0.15f
#define ATTACK_S 0.002f

/* One note of @dur_s at @hz starting at sample @at, added into @out. */
static void note(int16_t *out, int at, float hz, float dur_s, float release_s) {
  const int n = (int)(dur_s * UI_SOUND_RATE);
  for (int i = 0; i < n && at + i < UI_SOUND_MAX_SAMPLES; i++) {
    const float t = (float)i / UI_SOUND_RATE;
    const float attack = t < ATTACK_S ? t / ATTACK_S : 1.0f;
    const float env = attack * expf(-t / release_s);
    const float v = PEAK * env * sinf(TWO_PI * hz * t) * 32767.0f;
    int sample = out[at + i] + (int)v;
    out[at + i] = (int16_t)(sample > 32767 ? 32767 : (sample < -32768 ? -32768 : sample));
  }
}

int ui_sound_synth(UiSound sound, int16_t out[UI_SOUND_MAX_SAMPLES]) {
  memset(out, 0, sizeof(int16_t) * UI_SOUND_MAX_SAMPLES);
  float total_s;
  switch (sound) {
    case UI_SOUND_OPEN:
      note(out, 0, 880.0f, 0.035f, 0.012f);
      note(out, (int)(0.035f * UI_SOUND_RATE), 1320.0f, 0.05f, 0.016f);
      total_s = 0.085f;
      break;
    case UI_SOUND_BACK:
      note(out, 0, 660.0f, 0.035f, 0.012f);
      note(out, (int)(0.035f * UI_SOUND_RATE), 440.0f, 0.05f, 0.016f);
      total_s = 0.085f;
      break;
    case UI_SOUND_MOVE:
    default:
      note(out, 0, 2000.0f, 0.018f, 0.005f);
      total_s = 0.018f;
      break;
  }
  int n = (int)(total_s * UI_SOUND_RATE);
  n = ((n + UI_SOUND_GRAIN - 1) / UI_SOUND_GRAIN) * UI_SOUND_GRAIN;
  return n > UI_SOUND_MAX_SAMPLES ? UI_SOUND_MAX_SAMPLES : n;
}
