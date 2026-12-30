// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests of the sound's reserve and of the output that spends it (vita/include/sound_reserve.h,
// VitaPlay 0.1.35). A made-up console sends 10 ms of sound every 10 ms of its own clock; the Vita
// takes 5.33 ms blocks with its own.

#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sound_reserve.h"

#define PACKET 480
static int16_t ring[SOUND_OUT_RING * 2];
static SoundOut out;

static double console_us, vita_us; /* the two clocks, in the Vita's time */
static double last_arrival_us;
static uint32_t sent;
static int16_t last_sample;
static int worst_step; /* the largest jump between two samples in a row */

static void reset(double at_us) {
  memset(&out, 0, sizeof(out));
  sound_out_begin(&out, ring, (uint64_t)at_us);
  console_us = vita_us = last_arrival_us = at_us;
  sent = 0;
  last_sample = 0;
  worst_step = 0;
}

static void packet(double at_us) {
  int16_t pcm[PACKET * 2];
  for (int i = 0; i < PACKET; i++, sent++)
    pcm[2 * i] = pcm[2 * i + 1] = (int16_t)(8000.0 * sin(sent * 2.0 * 3.14159265 * 220.0 / 48000.0));
  sound_out_arrival(&out, (uint32_t)(at_us - last_arrival_us));
  last_arrival_us = at_us;
  sound_out_push(&out, pcm, PACKET);
}

/* Plays @seconds; the console's clock runs @ppm faster than the Vita's; every @every packets one, and
 * those behind it, are held for @held_us. */
static void play(double seconds, double ppm, int every, double held_us) {
  const double end_us = vita_us + seconds * 1e6;
  double held_until = 0;
  int n = 0;
  while (vita_us < end_us) {
    while (console_us <= vita_us) {
      if (every && ++n % every == 0)
        held_until = console_us + held_us;
      if (held_until > vita_us)
        break; /* still on its way, and those behind it */
      packet(vita_us);
      console_us += 10000.0 / (1.0 + ppm / 1e6);
    }
    int16_t block[SOUND_OUT_BLOCK * 2];
    if (sound_out_block(&out, (uint64_t)vita_us, block)) {
      for (uint32_t i = 0; i < SOUND_OUT_BLOCK; i++) {
        const int step = abs(block[2 * i] - last_sample);
        if (step > worst_step)
          worst_step = step;
        last_sample = block[2 * i];
      }
      vita_us += SOUND_OUT_BLOCK * 1e6 / 48000.0;
    } else {
      vita_us += 1000;
    }
  }
}

static void test_reserve(void) {
  SoundReserve r;
  memset(&r, 0, sizeof(r));
  uint64_t t = 5000000;
  sound_reserve_begin(&r, t);
  assert(r.target_us == SOUND_RESERVE_START_US);
  sound_reserve_wait(&r, t, 50000); /* a wait of 50 ms: 56 kept ahead at once */
  assert(r.target_us == 56000);
  sound_reserve_wait(&r, t, 78000);
  assert(r.target_us == SOUND_RESERVE_MAX_US);
  sound_reserve_wait(&r, t, 3000000); /* a cut: nothing learned */
  assert(r.target_us == SOUND_RESERVE_MAX_US);
  /* a quiet quarter of an hour later it comes down, 1 ms every 10 s */
  for (int s = 0; s < 14 * 60; s++)
    sound_reserve_play(&r, t += 1000000);
  assert(r.target_us == SOUND_RESERVE_MAX_US);
  for (int s = 0; s < 30 * 60; s++)
    sound_reserve_play(&r, t += 1000000);
  assert(r.target_us == SOUND_RESERVE_MIN_US);
  sound_reserve_more(&r, t);
  assert(r.target_us == SOUND_RESERVE_MIN_US + SOUND_RESERVE_STEP_US);
  /* a stream that starts again soon keeps what was learned */
  sound_reserve_wait(&r, t, 60000);
  sound_reserve_begin(&r, t + 5000000);
  assert(r.target_us == 66000);
}

int main(void) {
  test_reserve();

  /* a steady network: no gap, and no click (220 Hz at 8000 moves by 230 a sample) */
  reset(1e6);
  play(120, 0, 0, 0);
  assert(out.gaps == 0 && worst_step < 400);
  assert(out.fill_frames < SOUND_OUT_RATE * 60 / 1000);

  /* clocks that differ, both ways, for twenty minutes: the usual output's reserve melts, not this one */
  reset(1e6);
  play(1200, -9, 0, 0);
  assert(out.gaps == 0 && worst_step < 1200);
  reset(1e6);
  play(1200, 200, 0, 0);
  assert(out.gaps == 0 && out.skipped_frames > 0 && worst_step < 1200);
  assert(out.fill_frames < SOUND_OUT_RATE * 70 / 1000);

  /* 60 ms held once a second: the first may be heard, the reserve grows, the next ones are not */
  reset(1e6);
  play(20, 0, 100, 60000);
  const uint32_t learned = out.gaps;
  assert(learned <= 3 && out.reserve.target_us >= 60000);
  play(300, 0, 100, 60000);
  assert(out.gaps == learned);

  /* a stall of 2 s: one gap, and the sound comes back near the present */
  reset(1e6);
  play(10, 0, 0, 0);
  console_us += 0;
  play(3, 0, 200, 2000000);
  play(5, 0, 0, 0);
  assert(out.gaps >= 1 && out.gaps <= 3);
  assert(out.fill_frames < SOUND_OUT_RATE * 120 / 1000);

  /* nobody takes: full, the newest are left out, nothing is written over */
  reset(1e6);
  for (int i = 0; i < 100; i++)
    packet(1e6 + i);
  assert(out.head == SOUND_OUT_RING / PACKET * PACKET && out.skipped_frames > 0);
  printf("sound_reserve_tests: all passed\n");
  return 0;
}
