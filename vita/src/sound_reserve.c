/*
 * This file is part of VitaPlay. It comes from VitaMoon's low-latency sound (src/audio/reserve.h
 * and src/audio/vita.c), itself part of Moonlight Embedded, Copyright (C) 2016 Ilya Zhuravlev,
 * which is free software under the GNU General Public License, version 3 or (at your option) any
 * later version, without any warranty. As section 13 of that license allows, it is combined here
 * with VitaPlay's AGPLv3.
 */

/**
 * @file sound_reserve.c
 * @brief The sound kept ahead, and how it is spent (see sound_reserve.h)
 */

#include "sound_reserve.h"

#include <string.h>

#define US_PER_MINUTE 60000000u

#define TRIM_SLACK 240u   /* extra tolerated before some is skipped: 5 ms */
#define HARD_EXCESS 2880u /* skipped at once above the target + 60 ms */
#define WINDOW_BLOCKS 96u /* judged over about half a second */
#define XFADE 64          /* cross-fade where the place changes: 1.3 ms */
#define LOOK 240          /* two places that sound alike are looked for over 5 ms */
#define GROW 120          /* played twice: 2.5 to 7.5 ms, twice a second at most */

/* ============================================================================
 * What is kept ahead
 * ============================================================================ */

/* Forgets the minutes that are too old. */
static void reserve_time(SoundReserve *r, uint64_t now_us) {
  const uint64_t minute = now_us / US_PER_MINUTE;
  if (minute < r->minute || minute - r->minute >= SOUND_RESERVE_MINUTES) {
    memset(r->need_us, 0, sizeof(r->need_us));
  } else {
    for (uint64_t m = r->minute + 1; m <= minute; m++)
      r->need_us[m % SOUND_RESERVE_MINUTES] = 0;
  }
  r->minute = minute;
}

/* What the last quarter of an hour asked for. */
static uint32_t reserve_need(const SoundReserve *r) {
  uint32_t most = SOUND_RESERVE_MIN_US;
  for (uint32_t i = 0; i < SOUND_RESERVE_MINUTES; i++)
    if (r->need_us[i] > most)
      most = r->need_us[i];
  return most;
}

static void reserve_ask(SoundReserve *r, uint32_t us) {
  if (us > SOUND_RESERVE_MAX_US)
    us = SOUND_RESERVE_MAX_US;
  uint32_t *now = &r->need_us[r->minute % SOUND_RESERVE_MINUTES];
  if (us > *now)
    *now = us;
}

void sound_reserve_begin(SoundReserve *r, uint64_t now_us) {
  reserve_time(r, now_us);
  reserve_ask(r, SOUND_RESERVE_START_US);
  r->target_us = reserve_need(r);
  r->lowered_us = now_us;
}

void sound_reserve_wait(SoundReserve *r, uint64_t now_us, uint32_t wait_us) {
  reserve_time(r, now_us);
  if (wait_us > SOUND_RESERVE_HOPELESS_US)
    return;
  reserve_ask(r, wait_us + SOUND_RESERVE_MARGIN_US);
  const uint32_t need = reserve_need(r);
  if (need > r->target_us) {
    r->target_us = need;
    r->lowered_us = now_us;
  }
}

void sound_reserve_more(SoundReserve *r, uint64_t now_us) {
  r->target_us += SOUND_RESERVE_STEP_US;
  if (r->target_us > SOUND_RESERVE_MAX_US)
    r->target_us = SOUND_RESERVE_MAX_US;
  r->lowered_us = now_us;
}

void sound_reserve_play(SoundReserve *r, uint64_t now_us) {
  if (now_us - r->lowered_us < SOUND_RESERVE_LOWER_US)
    return;
  r->lowered_us = now_us;
  reserve_time(r, now_us);
  const uint32_t need = reserve_need(r);
  if (r->target_us > need)
    r->target_us = r->target_us - need > 1000 ? r->target_us - 1000 : need;
}

/* ============================================================================
 * The output
 * ============================================================================ */

static uint32_t us_to_frames(uint32_t us) {
  return us * 6 / 125; /* 48000 / 1e6 */
}

static void ring_read(const SoundOut *s, uint32_t pos, int *left, int *right) {
  const uint32_t i = pos & (SOUND_OUT_RING - 1);
  *left = s->ring[2 * i];
  *right = s->ring[2 * i + 1];
}

