/*
 * This file is part of Moonlight Embedded.
 *
 * Copyright (C) 2016 Ilya Zhuravlev
 *
 * Moonlight is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * Moonlight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Moonlight; if not, see <http://www.gnu.org/licenses/>.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <math.h>

#include "press_measure.h"
#include "press_meter.h"

// Vita's sceVideodecInitLibrary only accept resolution that is multiple of 16 on either dimension,
// and the smallest resolution is 64
// Full supported resolution list can be found at:
// https://github.com/MakiseKurisu/vita-sceVideodecInitLibrary-test/
#define ROUND_UP(x, a) ((((unsigned int)x) + ((a) - 1u)) & (~((a) - 1u)))
#define ROUND_NEAREST_16(x) (round(((double)(x)) / 16) * 16)
#define VITA_DECODER_RESOLUTION_LOWER_BOUND(x) ((x) < 64 ? 64 : (x))
#define VITA_DECODER_RESOLUTION(x) (VITA_DECODER_RESOLUTION_LOWER_BOUND(ROUND_NEAREST_16(x)))
// Reference frames for H.264 decoder
// Original value: 8 (stable, tested)
// Lower values cause decoder freeze/corruption with PS5 streams
#define REF_FRAMES 8

// Decode thread priority: pinned to USER_1, tied with audio (USER_2) and
// Takion recv (USER_0) at the highest user priority tier used in this codebase.
#define VITA_DECODE_THREAD_PRIORITY 64

/** Start the decode thread. False when its queue or the thread could not be made. */
bool vita_h264_start(void);
void vita_h264_stop();

int vita_h264_setup(int width, int height);
void vita_h264_cleanup();
int vita_h264_decode_frame(uint8_t *buf, size_t buf_size, bool frame_corrupt,
                           uint64_t frame_first_packet_ms, int frame_qp, int frame_deblock);
bool vita_video_render_latest_frame(void);
/* VitaPlay 0.1.28, Smooth Late Draw (docs/design/streaming.md 15.4): one UI pass in Smooth with the
 * setting on. vita_video_late_draw_pass() waits for the claim point vita_video_draw_margin_us()
 * before the next vblank, and draws the oldest waiting picture (polling every 1 ms until its last
 * call before that vblank). Returns whether a picture was drawn. UI thread. Only while
 * vita_video_late_draw_possible(): with the usual decoder the claim can wait for a whole decode. */
/* VitaPlay 0.1.33 (19.1): vita_video_late_draw_wait() waits for the refresh, unless it began while
 * the last pass was finishing; the work of the stream comes between the two, where time is left. */
void vita_video_late_draw_wait(void);
bool vita_video_late_draw_pass(void);
bool vita_video_late_draw_possible(void);
/* The time Smooth Late Draw keeps before the vblank: 7 ms, 5 ms, or what a drawing takes (Draw
 * margin, 18.3 and 19.1). */
uint32_t vita_video_draw_margin_us(void);

/* What the late draw passes did since the last call, for the session log. UI thread. */
typedef struct {
  uint32_t missed;   /* swaps after the refresh they were meant for */
  uint32_t unwaited; /* passes that began in a refresh already under way */
  uint32_t drawn;    /* pictures drawn by the graphics chip */
  uint32_t direct;   /* pictures given to the screen as they are (19.2) */
  uint32_t margin_us;
  uint32_t cost_us; /* what a drawing takes, smoothed */
} LateDrawWindow;
void vita_video_late_draw_take(LateDrawWindow *out);

/** How many times each display option had something to do since the stream began, for the automatic
 * test. UI thread. */
typedef struct {
  uint32_t late_draws;      /* passes held until the draw margin */
  uint32_t direct;          /* pictures shown without the graphics chip */
  uint32_t repeats_skipped; /* Skip repeated pictures */
  uint32_t catchups;        /* pictures Decoder catch-up took sooner */
} VitaVideoActs;
void vita_video_acts(VitaVideoActs *out);

/* PIPE/PRESENT (#416, docs/design/streaming.md section 9.10): what the UI thread's presentation
 * passes did in one window. Counts buffer swaps, not what the panel displayed. */
#define PRESENT_GAP_BUCKETS 6
typedef struct {
  uint32_t passes;   /* every call of vita_video_render_latest_frame(), including ones that bail at
                        the teardown gate */
  uint32_t misses;   /* of those, returned because no frame was ready */
  uint32_t shown;    /* of those, presented a freshly decoded picture */
  uint32_t back;     /* presents numbered lower than the previous present */
  uint32_t same;     /* presents numbered equal to the previous present */
  uint32_t back_max; /* largest backwards step, in frames */
  uint32_t skip_frames; /* pictures that never reached the screen (forward steps minus one) */
  uint32_t gaps[PRESENT_GAP_BUCKETS]; /* swap-to-swap intervals: <12, 12-21, 21-29, 29-38, 38-55,
                                         >=55 ms */
  uint32_t gap_max_us;
} PresentWindow;

/* Copies the window being accumulated into *out and starts a new one. UI thread only (the same
 * thread as vita_video_render_latest_frame(), so no lock). */
void vita_video_present_take(PresentWindow *out);
uint32_t vita_video_decode_queue_drops(void);
/** VitaPlay 0.1.37: the pictures that came in, all streams together; it only grows. */
uint32_t vita_video_pictures_in(void);

/**
 * VitaPlay 0.1.38 (picture_check.h): pictures of this stream the decoder had not filled, among the
 * ten a second that are looked at; and, once, that several came in a row.
 */
uint32_t vita_video_green_pictures(void);
bool vita_video_take_green_alarm(void);
/* PIPE/PRESS (#413): fills *counters with the press meter's running totals (expired, refused,
 * in-burst, unseen and unmatched, plus jumps dropped before being shown). Cheap, lock-free, any
 * thread. */
void vita_video_press_meter_totals(PressCounters *counters);

/* VitaPlay, "Measure delay" (press_measure.h, streaming.md 13.2). The input thread asks for the
 * test to start, or to stop when it is running; the UI thread does it at its next
 * vita_video_press_measure_update(), which also lets time pass and returns the test's state for
 * the overlay. vita_video_press_measure_running() is for the stream menu's row. */
void vita_video_press_measure_request(void);
const PressMeasure *vita_video_press_measure_update(uint64_t now_us);
bool vita_video_press_measure_running(void);
/* The last result, in milliseconds (0 before the first one), and its parts in one line. */
uint32_t vita_video_press_measure_last(const char **line);

/* This stream can show a picture without the graphics chip (19.2): the memory for it is taken when
 * the stream begins. */
bool vita_video_direct_ready(void);
