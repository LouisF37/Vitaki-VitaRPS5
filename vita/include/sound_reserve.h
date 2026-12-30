/*
 * This file is part of VitaPlay. It comes from VitaMoon's low-latency sound (src/audio/reserve.h
 * and src/audio/vita.c), itself part of Moonlight Embedded, Copyright (C) 2016 Ilya Zhuravlev,
 * which is free software under the GNU General Public License, version 3 or (at your option) any
 * later version, without any warranty. As section 13 of that license allows, it is combined here
 * with VitaPlay's AGPLv3.
 */

/**
 * @file sound_reserve.h
 * @brief The sound kept ahead, and how it is spent (VitaPlay 0.1.34, "Sound reserve"; streaming.md
 *        20.3). No Vita call: test/sound_reserve_tests.c
 *
 * The usual output starts with 50 ms ahead and never looks at it again: it melts by about 0.5 ms a
 * minute (the console's clock and the Vita's are not the same) and by each packet that is late, and
 * once it is gone every late packet is a gap. This one watches it:
 *   - what is kept ahead follows the longest wait between two packets of the last quarter of an
 * hour, from 5 to 80 ms, plus 6; a stream begins with 30;
 *   - half a second in a row with too much or too little ahead, and a few milliseconds are skipped
 * or played twice, joined where the two places sound alike;
 *   - a gap fades out and comes back in instead of stopping dead.
 *
 * One thread pushes (sound_out_push(), sound_out_arrival()), another takes blocks
 * (sound_out_block()): no lock.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/* --- what is kept ahead --- */

#define SOUND_RESERVE_START_US 30000u /* a stream begins with this much... */
#define SOUND_RESERVE_MIN_US 5000u    /* ... never less than this... */
#define SOUND_RESERVE_MAX_US 80000u   /* ... nor more than that */
#define SOUND_RESERVE_STEP_US 5000u   /* a gap that no wait explains: this much more */
#define SOUND_RESERVE_MARGIN_US 6000u /* over the longest wait */
#define SOUND_RESERVE_HOPELESS_US                                                               \
  100000u                                /* a longer wait is a cut no reserve covers: forgotten \
                                          */
#define SOUND_RESERVE_MINUTES 16u        /* the current minute and the 15 before it */
#define SOUND_RESERVE_LOWER_US 10000000u /* 1 ms less every 10 s when less is enough */

typedef struct {
  uint32_t target_us;                      /* what is kept ahead now */
  uint32_t need_us[SOUND_RESERVE_MINUTES]; /* what each of the last minutes asked for */
  uint64_t minute;                         /* the current one, counted from the clock's zero */
  uint64_t lowered_us;                     /* when it was last lowered */
} SoundReserve;

/** A stream begins. What was learned less than a quarter of an hour ago still counts. */
void sound_reserve_begin(SoundReserve *r, uint64_t now_us);
/** The longest wait between two packets since the last call. */
void sound_reserve_wait(SoundReserve *r, uint64_t now_us, uint32_t wait_us);
/** The sound ran out and no wait explains it. */
void sound_reserve_more(SoundReserve *r, uint64_t now_us);
/** While the sound plays: down slowly to what is needed. */
void sound_reserve_play(SoundReserve *r, uint64_t now_us);

/* --- the output: 48 kHz, stereo --- */

#define SOUND_OUT_RATE 48000u
#define SOUND_OUT_BLOCK 256u  /* frames of one block: 5.33 ms (the port wants multiples of 64) */
#define SOUND_OUT_RING 16384u /* 341 ms, a power of two: what a stall brings at once */

typedef struct {
  int16_t *ring; /* SOUND_OUT_RING x 2 samples, the caller's */
  uint32_t head; /* frames pushed; written by the thread that pushes */
  uint32_t tail; /* frames taken; written by the thread that takes */
  uint32_t longest_wait_us;

  /* the thread that takes the blocks */
  SoundReserve reserve;
  bool playing;
  bool ran_out;
  uint32_t win_min, win_max;
  uint32_t win_n;

  /* totals of the stream, read by anyone */
  volatile uint32_t gaps;
  volatile uint32_t skipped_frames;
  volatile uint32_t repeated_frames;
  volatile uint32_t fill_frames; /* at the last block */
} SoundOut;

/** sound_out_begin() - A stream begins; @ring holds SOUND_OUT_RING * 2 samples. The reserve learned
 * before is kept: the caller zeroes @s once, when the app starts. */
void sound_out_begin(SoundOut *s, int16_t *ring, uint64_t now_us);

/** sound_out_arrival() - A packet came @wait_us after the one before. Call it before its push. */
void sound_out_arrival(SoundOut *s, uint32_t wait_us);

/** sound_out_push() - @frames stereo frames. False: full, they are left out. */
bool sound_out_push(SoundOut *s, const int16_t *pcm, uint32_t frames);

/** sound_out_block() - The next block to play, SOUND_OUT_BLOCK stereo frames in @out. False: not
 * enough ahead yet, nothing to play; ask again in a millisecond. */
bool sound_out_block(SoundOut *s, uint64_t now_us, int16_t *out);