static void window_reset(SoundOut *s) {
  s->win_min = UINT32_MAX;
  s->win_max = 0;
  s->win_n = 0;
}

void sound_out_begin(SoundOut *s, int16_t *ring, uint64_t now_us) {
  s->ring = ring;
  memset(ring, 0, SOUND_OUT_RING * 2 * sizeof(*ring));
  s->head = s->tail = 0;
  s->longest_wait_us = 0;
  s->playing = s->ran_out = false;
  window_reset(s);
  s->gaps = s->skipped_frames = s->repeated_frames = s->fill_frames = 0;
  sound_reserve_begin(&s->reserve, now_us);
}

void sound_out_arrival(SoundOut *s, uint32_t wait_us) {
  if (wait_us > __atomic_load_n(&s->longest_wait_us, __ATOMIC_RELAXED))
    __atomic_store_n(&s->longest_wait_us, wait_us, __ATOMIC_RELAXED);
}

/* Both threads count here: the one that adds, when the ring is full, and the one that plays. */
static void count_skipped(SoundOut *s, uint32_t frames) {
  __atomic_fetch_add(&s->skipped_frames, frames, __ATOMIC_RELAXED);
}

bool sound_out_push(SoundOut *s, const int16_t *pcm, uint32_t frames) {
  const uint32_t head = s->head;
  const uint32_t used = head - __atomic_load_n(&s->tail, __ATOMIC_ACQUIRE);
  if (used + frames > SOUND_OUT_RING) {
    count_skipped(s, frames);
    return false;
  }
  const uint32_t at = head & (SOUND_OUT_RING - 1);
  const uint32_t first = frames < SOUND_OUT_RING - at ? frames : SOUND_OUT_RING - at;
  memcpy(s->ring + 2 * at, pcm, first * 2 * sizeof(*pcm));
  memcpy(s->ring, pcm + 2 * first, (frames - first) * 2 * sizeof(*pcm));
  __atomic_store_n(&s->head, head + frames, __ATOMIC_RELEASE);
  return true;
}

/* The last block before a gap: the @left frames there still are, then the sound before them played
 * backwards while it fades out. Backwards, it goes on from the value it had: no click. Those frames
 * are still in the ring, which is far from full when it runs empty. */
static void fade_out(const SoundOut *s, uint32_t tail, uint32_t left, int16_t *out) {
  for (uint32_t i = 0; i < SOUND_OUT_BLOCK; i++) {
    int l, r;
    if (i < left) {
      ring_read(s, tail + i, &l, &r);
    } else {
      const int fade = (int)(SOUND_OUT_BLOCK - i), over = (int)(SOUND_OUT_BLOCK - left);
      ring_read(s, tail + left - 1 - (i - left), &l, &r);
      l = l * fade / over;
      r = r * fade / over;
    }
    out[2 * i] = (int16_t)l;
    out[2 * i + 1] = (int16_t)r;
  }
}

static void fade_in(int16_t *out) {
  for (int i = 0; i < (int)(2 * SOUND_OUT_BLOCK); i++)
    out[i] = (int16_t)(out[i] * (i / 2) / (int)SOUND_OUT_BLOCK);
}

/* How far from @from + @to_least a place sounds most like @from: joining the two is hardly heard.
 */
static int alike(const SoundOut *s, uint32_t from, int to_least) {
  int best = 0;
  uint32_t best_gap = UINT32_MAX;
  for (int d = 0; d < LOOK; d += 2) {
    uint32_t gap = 0;
    for (int i = 0; i < XFADE && gap < best_gap; i += 4) {
      int al, ar, bl, br;
      ring_read(s, from + (uint32_t)i, &al, &ar);
      ring_read(s, from + (uint32_t)(to_least + d + i), &bl, &br);
      gap += (uint32_t)(al > bl ? al - bl : bl - al) + (uint32_t)(ar > br ? ar - br : br - ar);
    }
    if (gap < best_gap) {
      best_gap = gap;
      best = d;
    }
  }
  return best;
}

/* One block that leaves @tail for @tail + @jump, back or ahead. */
static void jump_block(const SoundOut *s, uint32_t tail, int jump, int16_t *out) {
  for (int i = 0; i < (int)SOUND_OUT_BLOCK; i++) {
    int nl, nr;
    ring_read(s, tail + (uint32_t)(jump + i), &nl, &nr);
    if (i < XFADE) {
      int ol, or_;
      ring_read(s, tail + (uint32_t)i, &ol, &or_);
      nl = (ol * (XFADE - i) + nl * i) / XFADE;
      nr = (or_ * (XFADE - i) + nr * i) / XFADE;
    }
    out[2 * i] = (int16_t)nl;
    out[2 * i + 1] = (int16_t)nr;
  }
}

/* How many frames to go ahead (or, below 0, back) for what is kept ahead to come near @target;
 * 0 most of the time. @cushion: what is left once this block is played. */
static int wanted_jump(SoundOut *s, uint32_t cushion, uint32_t target) {
  if (cushion > target + HARD_EXCESS)
    return (int)(cushion - target);
  if (cushion < s->win_min)
    s->win_min = cushion;
  if (cushion > s->win_max)
    s->win_max = cushion;
  if (++s->win_n < WINDOW_BLOCKS)
    return 0;
  int jump = 0;
  if (s->win_min > target + TRIM_SLACK)
    jump = (int)(s->win_min - target);
  else if (s->win_max < target)
    jump = -(GROW + LOOK);
  window_reset(s);
  return jump;
}

bool sound_out_block(SoundOut *s, uint64_t now_us, int16_t *out) {
  uint32_t tail = s->tail;
  uint32_t fill = __atomic_load_n(&s->head, __ATOMIC_ACQUIRE) - tail;

  /* What the packets that just came say of the network (written before them). */
  const uint32_t wait = __atomic_exchange_n(&s->longest_wait_us, 0, __ATOMIC_RELAXED);
  const uint32_t before = s->reserve.target_us;
  if (wait)
    sound_reserve_wait(&s->reserve, now_us, wait);
  if (s->ran_out && fill > 0) {
    /* The sound is back: the wait that emptied the ring is known now. */
    s->ran_out = false;
    if (s->reserve.target_us == before)
      sound_reserve_more(&s->reserve, now_us);
  }
  const uint32_t target = us_to_frames(s->reserve.target_us);

  const bool starts = !s->playing;
  if (starts) {
    /* (Re)start only once enough is ahead, and from the newest sound. */
    if (fill < target + SOUND_OUT_BLOCK)
      return false;
    const uint32_t drop = fill - (target + SOUND_OUT_BLOCK);
    if (drop > 0) {
      tail += drop;
      fill -= drop;
      count_skipped(s, drop);
    }
    s->playing = true;
    window_reset(s);
  }
  s->fill_frames = fill;

  if (fill < SOUND_OUT_BLOCK) {
    s->gaps++;
    s->playing = false;
    s->ran_out = true;
    fade_out(s, tail, fill, out);
    __atomic_store_n(&s->tail, tail + fill, __ATOMIC_RELEASE);
    return true;
  }

  int jump = wanted_jump(s, fill - SOUND_OUT_BLOCK, target);
  if (jump != 0) {
    if (jump >= LOOK) /* up to 5 ms less than what could go */
      jump += alike(s, tail, jump - LOOK) - LOOK;
    else if (jump < 0)
      jump += alike(s, tail, jump);
    jump_block(s, tail, jump, out);
    tail += (uint32_t)jump;
    if (jump > 0)
      count_skipped(s, (uint32_t)jump);
    else
      s->repeated_frames += (uint32_t)-jump;
    window_reset(s);
  } else {
    const uint32_t at = tail & (SOUND_OUT_RING - 1);
    const uint32_t first =
        SOUND_OUT_BLOCK < SOUND_OUT_RING - at ? SOUND_OUT_BLOCK : SOUND_OUT_RING - at;
    memcpy(out, s->ring + 2 * at, first * 2 * sizeof(*out));
    memcpy(out + 2 * first, s->ring, (SOUND_OUT_BLOCK - first) * 2 * sizeof(*out));
  }
  if (starts)
    fade_in(out);
  __atomic_store_n(&s->tail, tail + SOUND_OUT_BLOCK, __ATOMIC_RELEASE);
  sound_reserve_play(&s->reserve, now_us);
  return true;
}
