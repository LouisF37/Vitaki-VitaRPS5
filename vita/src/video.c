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

#include "video.h"
#include "video_overlay.h"
#include "video_geometry.h"
#include "press_meter.h"
#include "repeat_detect.h"
#include "sps_probe.h"
#include "split_picture.h"
#include "sps_rewrite.h"
#include "stream_keyboard.h"
#include "test_options.h"
#include "decode_ring.h"
#include "decode_foretell.h"
#include "direct_panels.h"
#include "late_draw.h"
#include "low_delay_stub.h"
#include "context.h"
#include "host_input.h"
#include "ui/ui_draw_stats.h"
#include "ui.h"
#include "vita2d_smoothing.h"

#include <chiaki/thread.h>

#include <stdbool.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/display.h>
#include <psp2/videodec.h>
#include <vita2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static void draw_streaming(vita2d_texture *tex);

enum {
  VITA_VIDEO_INIT_OK = 0,
  VITA_VIDEO_ERROR_NO_MEM = 0x80010001,
  VITA_VIDEO_ERROR_INIT_LIB = 0x80010002,
  VITA_VIDEO_ERROR_QUERY_DEC_MEMSIZE = 0x80010003,
  VITA_VIDEO_ERROR_ALLOC_MEM = 0x80010004,
  VITA_VIDEO_ERROR_GET_MEMBASE = 0x80010005,
  VITA_VIDEO_ERROR_CREATE_DEC = 0x80010006,
};

enum {
  SCREEN_WIDTH = 960,
  SCREEN_HEIGHT = 544,
};

enum VideoStatus {
  NOT_INIT,
  INIT_GS,
  INIT_FRAMEBUFFER,
  INIT_AVC_LIB,
  INIT_DECODER_MEMBLOCK,
  INIT_AVC_DEC,
};

/* GH #245: the texture the decoder currently targets ("decode target") AND,
 * whenever it holds the freshest clean frame, the texture presented as the
 * live picture. This pointer VALUE is reassigned only by the UI thread (the
 * ping-pong swap in promote_decoded_frame_to_last_good(), called from
 * vita_video_render_latest_frame()) -- the decode thread never repoints it,
 * it only writes pixels at whatever this currently points to. `volatile` on
 * the pointer itself (not the pointee) publishes those UI-thread writes to
 * the decode thread, which re-reads this under `mtx` before every decode
 * (decode_frame_now()) -- same single-writer/single-reader volatile
 * discipline already used by incoming_frame_corrupt et al. below. No longer
 * `extern`-visible outside this file (grepped: nothing else references it),
 * so this is now file-local. */
static vita2d_texture *volatile frame_texture = NULL;
enum VideoStatus video_status = NOT_INIT;

SceAvcdecCtrl *decoder = NULL;
SceUID decoderblock = -1;
SceUID videodecblock = -1;
SceUID videodecUnmap = -1;
SceUIntVAddr videodecContext = 0;
SceAvcdecQueryDecoderInfo *decoder_info = NULL;

/* SCE_VIDEODEC_ERROR_INVALID_PARAM, spelled out so the build does not depend on the SDK header
 * carrying the name. */
#define VIDEODEC_ERROR_INVALID_PARAM ((int)0x80620802)
/* Decoder answers the Internal decode calls use (not in the SDK headers). */
#define AVCDEC_ERROR_ES_BUFFER_FULL 0x8062000Au
#define AVCDEC_ERROR_INVALID_STREAM 0x8062000Du
/* Set up by video_setup_avc_lib() on the session thread before any stream thread runs, read on
 * the decode and receive threads: true when this session's decoder uses the firmware's Internal
 * entry points (1080p); volatile per this file's cross-thread convention. */
static volatile bool decoder_internal = false;
/* VitaPlay beta 1, T12 (two-step decoder, docs/design/streaming.md 11.5): this stream uses the
 * Internal path at 720p or below because Two-Step Decoder is on. Session thread at setup, decode
 * thread afterwards. t12_refused_now makes video_setup_avc_lib() take the usual path after a
 * refused Internal step; t12_used_this_run remembers that the process-wide Internal settings were
 * sent (no reset call is known). */
static bool t12_active = false;
static bool t12_refused_now = false;
static bool t12_used_this_run = false;
/* T12 reads: the picture after the feed (at once), after waiting (polled), none by the deadline,
 * reads stopped early because frames waited, and the extra reads made. Decode thread only. */
static uint32_t t12_at_once = 0, t12_polled = 0, t12_none = 0, t12_stopped = 0, t12_polls = 0;
/* VitaPlay 0.1.28, Decoder Catch-up (docs/design/streaming.md 15.5): the picture read at once
 * after a feed was the previous frame's (the decoder one behind since a burst); the decode thread
 * then waits for this frame's own picture, which replaces it. resteps: done; restep_none: this
 * frame's picture did not come, so the decoder may need the extra frame, and catch-up rests
 * T12_RESTEP_BACKOFF_US. */
#define T12_RESTEP_BACKOFF_US 5000000u
#define T12_RESTEP_LOG_MAX 10u
static uint32_t t12_resteps = 0, t12_restep_none = 0, t12_restep_logged = 0;
static uint64_t t12_restep_backoff_until_us = 0;
#define T12_POLL_US 500u
/* VitaPlay 0.1.31: 13 ms until then; at 720p one picture in a hundred takes 15.4 (logs of
 * 21/12/2026), and one that is not waited for is seen a picture later. */
#define T12_POLL_MAX_US 15000u
#define T12_QUEUE_STOP 3u
#define T12_MAX_AHEAD 3u
/* VitaPlay 0.1.32, Faster display (docs/design/streaming.md 18.2). decode_unlocked: this decode
 * runs without `mtx`, so the UI thread never waits for the decoder; its texture is then nobody
 * else's (decode_frame_now()). Decode thread only. */
static bool decode_unlocked = false;
static uint32_t fast_unlocked = 0, fast_locked = 0; /* decodes without and with `mtx` */
/* VitaPlay 0.1.37, Foretold decoder time (docs/design/streaming.md 22.2): when the two-step decoder
 * is asked first. foretold_waits: pictures whose first question waited for the foretold time.
 * Decode thread only. */
static DecodeForetell foretell;
static uint32_t foretold_waits = 0;
/* VitaPlay 0.1.37, the "Split picture" trial (docs/design/streaming.md 22.5): each picture made of
 * several slices goes to the two-step decoder in two calls, cut between two slices, for
 * SPLIT_TRIAL_US. The question is whether the decoder goes on with a picture it was given a part
 * of. For the first SPLIT_HALF_TRIES it is asked for a picture between the two calls: one that
 * comes with half of its slices means that every call closes the picture. Decode thread only. */
#define SPLIT_TRIAL_US 60000000ull
#define SPLIT_HALF_TRIES 5u
#define SPLIT_HALF_WAIT_US 14000u
#define SPLIT_LOG_MAX 20u
static uint64_t split_began_us = 0;
static bool split_over = false;
static uint32_t split_fed = 0, split_single = 0, split_half_came = 0, split_refused_first = 0,
                split_refused_second = 0, split_pictures = 0;
/* Reference count the stream's SPS is rewritten down to, or 0 for "never rewrite" (540p, and any
 * session whose decoder holds as many references as the stream declares). Same threading as
 * decoder_internal. */
static volatile int sps_rewrite_target_refs = 0;
/* Receive thread only; reset in vita_h264_start: whether this session's first SPS rewrite was
 * logged. */
static bool sps_rewrite_logged = false;

/* GH #245 code review round 3: was plain `bool`, missing the `volatile` this file's
 * own convention requires for a cross-thread flag -- a pre-existing gap (written on
 * the session/stop thread in vita_h264_stop(), read on the decode thread in
 * decode_frame_now()), not introduced by GH #245, but now load-bearing: it is also
 * read on the UI thread at the top of vita_video_render_latest_frame() as the
 * authoritative "has teardown started" gate that keeps that function out of `mtx`
 * once vita_h264_stop() has begun (see that gate's comment, and the comment above
 * chiaki_mutex_fini(&mtx) in vita_h264_stop() for the full ordering invariant). */
static volatile bool active_video_thread = true;
static volatile bool frame_ready_for_display = false;

/* #418: true for the whole of any vita_video_render_latest_frame() call. Written only by the UI
 * thread while a stream runs (vita_h264_start() resets it to false on the connect thread before the
 * stream starts, when no render call can be in progress), read by vita_h264_stop() (Chiaki session
 * or connect thread). The render call takes `mtx` and draws from the textures, so
 * vita_h264_stop() waits for this flag to clear, however long that takes, before it destroys `mtx`
 * and before its caller frees the textures. The flag is set with a full barrier before the render
 * call reads `active_video_thread`, and vita_h264_stop() clears `active_video_thread` with a full
 * barrier before it reads this flag, so either the render call sees teardown and returns without
 * touching `mtx`, or the stop path sees the call in progress. */
static volatile bool ui_render_in_progress = false;

/* --- Freeze-on-corrupt: last-good frame texture and presentation state ---
 *
 * GH #245: frame_texture and last_good_texture are TWO FIXED ALLOCATIONS whose
 * ROLES ping-pong at runtime -- there is no per-frame copy between them. Both are
 * allocated in video_setup_framebuffer() and freed in video_cleanup_framebuffer().
 * At any moment exactly one of the two pointer variables holds each allocation;
 * a clean frame's presentation (vita_video_render_latest_frame(), via
 * promote_decoded_frame_to_last_good()) SWAPS which variable holds which
 * allocation -- an O(1) pointer exchange, not a ~2 MB sceClibMemcpy. See that
 * function's comment for the full state machine and the concurrency reasoning
 * for why two textures (not three) are sufficient here. */

/* Twin texture holding the last clean decoded frame. Allocated in video_setup_framebuffer(),
 * freed in video_cleanup_framebuffer(), NULL until first clean frame arrives (or permanently
 * NULL if the second allocation failed -- see video_setup_framebuffer()'s degradation path).
 * Same volatile-pointer cross-thread discipline as frame_texture above: only the UI thread
 * (in promote_decoded_frame_to_last_good()) ever reassigns this pointer; the decode thread
 * only ever reads it (under `mtx`, to compute frame_texture's next value indirectly via the
 * swap -- see decode_frame_now()). */
static vita2d_texture *volatile last_good_texture = NULL;

/* PIPE/PRESENT (#416): the frame number of the picture each of the two textures holds, 0 =
 * unknown. frame_texture_seq is written by the decode thread under `mtx` when it finishes writing
 * a picture into frame_texture; promote_decoded_frame_to_last_good() swaps the two numbers together
 * with the pointers (also under `mtx`). last_good_texture_seq is touched only there. Log-only: no
 * decision reads them except the PIPE/PRESENT accounting. */
static volatile uint32_t frame_texture_seq = 0;
static volatile uint32_t last_good_texture_seq = 0;

/* VitaPlay beta 1, Smooth display (docs/design/streaming.md 11.4). A decoded picture the UI has not
 * claimed yet moves to this FIFO when the next decode starts, instead of being overwritten, and the
 * decoder writes into a spare texture; the UI shows the FIFO oldest first, one picture per screen
 * refresh. Two spares are allocated at 720p and below; at 1080p there are none and Smooth behaves
 * as Current. Textures circulate between frame_texture, last_good_texture, the FIFO and the spares;
 * every field below is read and written under `mtx` (ready_n is also read lock-free as a hint). */
#define SMOOTH_SPARES 2
#define SMOOTH_READY_MAX 2
typedef struct {
  vita2d_texture *tex;
  uint32_t seq;
  bool corrupt;
  uint64_t first_packet_ms;
  uint64_t decode_done_us;
} ReadyPicture;
static ReadyPicture ready_fifo[SMOOTH_READY_MAX];
static volatile int ready_n = 0;
/* One more with the direct display (below). */
static vita2d_texture *spare_textures[SMOOTH_SPARES + 1];
static int spare_n = 0;
/* Every texture allocated for the stream, whatever its role now; video_cleanup_framebuffer() frees
 * these and nothing else. */
static vita2d_texture *owned_textures[2 + SMOOTH_SPARES + 1];
static int owned_n = 0;
/* Session counters, logged at stream stop: pictures that went through the FIFO, and FIFO pictures
 * dropped unseen (a switch away from Smooth). */
static uint32_t smooth_queued = 0;
static uint32_t smooth_skipped = 0;
/* VitaPlay beta 2, Smooth Catch-up (streaming.md 12.3), after VitaMoon's base Smooth rule: when two
 * pictures or more have waited at every one of SMOOTH_BACKLOG_LIMIT claims in a row (one claim
 * per screen refresh in Smooth), the oldest is dropped unseen. UI thread only; the drop itself is
 * under `mtx` with the claim. */
#define SMOOTH_BACKLOG_LIMIT 20
#define SMOOTH_BACKLOG_LIMIT_LATE 120
#define SMOOTH_BACKLOG_LIMIT_DIRECT 60 /* 0.1.33: and a repeat goes first (streaming.md 19.2) */
static uint32_t smooth_backlog_passes = 0;
static uint32_t smooth_catchup_drops = 0;

/* VitaPlay 0.1.30, Skip repeated pictures (streaming.md 16.2): in Smooth, once two pictures or more
 * have waited at SKIP_REPEATS_LIMIT claims in a row, the first repeat among them is not shown. The
 * motion loses nothing, and what waits behind it is shown one refresh sooner. The receive thread
 * writes one word per picture, its number and the answer of repeat_detect.h; the claim reads it. */
#define SKIP_REPEATS_LIMIT 12
#define REPEAT_RING 64u
static RepeatDetect repeat_detect; /* receive thread */
static volatile uint32_t repeat_ring[REPEAT_RING];
static uint32_t smooth_repeat_passes = 0, smooth_repeats_skipped = 0;

static void repeat_note(uint32_t frame_seq, uint32_t size) {
  const bool repeat = repeat_detect_feed(&repeat_detect, frame_seq, size);
  repeat_ring[frame_seq % REPEAT_RING] = frame_seq << 1 | (repeat ? 1u : 0u);
}

static bool picture_is_repeat(uint32_t frame_seq) {
  return repeat_ring[frame_seq % REPEAT_RING] == (frame_seq << 1 | 1u);
}

/* UI thread, `mtx` held, two pictures or more waiting: takes the oldest repeat out. */
static bool skip_waiting_repeat(void) {
  for (int i = 0; i < ready_n; i++) {
    if (!picture_is_repeat(ready_fifo[i].seq))
      continue;
    spare_textures[spare_n++] = ready_fifo[i].tex;
    for (int j = i + 1; j < ready_n; j++)
      ready_fifo[j - 1] = ready_fifo[j];
    ready_n = ready_n - 1;
    return true;
  }
  return false;
}

/* VitaPlay beta 2, real delay (streaming.md 12.8): the first-packet time of the last frames fed,
 * by frame number. The decoder hands a picture out several feeds later (2 with T12, 4 to 6
 * otherwise), so the delay must use the shown picture's own time, not the newest frame's (which
 * made the beta 1 panel read 9 to 23 ms against a real 27 to 94). Decode thread, under `mtx`. */
#define FIRST_PACKET_RING 64u
static uint32_t first_packet_ring_seq[FIRST_PACKET_RING];
static uint64_t first_packet_ring_ms[FIRST_PACKET_RING];
static uint32_t first_packet_ring_misses = 0;

static void first_packet_note(uint32_t frame_seq, uint64_t first_packet_ms) {
  first_packet_ring_seq[frame_seq % FIRST_PACKET_RING] = frame_seq;
  first_packet_ring_ms[frame_seq % FIRST_PACKET_RING] = first_packet_ms;
}

/* The first-packet time of picture `seq`, or `fallback` (the frame just fed) when it is no longer
 * in the ring or the decoder did not echo the number. */
static uint64_t first_packet_of(uint32_t seq, uint64_t fallback) {
  if (first_packet_ring_seq[seq % FIRST_PACKET_RING] == seq &&
      first_packet_ring_ms[seq % FIRST_PACKET_RING] != 0)
    return first_packet_ring_ms[seq % FIRST_PACKET_RING];
  first_packet_ring_misses++;
  return fallback;
}
/* Lowest Latency: draws in the current screen refresh (UI thread only). */
static uint32_t lowest_vcount = 0;

/* VitaPlay 0.1.28 (docs/design/streaming.md 15.6): when a picture reaches the screen. The refresh
 * counter (sceDisplayGetVcount, read before the clock) gives the refresh a swap happened in; the
 * vblank times are offset + n x P with P = 50050/3 us (59.94 Hz), the offset being the smallest
 * (time - n x P) seen over the last two windows of VBLANK_PHASE_WINDOW samples (a sample taken
 * right after a vblank sits on the offset; later ones above it). A swap is shown at the next
 * vblank; with vita2d's vblank wait on (Smooth) one queued swap is shown per vblank, so it waits
 * for the ones before it (the model checked on the logs of 22/12: 2.1 to 2.6 ms median error).
 * UI thread only. */
#define VBLANK_P_NUM 50050ull
#define VBLANK_P_DEN 3ull
#define VBLANK_P_US 16683u
#define VBLANK_PHASE_WINDOW 512u
#define VBLANK_PHASE_MIN_SAMPLES 30u
static bool vb_have = false;
static uint32_t vb_last_raw = 0;
static uint64_t vb_count = 0;     /* unwrapped refresh number */
static uint64_t vb_last_flip = 0; /* refresh at which the last swap is shown */
static int64_t vb_min_cur = 0, vb_min_prev = 0;
static uint32_t vb_win_n = 0, vb_samples = 0;
static bool vb_prev_ok = false;

static uint64_t vblank_unwrap(uint32_t raw) {
  if (!vb_have) {
    vb_have = true;
    vb_last_raw = raw;
    vb_count = 4; /* so n - 1 never goes below zero */
    return vb_count;
  }
  vb_count += (uint16_t)(raw - vb_last_raw); /* the counter may wrap at 16 bits */
  vb_last_raw = raw;
  return vb_count;
}

static int64_t vblank_rel_us(uint64_t n) {
  return (int64_t)(n * VBLANK_P_NUM / VBLANK_P_DEN);
}

static void vblank_phase_sample(uint64_t t_us, uint64_t n) {
  int64_t r = (int64_t)t_us - vblank_rel_us(n);
  if (vb_win_n == 0 || r < vb_min_cur)
    vb_min_cur = r;
  vb_samples++;
  if (++vb_win_n >= VBLANK_PHASE_WINDOW) {
    vb_min_prev = vb_min_cur;
    vb_prev_ok = true;
    vb_win_n = 0;
  }
}

/* The time of vblank @n, false while too few samples were seen. */
static bool vblank_time_us(uint64_t n, uint64_t *out) {
  if (vb_samples < VBLANK_PHASE_MIN_SAMPLES)
    return false;
  int64_t off = vb_win_n > 0 ? vb_min_cur : vb_min_prev;
  if (vb_prev_ok && vb_min_prev < off)
    off = vb_min_prev;
  int64_t t = off + vblank_rel_us(n);
  if (t <= 0)
    return false;
  *out = (uint64_t)t;
  return true;
}

static void vblank_model_reset(void) {
  vb_have = false;
  vb_last_raw = 0;
  vb_count = 0;
  vb_last_flip = 0;
  vb_min_cur = vb_min_prev = 0;
  vb_win_n = vb_samples = 0;
  vb_prev_ok = false;
}

/* VitaPlay 0.1.28, Smooth Late Draw (docs/design/streaming.md 15.4): in Smooth the picture is
 * claimed LATE_DRAW_MARGIN_US before the vblank that will show it instead of right after the
 * previous swap, so it no longer waits behind a queued swap (about 31 ms between the swap and the
 * screen in the logs of 22/12, 80 to 91 % of pictures 2 deep). A picture not ready by then is
 * drawn as soon as it is, up to LATE_DRAW_LAST_CALL_US before the vblank.
 *
 * Repaired in 0.1.30 (16.1): drawing takes 4.0 to 4.4 ms (99 % of pictures), so a last call at
 * 1.5 ms started drawings that missed their vblank; and with the usual decoder the claim waits for
 * the decoder's lock, up to a whole decode, so the pass is taken only with the two-step one. */
#define LATE_DRAW_MARGIN_US 7000u
#define LATE_DRAW_LAST_CALL_US 5000u
/* VitaPlay 0.1.32, Draw margin at 5 ms (18.3): made for Picture without smoothing, whose drawing
 * is estimated at 2 to 2.5 ms. With smoothing the last call stays 4.5 ms before the vblank. */
#define SHORT_DRAW_MARGIN_US 5000u
#define SHORT_DRAW_LAST_CALL_US 3500u
#define SHORT_DRAW_LAST_CALL_SMOOTHED_US 4500u
static uint32_t late_draw_passes = 0, late_draw_empty = 0;
static uint32_t lowest_draws = 0;
/* VitaPlay 0.1.33 (19.1): the pass under way. late_t0_us is when its refresh began; the counters go
 * to the session log once a second (vita_video_late_draw_take()). */
static LateDraw late;
static uint64_t late_t0_us = 0;
static bool late_pass = false; /* the drawing under way belongs to a late draw pass */
/* VitaPlay 0.1.35 (streaming.md 15.4): a drawing that misses its refresh, as when the stream menu
 * opens, is shown one refresh later, and so is every picture after it: each finds the one before
 * still waiting for the screen (a minute of it in the log of 29/12/2026). Once LATE_BEHIND_PASSES
 * in a row were counted so, the pass lets the screen empty its queue and one picture is left out.
 * late_behind: passes in a row; late_drop_left: claims during which the oldest picture is left out
 * as soon as two wait. */
#define LATE_BEHIND_PASSES 30u
#define LATE_DROP_CLAIMS 10u
#define LATE_QUEUE_WAITED_US 1000u
static uint32_t late_behind = 0;
static uint32_t late_drop_left = 0;
static uint32_t late_caught_up = 0;
static LateDrawWindow late_window;

/* VitaPlay 0.1.33, direct display (streaming.md 19.2): with Smooth late draw, the decoder's own
 * picture is given to the screen, without the graphics chip, whenever nothing has to be drawn over
 * it. The picture on screen is then last_good_texture itself, which the decoder must not write in
 * until the refresh that replaces it: it waits in scan_release and goes back to the spares at the
 * first claim of a later refresh, hence one more texture than Smooth needs.
 * direct_sized: the textures are the screen's size and the extra one exists (set before the
 * stream). direct_refused: the screen refused one, no other is tried this stream. scan_is_texture:
 * the last thing shown was a texture, not one of vita2d's buffers. All UI thread, except where
 * `mtx` is said or the UI thread has left (vita_h264_stop()). */
#define DIRECT_MARGIN_US 6000u
#define DIRECT_LAST_CALL_US 1500u
static bool direct_sized = false;
static bool direct_refused = false;
static bool direct_pass = false; /* this pass shows the decoder's picture */
static bool direct_panels_due = false;
static bool scan_is_texture = false;
static vita2d_texture *scan_release = NULL; /* under `mtx` */
/* The refresh from which another picture is on screen (vblank_unwrap()), 0 until that one was
 * handed over. 0.1.35: it was the refresh of the claim, so a refresh between the claim and the
 * hand-over gave the picture back to the decoder while it was still shown. UI thread only. */
static uint64_t scan_release_due = 0;
static uint32_t direct_shown_total = 0;

static bool direct_wanted(void) {
  return direct_sized && !direct_refused && t12_active && context.config.smooth_late_draw &&
         context.config.direct_display && !context.config.stretch_video &&
         context.config.display_mode == VITA_DISPLAY_MODE_SMOOTH;
}

/* The direct display is asked for, or its automatic test is: take the extra texture. */
static bool direct_may_come(void) {
  return context.config.direct_display || context.config.auto_test == AUTO_TEST_DIRECT;
}

/* Set inside decode_frame_now() on the dedicated decode thread, under `mtx`,
 * after a successful sceAvcdecDecode. Read by vita_video_render_latest_frame() on
 * the UI thread. Single-writer/single-reader on Vita Cortex-A9 — volatile sufficient. */
static volatile bool incoming_frame_corrupt = false;

/* Latency investigation (2026-08): first-packet-arrival timestamp (lib-side
 * chiaki_time_now_monotonic_ms() clock, see videoreceiver.c cur_frame_first_packet_ms) for
 * the frame currently sitting in frame_texture. Set alongside incoming_frame_corrupt in
 * decode_frame_now() under `mtx`; read in vita_video_render_latest_frame() on the UI
 * thread right after vita2d_swap_buffers() to compute true end-to-end frame latency.
 * Same single-writer(decode thread)/single-reader(UI thread) volatile handshake as
 * incoming_frame_corrupt / frame_ready_for_display above -- Cortex-A9 cache coherency
 * makes plain volatile sufficient here, per established project convention. 0 = no valid
 * timestamp (e.g. header-only callback; see chiaki_video_receiver_stream_info() call site
 * in videoreceiver.c which never carries a real frame timestamp). */
static volatile uint64_t incoming_frame_first_packet_ms = 0;

/* PIPE/DISPLAY investigation (2026-08): process-time timestamp (sceKernelGetProcessTimeWide(),
 * same clock as every other stamp in this file) taken the instant decode_frame_now() finishes
 * a successful sceAvcdecDecode for the frame currently sitting in frame_texture. Set alongside
 * incoming_frame_first_packet_ms/incoming_frame_corrupt in decode_frame_now() under `mtx`, on
 * the decode thread; read by vita_video_render_latest_frame() on the UI thread inside its claim
 * (under `mtx`) to measure the "decode done -> UI picked it up" span (see the display_pickup_*
 * fields in stream_state.h). Same single-writer(decode thread)/single-reader(UI thread) volatile
 * handshake as incoming_frame_corrupt / frame_ready_for_display above -- Cortex-A9 cache
 * coherency makes plain volatile sufficient here, per established project convention.
 * 0 = no valid timestamp yet (never decoded a frame this session); the reader must check for
 * this explicitly rather than computing a bogus multi-decade span against process-start. */
static volatile uint64_t incoming_frame_decode_done_us = 0;

/* PIPE/PRESS (#413, docs/design/streaming.md "Delay probes"): press-to-picture meter wiring.
 * Detection (press_meter.c) runs on the recv thread inside vita_h264_decode_frame(); the
 * jump frame is then followed to the screen by comparing frame sequence numbers, so it still
 * completes when the queue dropped the frame, a newer decode replaced it
 * or the freeze path showed an older picture. Log-only: nothing here changes behaviour. */

/* Recv thread only: the detector state and the running frame counter (frame_seq stored in each
 * DecodeSlot, 0 = no frame yet). */
static PressMeter press_meter;
static uint32_t press_frame_seq = 0;
/* Jumps armed whose hand-off ring was full (the UI thread had not shown the earlier ones). The
 * jump is dropped, not queued. Recv writes. */
static volatile uint32_t press_lost_total = 0;

/* Armed jumps, recv thread -> UI thread, no lock and no seqlock: a single-producer /
 * single-consumer ring. Several jumps can be in flight at once (answers 300 ms apart, a picture
 * is shown up to about 150 ms after it is assembled). press_jump_head counts jumps armed and is
 * written only by the recv thread; press_jump_tail counts jumps completed and is written only by
 * the UI thread. A slot is written by recv only while head - tail < PRESS_JUMP_RING_DEPTH, i.e.
 * after the UI thread has finished reading it and advanced the tail; the UI thread reads a slot
 * only after seeing the head move past it. Barriers order the slot contents against the counter
 * on each side. */
#define PRESS_JUMP_RING_DEPTH 8
static PressJump press_jump_ring[PRESS_JUMP_RING_DEPTH];
static uint32_t press_jump_ring_frame_seq[PRESS_JUMP_RING_DEPTH];
static volatile uint32_t press_jump_head = 0;
static volatile uint32_t press_jump_tail = 0;

/* Decode thread -> UI thread: which frame is sitting in frame_texture and when its decode
 * finished, published as a pair under the same seqlock scheme (press_pub_lock) so the UI
 * thread never pairs one frame's number with another frame's decode-done time. Written in
 * decode_frame_now() under `mtx`, next to incoming_frame_decode_done_us. */
static volatile uint32_t press_pub_lock = 0;
static volatile uint32_t incoming_frame_seq = 0;
static volatile uint64_t press_pub_decode_done_us = 0;

/* Attempts of the lock-free reads above before giving up until the next frame / swap. */
#define PRESS_SEQLOCK_READ_ATTEMPTS 4

/* Consecutive corrupt-frame presentations. Reset on any clean frame.
 * When it reaches FREEZE_MAX_STREAK the freeze is released unconditionally. */
static int frozen_frame_streak = 0;

/* Maximum consecutive frames we will hold a frozen image. At this cap the
 * live (possibly corrupted) frame is presented so the picture always resumes. */
#define FREEZE_MAX_STREAK 8

typedef struct {
  unsigned int texture_width;
  unsigned int texture_height;
  unsigned int source_width;
  unsigned int source_height;
  float origin_x;
  float origin_y;
  float region_x1;
  float region_y1;
  float region_x2;
  float region_y2;
} image_scaling_settings;

static image_scaling_settings image_scaling = {0};

/* Decode/display mutex. Was originally declared much further down this file (right
 * before the SPSC decode queue section); moved up here (GH #245 code review fix) so
 * promote_decoded_frame_to_last_good() below -- which is called with this lock held, see
 * its comment -- doesn't reference it before its declaration. Still the same single
 * mutex used throughout decode_frame_now() further down. */
ChiakiMutex mtx;

/* Promote the just-decoded frame (currently sitting in `frame_texture`) to be the
 * new last-good frame. Runs on the UI thread only, called from
 * vita_video_render_latest_frame() whenever the frame it just picked up is clean.
 *
 * GH #245 ping-pong state machine (replaces the old ~2 MB sceClibMemcpy):
 *   frame_texture and last_good_texture are the two fixed texture allocations from
 *   video_setup_framebuffer(). "Promoting" a clean frame means the texture that was
 *   just decoded (frame_texture) becomes the new last_good_texture, and the OLD
 *   last_good_texture -- a texture nobody is displaying right now -- becomes the new
 *   frame_texture, i.e. the decoder's next write target. That's a 2-pointer exchange,
 *   O(1), zero bytes copied.
 *
 *   Three presentation branches, one decode target each (see
 *   vita_video_render_latest_frame() below for the branch bodies):
 *     - corrupt, streak < cap:  present last_good_texture (held). NOT swapped here --
 *       frame_texture (the corrupt buffer) is left as the decode target, so the
 *       decode thread keeps overwriting the SAME non-last-good texture on every
 *       subsequent corrupt frame in the streak. last_good_texture is never touched,
 *       so the held picture never changes underneath the freeze.
 *     - clean:                 this function runs. frame_texture <-> last_good_texture
 *       swap. The decode thread's next call re-reads frame_texture (now the OLD
 *       last-good) as its target.
 *     - corrupt, cap-release:  present frame_texture directly (whatever decoded, even
 *       though corrupt). NOT swapped -- last_good_texture must only ever hold a
 *       CONFIRMED-clean frame, so a corrupt cap-release frame must never be promoted
 *       into it.
 *   Two textures are sufficient for all three branches because the decode thread
 *   NEVER repoints frame_texture itself (see its declaration comment) -- it only
 *   changes when THIS function swaps it. A third buffer would only add slack for
 *   the cap-release GPU-read race noted below; it is not required for the state
 *   machine itself.
 *
 * Concurrency -- CORRECTED after code review (the first version of this function
 * did not take `mtx` and was BLOCKING-REJECTED: `mtx` held by decode_frame_now()
 * only serializes the single decode thread against itself, which buys nothing
 * against the UI thread; without a lock here, decode_thread_func()'s next iteration
 * -- which has no backpressure on UI consumption, see frame_overwrite_count -- could
 * re-enter decode_frame_now(), re-read the still-unswapped frame_texture, and start
 * sceAvcdecDecode DMA-writing it while draw_streaming() below is having the GPU read
 * the very same buffer. Worse than the pre-fix design too: the corruption would be
 * baked into last_good_texture and redrawn on every subsequent freeze-hold frame
 * until the next clean promote, not just glitch one draw):
 *
 *   The caller (the claim in vita_video_render_latest_frame(), #416) holds `mtx`
 *   around this swap -- the SAME lock decode_frame_now() holds for its entire body, from reading
 * frame_texture to set picture.frame.pPicture[0] through the sceAvcdecDecode call and the metadata
 *   publish (with Faster display it lets go of it during the decode, but only when no picture is
 *   ready in frame_texture, in which case this swap is not reached). That makes this swap and one
 * full decode_frame_now() call mutually exclusive; the two possible lock-acquisition orderings are
 * both safe:
 *     - UI wins the race: the swap completes first, so frame_texture already holds
 *       the OTHER (old last-good) buffer by the time decode_frame_now() next
 *       acquires `mtx` and reads it -- decode never touches the buffer UI is about
 *       to draw.
 *     - decode wins the race: decode_frame_now()'s entire critical section (read,
 *       decode, publish) completes and releases `mtx` before this function's lock
 *       attempt can proceed -- so by the time the swap runs and draw_streaming()
 *       is later called, decode's write to that buffer already finished. No
 *       concurrent GPU read vs. decode-thread write is reachable in either
 *       ordering.
 *   The critical section is the claim (flag clear, per-picture facts, this swap) --
 *   it does NOT extend across
 *   draw_streaming()/vita2d_wait_rendering_done() a few lines below in the caller,
 *   so the GPU wait is never done while holding `mtx`.
 *   This makes the "genuine improvement over pre-fix" claim actually true: pre-fix,
 *   frame_ready_for_display was cleared before drawing and the decode thread could
 *   freely start overwriting the very texture still being drawn on every frame (see
 *   the field comment on frame_ready_for_display); post-fix, that specific hazard is
 *   closed by this lock for the clean-frame path, which is the common case.
 *   Cost / lock-order: since #416 the UI thread takes `mtx` once per claimed frame
 *   (clean or corrupt); only the two early returns (teardown gate and "no frame
 *   ready") stay lock-free. The UI thread can block at the claim for up to one
 *   sceAvcdecDecode call (tracked at runtime via context.stream.decode_avg_us /
 *   decode_max_us) if it loses the race -- negligible against the 30.5ms memcpy
 *   this change removes. No other lock is held by the UI thread at this call site
 *   (it does not touch decode_q_mtx, which is decode-thread-internal and always
 *   released before decode_frame_now() is entered -- see decode_thread_func()), so
 *   there is no lock-order cycle to introduce.
 *
 * The one case this lock does NOT cover: the corrupt/cap-release branch presents
 * frame_texture directly without calling this function at all (by design -- see
 * above), so frame_texture remains the decode thread's target through that draw,
 * completely outside this mutex. If the decode thread starts a new decode while
 * that particular draw's vita2d_wait_rendering_done() has not yet returned, it can
 * still race the GPU read -- identical in kind to the pre-fix race, genuinely
 * narrowed (not eliminated) to the rare cap-release path (FREEZE_MAX_STREAK
 * consecutive corrupt frames) and the startup edge case before the first clean
 * frame, instead of firing on every single frame as it did before this change.
 * Closing it completely would need either extending the lock to that branch too
 * (which, since that branch's draw is fast, would only add a comparably small
 * stall) or a third buffer -- deliberately not implemented here; flagging it
 * rather than papering over it. */
static vita2d_texture *promote_decoded_frame_to_last_good(void) {
  if (last_good_texture == NULL) {
    /* Degraded mode: the second allocation failed in video_setup_framebuffer().
     * There is nothing to swap into -- keep presenting the sole texture, matching
     * the pre-fix single-texture behavior exactly (freeze suppression stays
     * disabled via the last_good_texture == NULL checks elsewhere in this file). */
    return frame_texture;
  }
  vita2d_texture *newly_decoded = frame_texture;
  frame_texture = last_good_texture;
  last_good_texture = newly_decoded;
  uint32_t newly_decoded_seq = frame_texture_seq;
  frame_texture_seq = last_good_texture_seq;
  last_good_texture_seq = newly_decoded_seq;
  return last_good_texture;
}

static void record_decode_timing_sample(uint32_t decode_elapsed_us) {
  context.stream.decode_time_us = decode_elapsed_us;
  context.stream.decode_window_total_us += decode_elapsed_us;
  if (decode_elapsed_us > context.stream.decode_window_max_us)
    context.stream.decode_window_max_us = decode_elapsed_us;
  context.stream.decode_window_count++;
}

/* PIPE/DECHOLD (#413, docs/design/streaming.md section 9.2): does the hardware decoder hold
 * pictures back? Decode thread only (everything below is read and written in
 * decode_frame_now() under `mtx`, or in vita_h264_start() before the thread exists), except the
 * published window in context.stream.dechold_pub which the UI thread reads under a seqlock. */

/* Feed-time ring: frame number modulo this -> when that frame was handed to the decoder. Must
 * stay larger than DECHOLD_LAG_MAX or every plausible read-back would count as too old. */
#define DECHOLD_FEED_RING 64u
/* A read-back more than this many frame numbers behind the frame just fed is not believed. */
#define DECHOLD_LAG_MAX 32u
/* The "no timestamp" value the decoder is primed with before every decode (and the value both
 * halves of the access unit's pts carried before #413). */
#define DECHOLD_PTS_SENTINEL 0xFFFFFFFFu

typedef struct {
  uint32_t fed;      /* decodes accepted by the decoder (sceAvcdecDecode returned >= 0) */
  uint32_t handed;   /* pictures handed back (sum of numOfOutput) */
  uint32_t hold_min; /* fed - handed, extremes over the window (running totals, not deltas) */
  uint32_t hold_max;
  uint32_t good;    /* read-backs that passed validation */
  uint32_t bad;     /* pictures whose read-back failed validation */
  uint32_t stale;   /* good read-backs whose feed time is no longer in the ring */
  uint32_t lag_min; /* frame numbers fed minus read back, good read-backs only */
  uint32_t lag_max;
  uint64_t lag_sum;
  uint32_t hold_us_n; /* good, non-stale read-backs */
  uint64_t hold_us_sum;
  uint32_t hold_us_max;
  uint32_t avail_min;   /* smallest sceAvcdecDecodeAvailableSize read before a decode */
  uint32_t pull_try;    /* extra empty-unit decode calls made (see decoder_pull_picture) */
  uint32_t pull_got;    /* of those, calls that returned a picture */
  uint32_t pull_err;    /* of those, calls that returned an error */
  uint32_t pull_us_max; /* longest such call, microseconds */
} DecHoldAcc;

/* avail_min value meaning "no decode saw the available size yet this window". */
#define DECHOLD_AVAIL_NONE 0xFFFFFFFFu
/* The pull floor a session starts with: any hold above it is worth one pull attempt. */
#define DECHOLD_PULL_FLOOR_START 0u
/* With no empty pull for this long since the last floor change, the floor steps down by one. */
#define DECHOLD_PULL_FLOOR_DECAY_US 3000000u

static DecHoldAcc dechold_acc;
static uint32_t dechold_fed_total = 0;
static uint32_t dechold_handed_total = 0;
/* Pull state, decode thread only, reset per session. A pull is tried only while the hold is above
 * the floor; a pull that returns no picture raises the floor to the current hold; after
 * DECHOLD_PULL_FLOOR_DECAY_US without a floor change the floor steps down by one, never below the
 * session's starting floor (the floor the first empty pull set; DECHOLD_PULL_FLOOR_START until
 * then), because every probe below it costs a skipped picture; a pull that errors turns pulling off
 * for the rest of the session. Pulling is armed once the decoder has handed back its first picture
 * (dechold_handed_total > 0), so there is no separate flag. */
static uint32_t dechold_pull_floor = DECHOLD_PULL_FLOOR_START;
static uint32_t dechold_pull_base = DECHOLD_PULL_FLOOR_START; /* the session's starting floor */
static bool dechold_pull_base_set = false;                    /* first empty pull has set it */
static bool dechold_pull_disabled = false;
static uint64_t dechold_pull_floor_change_us = 0; /* process time of the last floor raise or drop */
static uint32_t dechold_feed_seq[DECHOLD_FEED_RING];
static uint64_t dechold_feed_us[DECHOLD_FEED_RING];

/* Frames fed minus pictures handed back, never negative. */
static uint32_t dechold_current_hold(void) {
  return dechold_fed_total >= dechold_handed_total ? dechold_fed_total - dechold_handed_total : 0;
}

/* Starts a fresh window whose hold extremes begin at the current hold. */
static void dechold_reset_window(void) {
  memset(&dechold_acc, 0, sizeof(dechold_acc));
  dechold_acc.hold_min = dechold_current_hold();
  dechold_acc.hold_max = dechold_acc.hold_min;
  dechold_acc.avail_min = DECHOLD_AVAIL_NONE;
}

/* Clears all PIPE/DECHOLD decode-thread state; called from vita_h264_start(). */
static void dechold_reset_session(void) {
  dechold_fed_total = 0;
  dechold_handed_total = 0;
  dechold_pull_floor = DECHOLD_PULL_FLOOR_START;
  dechold_pull_base = DECHOLD_PULL_FLOOR_START;
  dechold_pull_base_set = false;
  dechold_pull_disabled = false;
  dechold_pull_floor_change_us = 0;
  memset(dechold_feed_seq, 0, sizeof(dechold_feed_seq));
  memset(dechold_feed_us, 0, sizeof(dechold_feed_us));
  dechold_reset_window();
}

/* Reduces the window to 32-bit fields, publishes it to the UI thread under the dechold_lock
 * seqlock (odd while writing; the reader retries unless it saw the same even value before and
 * after) and starts the next window. Decode thread, about once per second. */
static void dechold_close_window(void) {
  const DecHoldAcc *a = &dechold_acc;
  DecHoldWindow out;
  out.fed = a->fed;
  out.handed = a->handed;
  out.hold = dechold_current_hold();
  out.hold_min = a->hold_min;
  out.hold_max = a->hold_max;
  out.lag_min = a->good > 0 ? a->lag_min : 0;
  out.lag_max = a->good > 0 ? a->lag_max : 0;
  out.lag_avg_x100 =
      a->good > 0 ? (uint32_t)((a->lag_sum * OCC_AVG_FIXED_POINT_SCALE) / a->good) : 0;
  out.hold_us_avg = a->hold_us_n > 0 ? (uint32_t)(a->hold_us_sum / a->hold_us_n) : 0;
  out.hold_us_max = a->hold_us_max;
  out.good = a->good;
  out.bad = a->bad;
  out.stale = a->stale;
  out.avail_min = a->avail_min == DECHOLD_AVAIL_NONE ? 0 : a->avail_min;
  out.pull_try = a->pull_try;
  out.pull_got = a->pull_got;
  out.pull_err = a->pull_err;
  out.pull_us_max = a->pull_us_max;
  out.pull_floor = dechold_pull_floor;

  context.stream.dechold_lock++;
  __sync_synchronize();
  context.stream.dechold_pub = out;
  __sync_synchronize();
  context.stream.dechold_lock++;

  dechold_reset_window();
}

/* Accounts for one frame handed to the decoder in a decode it accepted (return value >= 0).
 * frame_seq is the number fed as the access unit's pts, fed_us the clock read taken before the
 * call. Output accounting is separate (dechold_record_output) so an extra pull call can record a
 * picture without counting as a feed. */
static void dechold_record_feed(uint32_t frame_seq, uint64_t fed_us) {
  uint32_t slot = frame_seq % DECHOLD_FEED_RING;
  dechold_feed_seq[slot] = frame_seq;
  dechold_feed_us[slot] = fed_us;

  dechold_fed_total++;
  dechold_acc.fed++;
}

/* Accounts for the output of one accepted decode call, normal or pull: num_output pictures were
 * handed back, done_us is the clock read after the call, readback_pts the output picture's
 * info.pts. frame_seq is the frame number fed by the decode that this call belongs to. Returns
 * true and the read-back frame number in *readback_seq when the call produced a picture whose pts
 * echoes a number we could have fed; false otherwise (no picture, or a read-back that fails
 * validation). */
static bool dechold_record_output(uint32_t frame_seq, uint64_t done_us, uint32_t num_output,
                                  const SceVideodecTimeStamp *readback_pts,
                                  uint32_t *readback_seq) {
  DecHoldAcc *a = &dechold_acc;

  dechold_handed_total += num_output;
  a->handed += num_output;
  uint32_t hold = dechold_current_hold();
  if (hold < a->hold_min)
    a->hold_min = hold;
  if (hold > a->hold_max)
    a->hold_max = hold;

  if (num_output == 0)
    return false;

  uint32_t rb_lower = readback_pts->lower;
  uint32_t lag = frame_seq - rb_lower;
  if (readback_pts->upper != 0 || rb_lower == 0 || rb_lower == DECHOLD_PTS_SENTINEL ||
      lag > DECHOLD_LAG_MAX) {
    a->bad++;
    return false;
  }

  if (a->good == 0 || lag < a->lag_min)
    a->lag_min = lag;
  if (lag > a->lag_max)
    a->lag_max = lag;
  a->lag_sum += lag;
  a->good++;

  uint32_t rb_slot = rb_lower % DECHOLD_FEED_RING;
  if (dechold_feed_seq[rb_slot] != rb_lower) {
    a->stale++;
  } else {
    uint32_t hold_us = (uint32_t)(done_us - dechold_feed_us[rb_slot]);
    a->hold_us_n++;
    a->hold_us_sum += hold_us;
    if (hold_us > a->hold_us_max)
      a->hold_us_max = hold_us;
  }
  *readback_seq = rb_lower;
  return true;
}

void update_scaling_settings(int width, int height) {
  // The texture is the decoder's frame size, never smaller than the screen (video_geometry.h).
  VideoGeometry g = video_geometry_compute(width, height);
  image_scaling.texture_width = g.texture_width;
  image_scaling.texture_height = g.texture_height;
  image_scaling.source_width = g.source_width;
  image_scaling.source_height = g.source_height;
  image_scaling.origin_x = 0;
  image_scaling.origin_y = 0;
  image_scaling.region_x1 = 0;
  image_scaling.region_y1 = 0;
  image_scaling.region_x2 = SCREEN_WIDTH;
  image_scaling.region_y2 = SCREEN_HEIGHT;

  // Fill Screen mode uses vita2d_draw_texture_part_scale in draw_streaming() from the source
  // size, so only the aspect-preserving layout is computed here.
  if (!context.config.stretch_video) {
    image_scaling.region_x2 = g.dest_width;
    image_scaling.region_y2 = g.dest_height;
    image_scaling.origin_x = g.origin_x;
    image_scaling.origin_y = g.origin_y;
  }

  LOGD("update_scaling_settings: src=%ux%u tex=%ux%u dst=%.0fx%.0f stretch=%s",
       image_scaling.source_width, image_scaling.source_height, image_scaling.texture_width,
       image_scaling.texture_height, image_scaling.region_x2, image_scaling.region_y2,
       context.config.stretch_video ? "true" : "false");
}

/* -----------------------------------------------------------------------
 * SPSC decode queue: producer = Takion recv thread, consumer = decode thread
 * (GH #188: decouple sceAvcdecDecode from the recv thread to fix jitter inflation)
 * ----------------------------------------------------------------------- */

/* VitaPlay beta 1: the queue is a byte ring (decode_ring.h) allocated once per stream. Each
 * frame takes the bytes it needs, contiguous, and the decoder reads it in place. The oldest entry
 * is the one being decoded; it stays in the ring until the decode thread pops it.
 *
 * Short queue (Long Decode Queue off): 3 frames, the one being decoded included, as the 4-slot
 * ring of VitaRPS5 4.2.2 (3 usable). Long queue (on, the default): 64 frames and 4 MB, about 1 s
 * at 60 fps, so the frames of a Wi-Fi freeze that arrive together are decoded instead of thrown
 * away (VitaMoon's T6). */
#define DECODE_QUEUE_SHORT_ENTRIES 3u
#define DECODE_QUEUE_LONG_ENTRIES 64u
/* Largest frame accepted -- headroom for worst-case IDR frames (~60-120 KB). */
#define DECODE_SLOT_CAPACITY (256 * 1024)
#define DECODE_QUEUE_SHORT_BYTES (DECODE_QUEUE_SHORT_ENTRIES * DECODE_SLOT_CAPACITY)
#define DECODE_QUEUE_LONG_BYTES (4u * 1024u * 1024u)
/* Trailing zero-pad required by sceAvcdecDecode (== CHIAKI_VIDEO_BUFFER_PADDING_SIZE). */
#define DECODE_SLOT_PAD 64
/* After an overflow, IDR requests to the console are spaced by at least this much. */
#define DECODE_RESYNC_IDR_GAP_US (100 * 1000)

/* Use a SEPARATE mutex from the existing decode `mtx` so the recv thread's
 * critical section (memcpy + index bump) never contends with the decode mutex
 * while a multi-ms sceAvcdecDecode is in flight. */
static DecodeRing decode_ring;
static DecodeRingEntry decode_ring_entries[DECODE_QUEUE_LONG_ENTRIES];
/* Entries of the ring set up for this stream (T9 skips its wait when the ring is full). */
static uint32_t decode_ring_capacity = DECODE_QUEUE_LONG_ENTRIES;
static uint8_t *decode_ring_storage = NULL;
/* Overflow (patch 7, VitaPlay): the frame that does not fit is dropped and so is every frame after
 * it until a key frame arrives, while the console is asked for one. Receive thread only. */
static bool decode_resync_pending = false;
static uint64_t decode_resync_idr_us = 0;
static uint32_t decode_resync_frames = 0; /* frames dropped while waiting for the key frame */
static uint32_t decode_overflows = 0;     /* times the queue was full */
/* T9 (spaced decoder calls), decode thread only: waits made and their total. */
static uint32_t spacing_waits = 0;
static uint64_t spacing_wait_us_total = 0;
static ChiakiMutex decode_q_mtx;
static ChiakiCond decode_q_cond;
static ChiakiThread decode_thread;
static volatile bool decode_thread_should_exit = false;
/* True only when chiaki_thread_create succeeded in vita_h264_start(). Guards the
 * chiaki_thread_join call in vita_h264_stop() so we never join a phantom thread. */
static bool decode_thread_started = false;
/* Frames dropped from the queue before decode (pre-decode drop breaks the DPB
 * reference chain; a post-decode overwrite counted in frame_overwrite_count
 * does not). Should be ~0 on a healthy LAN; exposed in PIPE/FPS for A/B. */
static uint32_t decode_queue_drops = 0;

/* Session-long decode anomaly counters (GH #251 A/B instrumentation). Written
 * only from decode_frame_now(), which always runs on the dedicated VitaDecode
 * thread (see that function's declaration comment) -- single-writer, so plain
 * uint32_t statics need no locking. Read back on the session/stop thread in
 * vita_h264_stop() AFTER chiaki_thread_join(&decode_thread), which establishes
 * a happens-before edge and makes that read safe without atomics.
 * Baseline across 22 hardware logs: ret<0 has NEVER occurred; numOfOutput==0
 * only in the first ~900ms after stream start. Any deviation under
 * drift-submit (a later task in the #251 fix feeds previously-discarded
 * missing-reference P-frames to the decoder) is the signal these exist to
 * catch. */
static uint32_t decode_neg_ret_count = 0;
static uint32_t decode_no_output_count = 0;
/* #418: failed decodes (ret < 0) that found an earlier picture still unclaimed and withdrew it.
 * Same threading as the two counters above. */
static uint32_t decode_ready_dropped_count = 0;

/* First-N-then-suppress guard for the per-occurrence DECODE/ANOM log lines
 * below. If the decoder starts erroring, those lines fire 30-60/s and would
 * flood the log ring -- which silently evicts its OLDEST entries under load
 * -- destroying the pre-burst context this A/B instrumentation exists to
 * preserve. The counters above still increment on every occurrence (the
 * totals line in vita_h264_stop() covers magnitude); only the per-occurrence
 * log line is suppressed past the Nth. Reset alongside the counters in
 * vita_h264_stop(). */
#define DECODE_ANOM_LOG_MAX 5
static uint32_t decode_neg_ret_logged = 0;
static uint32_t decode_no_output_logged = 0;
static uint32_t decode_ready_dropped_logged = 0;

/* #413 probes, same threading and reset as the counters above. buf_small: frames dropped because
 * the decoder's input buffer had less room than the frame (logged with the same
 * first-N-then-suppress guard). miss_*: PIPE/DECMISS lines (decodes that returned no picture),
 * capped per session at DECODE_MISS_LOG_MAX with the rest counted. pull_*: session totals of the
 * empty-unit pull calls. */
#define DECODE_MISS_LOG_MAX 64u
static uint32_t decode_buf_small_count = 0;
static uint32_t decode_buf_small_logged = 0;
static uint32_t decode_miss_logged = 0;
static uint32_t decode_miss_suppressed = 0;
static uint32_t decode_pull_try_total = 0;
static uint32_t decode_pull_got_total = 0;
static uint32_t decode_pull_err_total = 0;
/* Process-time start of the previous normal decode call; 0 before the first of a session. */
static uint64_t decode_prev_start_us = 0;

/* Decode queue occupancy (latency investigation, item 2) — TIME-WEIGHTED, not a naive
 * average of samples taken only at push/pop. Code review (2026-08) caught the original
 * push/pop-sample design as structurally biased: a sample taken right after a push, or
 * right before a pop (before the ring entry is popped), is >=1 by construction every single
 * time, AND no sample is ever taken during the multi-ms sceAvcdecDecode window -- which is
 * precisely when a real backlog would sit. A healthy stream and one genuinely stuck at
 * depth 1 both reported "avg=1", which is the exact question this leading-hypothesis
 * metric exists to answer.
 *
 * Instead this tracks depth as a step function: every time depth actually changes (a push
 * increments it, a head-advance after decode decrements it — both already happen under
 * decode_q_mtx), we close out the interval the PREVIOUS depth was in effect for and add
 * depth*duration to a running area accumulator. avg = area / elapsed at window-close. This
 * correctly attributes the entire sceAvcdecDecode duration to whatever depth was in effect
 * when decode started (which does not change until the post-decode head-advance), instead
 * of missing it entirely. Uses sceKernelGetProcessTimeWide() to match every other
 * timestamp already taken at these call sites (decode_frame_now() timing, etc.) — see the
 * item-1 clock-domain comment in vita_video_render_latest_frame() for why that's the
 * correct choice on this file's side of the boundary. */
static uint64_t decode_q_occ_area_us = 0;          // Σ(depth × duration_us) since window start
static uint64_t decode_q_occ_window_start_us = 0;  // Window anchor for area -> avg normalization
static uint64_t decode_q_occ_last_change_us = 0;   // Timestamp of the last depth transition
static uint32_t decode_q_occ_last_depth = 0;       // Depth in effect since last_change_us
static uint32_t decode_q_occ_max_sample = 0;       // Peak depth observed since window start

/* Record a depth transition (push or post-decode head-advance). Must be called with
 * decode_q_mtx held. Closes out the interval the previous depth held (area += depth *
 * elapsed), then adopts new_depth as the depth in effect going forward. O(1), no
 * allocation, no I/O beyond the one timestamp syscall the caller already needed anyway. */
/* The queue depth as last recorded, for T12's poll loop, which runs without decode_q_mtx (it
 * holds `mtx`; the two are never nested). Written under decode_q_mtx; one aligned word. */
static volatile uint32_t decode_q_depth_pub = 0;

static void record_decode_queue_depth_locked(uint32_t new_depth, uint64_t now_us) {
  decode_q_depth_pub = new_depth;
  if (decode_q_occ_last_change_us != 0) {
    uint64_t elapsed_us = now_us - decode_q_occ_last_change_us;
    decode_q_occ_area_us += (uint64_t)decode_q_occ_last_depth * elapsed_us;
  }
  decode_q_occ_last_change_us = now_us;
  decode_q_occ_last_depth = new_depth;
  if (new_depth > decode_q_occ_max_sample)
    decode_q_occ_max_sample = new_depth;
}

/* Moved below the decode queue occupancy accumulators above (was originally declared near
 * the top of this file) so its window-close block can reference decode_q_mtx /
 * decode_q_occ_* without a forward-declaration. Only caller is decode_frame_now(),
 * further below, so this move is purely a declaration-order fix. */
static volatile uint32_t pictures_in = 0; /* written by the decode thread only */

uint32_t vita_video_pictures_in(void) {
  return pictures_in;
}

static void record_incoming_frame_sample(void) {
  uint64_t now_us = sceKernelGetSystemTimeWide();
  pictures_in++;
  if (context.stream.fps_window_start_us == 0)
    context.stream.fps_window_start_us = now_us;

  context.stream.fps_window_frame_count++;
  if (now_us - context.stream.fps_window_start_us >= 1000000) {
    context.stream.measured_incoming_fps = context.stream.fps_window_frame_count;
    if (metrics_log_on()) {
      uint32_t requested = context.stream.negotiated_fps;
      if (requested == 0)
        requested = 30;
      LOGD("Video FPS — incoming %u fps (requested %u)", context.stream.measured_incoming_fps,
           requested);
    }
    // D1: Publish decode timing window stats
    if (context.stream.decode_window_count > 0) {
      context.stream.decode_avg_us =
          context.stream.decode_window_total_us / context.stream.decode_window_count;
      context.stream.decode_max_us = context.stream.decode_window_max_us;
    } else {
      context.stream.decode_avg_us = 0;
      context.stream.decode_max_us = 0;
    }
    context.stream.decode_window_total_us = 0;
    context.stream.decode_window_max_us = 0;
    context.stream.decode_window_count = 0;

    // PIPE/DECHOLD: same window, same thread (decode thread, via decode_frame_now()).
    dechold_close_window();

    // Latency investigation (item 2): publish TIME-WEIGHTED decode queue occupancy for
    // this window (see the decode_q_occ_area_us block above for why). Safe to lock
    // decode_q_mtx here: decode_thread_func() always unlocks it before calling
    // decode_frame_now() (which calls this function) and only re-acquires it afterwards
    // to pop the ring entry -- so decode_q_mtx is guaranteed free at this point, no
    // nested-lock/deadlock risk.
    //
    // CLOCK DOMAIN: this function's own `now_us` above is sceKernelGetSystemTimeWide()
    // (pre-existing, used for the fps window) -- a DIFFERENT clock than the
    // sceKernelGetProcessTimeWide() used for decode_q_occ_last_change_us at the push/pop
    // sites. Mixing them would corrupt the elapsed-time math, so a fresh
    // sceKernelGetProcessTimeWide() read is taken here, scoped only to the queue-depth
    // interval close-out below.
    chiaki_mutex_lock(&decode_q_mtx);
    uint64_t proc_now_us = sceKernelGetProcessTimeWide();
    /* Close out the currently-open depth interval up to this window boundary, so a
     * long-running decode (which produces no push/pop event of its own) still gets
     * attributed to whichever window it overlaps at close time. */
    if (decode_q_occ_last_change_us != 0) {
      uint64_t elapsed_us = proc_now_us - decode_q_occ_last_change_us;
      decode_q_occ_area_us += (uint64_t)decode_q_occ_last_depth * elapsed_us;
      decode_q_occ_last_change_us = proc_now_us;
    }
    uint64_t area_us = decode_q_occ_area_us;
    uint64_t window_elapsed_us =
        decode_q_occ_window_start_us != 0 ? (proc_now_us - decode_q_occ_window_start_us) : 0;
    uint32_t occ_max = decode_q_occ_max_sample;
    decode_q_occ_area_us = 0;
    decode_q_occ_max_sample = decode_q_occ_last_depth;  // Next window starts from "now", not 0
    decode_q_occ_window_start_us = proc_now_us;
    chiaki_mutex_unlock(&decode_q_mtx);
    /* Code review fix: a 4-slot queue's whole interesting range is 0.00-4.00 frames, and
     * the hypothesis under test is a SUB-FRAME persistent depth shift -- plain integer
     * division would floor 1.2 and 1.9 to the same "1", hiding exactly the signal this PR
     * exists to find. Scale by OCC_AVG_FIXED_POINT_SCALE before dividing (multiply in
     * 64-bit: area_us is bounded by ~DECODE_QUEUE_LONG_ENTRIES * 1e6 per window, so
     * area_us * 100 is comfortably inside uint64_t before the divide). decode_q_occ_avg is
     * therefore fixed-point (see stream_state.h) -- host_metrics.c formats it as X.XX. */
    context.stream.decode_q_occ_avg =
        window_elapsed_us > 0
            ? (uint32_t)((area_us * (uint64_t)OCC_AVG_FIXED_POINT_SCALE) / window_elapsed_us)
            : decode_q_occ_last_depth * OCC_AVG_FIXED_POINT_SCALE;
    context.stream.decode_q_occ_max = occ_max;

    context.stream.fps_window_frame_count = 0;
    context.stream.fps_window_start_us = now_us;
  }
}

typedef struct SceVideodecMemInfo {
  SceUInt32 memSize;

} SceVideodecMemInfo;

typedef struct SceVideodecCtrl {
  SceAvcdecBuf memBuf;
  SceUID memBufUid;

  SceUIntVAddr vaContext;
  SceUInt32 contextSize;
} SceVideodecCtrl;
extern SceInt32 sceVideodecQueryMemSize(SceUInt32 codecType,
                                        const SceVideodecQueryInitInfo *pInitInfo,
                                        SceVideodecMemInfo *pMemInfo);
/* Extended videodec + codec-engine API not yet in VitaSDK headers (GCC 15
 * hard-errors on implicit declarations; symbols exist in stub libs). */
extern SceInt32 sceVideodecInitLibraryWithUnmapMem(SceVideodecType codec, SceVideodecCtrl *libCtrl,
                                                   const SceVideodecQueryInitInfo *initInfo);
extern SceUID sceCodecEngineOpenUnmapMemBlock(void *base, SceUInt32 size);
extern SceInt32 sceCodecEngineCloseUnmapMemBlock(SceUID unmapUid);
extern SceUIntVAddr sceCodecEngineAllocMemoryFromUnmapMemBlock(SceUID unmapUid, SceUInt32 size,
                                                               SceUInt32 alignment);
extern SceInt32 sceCodecEngineFreeMemoryFromUnmapMemBlock(SceUID unmapUid, SceUIntVAddr vaCtx);
extern SceInt32 sceAvcdecDecodeAvailableSize(const SceAvcdecCtrl *decoder);

/* The firmware's "Internal" entry points, the only way found in other homebrew to set the AVC
 * decoder up above 720p (the public ones stop at H.264 level 3.1). Not in the SDK headers; the
 * stub libraries carry the NIDs. Sources: VitaIPTV src/tsplayer.c decoder_core_open_internal,
 * OpenNOW-vita decoder.rs try_initialize_internal, wiliwili ffmpeg.patch. */
extern SceInt32 sceVideodecSetConfigInternal(SceVideodecType codec, SceInt32 config);
extern SceInt32 sceAvcdecSetDecodeMode(SceVideodecType codec, SceInt32 mode);
extern SceInt32 sceVideodecQueryMemSizeInternal(SceVideodecType codec,
                                                const SceVideodecQueryInitInfo *pInitInfo,
                                                SceVideodecMemInfo *pMemInfo);
extern SceInt32 sceVideodecInitLibraryWithUnmapMemInternal(
    SceVideodecType codec, SceVideodecCtrl *libCtrl, const SceVideodecQueryInitInfo *initInfo);
extern SceInt32 sceAvcdecQueryDecoderMemSizeInternal(SceVideodecType codec,
                                                     const SceAvcdecQueryDecoderInfo *query,
                                                     SceAvcdecDecoderInfo *decoderInfo);
extern SceInt32 sceAvcdecCreateDecoderInternal(SceVideodecType codec, SceAvcdecCtrl *decoder,
                                               const SceAvcdecQueryDecoderInfo *query);
/* Decode: feed one access unit, then pull the picture that is ready (if any). `pic` is the int both
 * calls share (VitaIPTV tsplayer.c keeps one per decoder). */
extern SceInt32 sceAvcdecDecodeAuInternal(SceAvcdecCtrl *decoder, SceAvcdecAu *au, SceInt32 *pic);
extern SceInt32 sceAvcdecDecodeGetPictureWithWorkPictureInternal(SceAvcdecCtrl *decoder,
                                                                 SceAvcdecArrayPicture *pictures,
                                                                 SceAvcdecArrayPicture *work,
                                                                 SceInt32 *pic);

SceAvcdecAu au = {0};
SceAvcdecArrayPicture array_picture = {0};
struct SceAvcdecPicture picture = {0};
struct SceAvcdecPicture *pictures = {&picture};

static void video_cleanup_decoder(void) {
  if (video_status != INIT_AVC_DEC)
    return;
  sceAvcdecDeleteDecoder(decoder);
  video_status--;
}

static void video_cleanup_decoder_memblock(void) {
  if (video_status != INIT_DECODER_MEMBLOCK)
    return;

  if (decoderblock >= 0) {
    sceKernelFreeMemBlock(decoderblock);
    decoderblock = -1;
  }
  if (decoder != NULL) {
    free(decoder);
    decoder = NULL;
  }
  if (decoder_info != NULL) {
    free(decoder_info);
    decoder_info = NULL;
  }
  video_status--;
}

static void video_cleanup_avc_lib(void) {
  if (video_status != INIT_AVC_LIB)
    return;

  sceVideodecTermLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC);
  if (decoder_internal)
    LOGW(
        "DECODE/INTERNAL codec state stays set after this session (config=2 decode_mode=0x80, no "
        "reset call known); a later 540p/720p session in this app run may be affected");

  if (videodecContext != 0) {
    sceCodecEngineFreeMemoryFromUnmapMemBlock(videodecUnmap, videodecContext);
    videodecContext = 0;
  }

  if (videodecUnmap != -1) {
    sceCodecEngineCloseUnmapMemBlock(videodecUnmap);
    videodecUnmap = -1;
  }

  if (videodecblock != -1) {
    sceKernelFreeMemBlock(videodecblock);
    videodecblock = -1;
  }
  video_status--;
}

static void video_cleanup_framebuffer(void) {
  if (video_status != INIT_FRAMEBUFFER)
    return;
  /* VitaPlay beta 1: the textures change roles during a Smooth stream, so free what was
   * allocated, not what each role points at. */
  for (int i = 0; i < owned_n; i++) {
    if (owned_textures[i] != NULL)
      vita2d_free_texture(owned_textures[i]);
    owned_textures[i] = NULL;
  }
  owned_n = 0;
  frame_texture = NULL;
  last_good_texture = NULL;
  ready_n = 0;
  spare_n = 0;
  video_status--;
}

static int video_setup_framebuffer(int width, int height) {
  update_scaling_settings(width, height);
  /* Bigger than the screen: downscale with bilinear so a 2:1 step averages 2x2 pixels instead of
   * dropping three of four. At screen size the default filter is kept, so 540p is unchanged. */
  const bool downscale_linear =
      image_scaling.texture_width > SCREEN_WIDTH || image_scaling.texture_height > SCREEN_HEIGHT;
  const VideoDecoderPlan plan = video_geometry_decoder_plan(width, height);
  LOGW("DECODE/SETUP stream=%dx%d decoder=%ux%u texture=%ux%u path=%s refs=%d filter=%s", width,
       height, (unsigned int)VITA_DECODER_RESOLUTION(width),
       (unsigned int)VITA_DECODER_RESOLUTION(height), image_scaling.texture_width,
       image_scaling.texture_height, plan.use_internal ? "internal" : "public", plan.ref_frames,
       downscale_linear ? "linear" : "default");
  picture.frame.framePitch = image_scaling.texture_width;
  picture.frame.frameWidth = image_scaling.texture_width;
  picture.frame.frameHeight = image_scaling.texture_height;

  frame_texture =
      vita2d_create_empty_texture_format(image_scaling.texture_width, image_scaling.texture_height,
                                         SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
  if (frame_texture == NULL) {
    LOGE("DECODE/SETUP frame_texture alloc FAILED size=%ux%u bytes=%u", image_scaling.texture_width,
         image_scaling.texture_height,
         image_scaling.texture_width * image_scaling.texture_height * 4);
    return VITA_VIDEO_ERROR_NO_MEM;
  }
  /* Initial decode target, matching frame_texture's freshly-allocated value above.
   * decode_frame_now() re-reads frame_texture and re-sets this on every subsequent
   * decode (GH #245 ping-pong — frame_texture is repointed at runtime by
   * promote_decoded_frame_to_last_good()), so this assignment only matters for a
   * hypothetical decode that ran before the first ping-pong swap; kept for
   * defensive clarity rather than relying on that per-decode re-set alone. */
  if (downscale_linear)
    vita2d_texture_set_filters(frame_texture, SCE_GXM_TEXTURE_FILTER_LINEAR,
                               SCE_GXM_TEXTURE_FILTER_LINEAR);
  picture.frame.pPicture[0] = vita2d_texture_get_datap(frame_texture);
  owned_n = 0;
  owned_textures[owned_n++] = frame_texture;
  ready_n = 0;
  spare_n = 0;

  /* Allocate the twin "last good frame" texture. Same format and dimensions as
   * frame_texture. No copying happens between them (GH #245) -- clean frames are
   * promoted by swapping which of these two allocations frame_texture/
   * last_good_texture point to (see promote_decoded_frame_to_last_good()).
   * Failure is non-fatal: freeze suppression simply won't engage AND the
   * ping-pong never activates -- decode_frame_now() keeps targeting the sole
   * frame_texture allocation forever (last_good_texture stays NULL). */
  last_good_texture =
      vita2d_create_empty_texture_format(image_scaling.texture_width, image_scaling.texture_height,
                                         SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
  if (last_good_texture == NULL) {
    LOGE("DECODE/SETUP last_good_texture alloc FAILED size=%ux%u bytes=%u (freeze suppression off)",
         image_scaling.texture_width, image_scaling.texture_height,
         image_scaling.texture_width * image_scaling.texture_height * 4);
  } else if (downscale_linear) {
    vita2d_texture_set_filters(last_good_texture, SCE_GXM_TEXTURE_FILTER_LINEAR,
                               SCE_GXM_TEXTURE_FILTER_LINEAR);
  }
  if (last_good_texture != NULL)
    owned_textures[owned_n++] = last_good_texture;

  /* VitaPlay beta 1: the Smooth display's spares, at 720p and below (about 2 MB each at 540p,
   * 3.7 MB at 720p). Allocated whatever the mode, so the mode can change during the stream. */
  const bool smooth_size = image_scaling.texture_width * image_scaling.texture_height <= 1280 * 720;
  const bool screen_size =
      image_scaling.texture_width == SCREEN_WIDTH && image_scaling.texture_height == SCREEN_HEIGHT;
  const int spares_wanted = SMOOTH_SPARES + (screen_size && direct_may_come() ? 1 : 0);
  direct_sized = false;
  if (last_good_texture != NULL && smooth_size) {
    for (int i = 0; i < spares_wanted; i++) {
      vita2d_texture *t = vita2d_create_empty_texture_format(image_scaling.texture_width,
                                                             image_scaling.texture_height,
                                                             SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR);
      if (t == NULL) {
        LOGE("DECODE/SETUP smooth spare %d alloc FAILED (Smooth uses %d spare(s))", i, spare_n);
        break;
      }
      if (downscale_linear)
        vita2d_texture_set_filters(t, SCE_GXM_TEXTURE_FILTER_LINEAR, SCE_GXM_TEXTURE_FILTER_LINEAR);
      owned_textures[owned_n++] = t;
      spare_textures[spare_n++] = t;
    }
  }
  direct_sized = spare_n == SMOOTH_SPARES + 1 &&
                 vita2d_texture_get_stride(frame_texture) == DIRECT_ROW_PX * 4u;
  LOGD("DISPLAY/SETUP mode=%d smooth_spares=%d direct_possible=%d", context.config.display_mode,
       spare_n, direct_sized ? 1 : 0);

  return VITA_VIDEO_INIT_OK;
}

#define LOW_DELAY_MODE_NONE 0
#define LOW_DELAY_MODE_SONY 6

/* What the decoder is being set up with, kept for the failure lines below. Session thread only. */
static unsigned int setup_decoder_w = 0;
static unsigned int setup_decoder_h = 0;
static int setup_refs = 0;

/* One line for every decoder setup failure, naming the call, its return code and the size and
 * reference count in use, so a beta tester's log says which step refused which configuration.
 * bytes is the memory the step asked for, 0 when it asks for none. */
static void log_setup_failure(const char *call, int ret, unsigned int bytes) {
  LOGE("DECODE/SETUP %s FAILED ret=0x%x decoder=%ux%u refs=%d path=%s bytes=%u", call,
       (unsigned int)ret, setup_decoder_w, setup_decoder_h, setup_refs,
       decoder_internal ? "internal" : "public", bytes);
}

/* Frees the library memory a failed Internal init allocated (the same globals
 * video_cleanup_avc_lib releases after a successful setup, which does not run for a failed one). */
static void free_lib_memory(void) {
  if (videodecContext > 0)
    sceCodecEngineFreeMemoryFromUnmapMemBlock(videodecUnmap, videodecContext);
  videodecContext = 0;
  if (videodecUnmap > 0)
    sceCodecEngineCloseUnmapMemBlock(videodecUnmap);
  videodecUnmap = -1;
  if (videodecblock >= 0)
    sceKernelFreeMemBlock(videodecblock);
  videodecblock = -1;
}

/* The Internal init sequence the other homebrew uses: sceVideodecSetConfigInternal(2), decode
 * mode 0x80, sceVideodecQueryMemSizeInternal, codec memory in CDRAM at 1 MB alignment handed to
 * the codec engine, sceVideodecInitLibraryWithUnmapMemInternal. The config and decode mode are
 * process-wide and nothing resets them (see the warning in video_cleanup_avc_lib). Returns 0 or
 * a negative error; on failure nothing stays allocated. */
static int video_setup_avc_lib_internal(SceVideodecCtrl *libCtrl, SceVideodecMemInfo *libMemInfo,
                                        SceVideodecQueryInitInfo *initVideodec) {
  int cfg = sceVideodecSetConfigInternal(SCE_VIDEODEC_TYPE_HW_AVCDEC, 2);
  if (cfg < 0)
    log_setup_failure("sceVideodecSetConfigInternal", cfg, 0);
  int mode = sceAvcdecSetDecodeMode(SCE_VIDEODEC_TYPE_HW_AVCDEC, 0x80);
  if (mode < 0)
    log_setup_failure("sceAvcdecSetDecodeMode", mode, 0);
  /* VitaPlay 0.1.33, Low delay decoder (docs/design/streaming.md 19.4). The mode belongs to the
   * process and stays until it is changed, hence the 0 at the first stream without the option. */
  static bool low_delay_sent = false;
  if (context.config.low_delay_decoder || low_delay_sent) {
    const bool on = context.config.low_delay_decoder;
    const int r = vitaplay_avcdec_set_low_delay(SCE_VIDEODEC_TYPE_HW_AVCDEC,
                                                on ? LOW_DELAY_MODE_SONY : LOW_DELAY_MODE_NONE);
    LOGW("DECODE/SETUP low delay mode %s ret=0x%x", on ? "on" : "off", (unsigned)r);
    low_delay_sent = on && r >= 0;
  }

  libMemInfo->memSize = 0;
  int ret = sceVideodecQueryMemSizeInternal(SCE_VIDEODEC_TYPE_HW_AVCDEC, initVideodec, libMemInfo);
  if (ret >= 0 && (int)libMemInfo->memSize <= 0)
    ret = VIDEODEC_ERROR_INVALID_PARAM;
  if (ret < 0) {
    log_setup_failure("sceVideodecQueryMemSizeInternal", ret, 0);
    return ret;
  }

  SceUInt32 ctx_size = libMemInfo->memSize;
  SceUInt32 block_size = ROUND_UP(ctx_size, 1024 * 1024);
  SceKernelAllocMemBlockOpt opt;
  sceClibMemset(&opt, 0, sizeof(SceKernelAllocMemBlockOpt));
  opt.size = sizeof(SceKernelAllocMemBlockOpt);
  opt.attr = 4;
  opt.alignment = 1024 * 1024;
  void *libMem = NULL;
  videodecblock =
      sceKernelAllocMemBlock("videodec", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, block_size, &opt);
  if (videodecblock < 0) {
    ret = videodecblock;
    videodecblock = -1;
    log_setup_failure("sceKernelAllocMemBlock(videodec)", ret, (unsigned int)block_size);
    return ret;
  }
  ret = sceKernelGetMemBlockBase(videodecblock, &libMem);
  if (ret < 0) {
    log_setup_failure("sceKernelGetMemBlockBase(videodec)", ret, 0);
    free_lib_memory();
    return ret;
  }
  videodecUnmap = sceCodecEngineOpenUnmapMemBlock(libMem, block_size);
  if (videodecUnmap <= 0) {
    ret = videodecUnmap < 0 ? videodecUnmap : -1;
    videodecUnmap = -1;
    log_setup_failure("sceCodecEngineOpenUnmapMemBlock", ret, (unsigned int)block_size);
    free_lib_memory();
    return ret;
  }
  videodecContext = sceCodecEngineAllocMemoryFromUnmapMemBlock(videodecUnmap, ctx_size, 256 * 1024);
  if (videodecContext <= 0) {
    ret = videodecContext < 0 ? videodecContext : -1;
    videodecContext = 0;
    log_setup_failure("sceCodecEngineAllocMemoryFromUnmapMemBlock", ret, (unsigned int)ctx_size);
    free_lib_memory();
    return ret;
  }

  sceClibMemset(libCtrl, 0, sizeof(SceVideodecCtrl));
  libCtrl->vaContext = videodecContext;
  libCtrl->contextSize = ctx_size;
  ret = sceVideodecInitLibraryWithUnmapMemInternal(SCE_VIDEODEC_TYPE_HW_AVCDEC, libCtrl,
                                                   initVideodec);
  if (ret < 0) {
    log_setup_failure("sceVideodecInitLibraryWithUnmapMemInternal", ret, 0);
    free_lib_memory();
    return ret;
  }
  return 0;
}

static int video_setup_avc_lib(int width, int height, SceVideodecCtrl *libCtrl,
                               SceVideodecMemInfo *libMemInfo,
                               SceVideodecQueryInitInfo *initVideodec) {
  void *libMem;
  sceClibMemset(&initVideodec->hwAvc, 0, sizeof(SceVideodecQueryInitInfoHwAvcdec));

  /* The size decides the entry points and the reference count (video_geometry.h). Only 720p and
   * 1080p have their SPS rewritten down to that count; 540p is never touched. */
  const VideoDecoderPlan plan = video_geometry_decoder_plan(width, height);
  /* VitaPlay beta 1, T12: the Internal path at 720p and below too, when Two-Step Decoder is on,
   * unless a step of it was just refused (vita_h264_setup() then sets up the usual decoder). */
  t12_active = !plan.use_internal && context.config.two_step_decoder && !t12_refused_now;
  bool use_internal = plan.use_internal != 0 || t12_active;
  decoder_internal = use_internal;
  sps_rewrite_target_refs = width > (int)VIDEO_GEOMETRY_SCREEN_W ? plan.ref_frames : 0;
  /* Internal output: opaque alpha, as VitaIPTV sets for RGBA. Public path: the zero it always had.
   */
  picture.frame.opt.rgba.alpha = use_internal ? 0xFF : 0;
  if (!t12_active && t12_used_this_run && !plan.use_internal)
    LOGW(
        "DECODE/T12 the Internal settings sent earlier in this run stay set; restart VitaPlay for "
        "a clean comparison with the usual decoder");

  initVideodec->hwAvc.size = sizeof(SceVideodecQueryInitInfoHwAvcdec);
  initVideodec->hwAvc.horizontal = VITA_DECODER_RESOLUTION(width);
  initVideodec->hwAvc.vertical = VITA_DECODER_RESOLUTION(height);
  initVideodec->hwAvc.numOfStreams = 1;
  initVideodec->hwAvc.numOfRefFrames = plan.ref_frames;
  setup_decoder_w = initVideodec->hwAvc.horizontal;
  setup_decoder_h = initVideodec->hwAvc.vertical;
  setup_refs = plan.ref_frames;

  if (use_internal) {
    if (t12_active)
      t12_used_this_run = true; /* the process-wide Internal settings go out in the next call */
    if (video_setup_avc_lib_internal(libCtrl, libMemInfo, initVideodec) < 0) {
      if (!t12_active)
        return VITA_VIDEO_ERROR_INIT_LIB;
      /* T12: the Internal library was refused; nothing stays allocated, take the usual path (the
       * Internal settings already sent stay set, see video_cleanup_avc_lib). */
      LOGW("DECODE/T12 library setup refused: usual decoder instead");
      sceVideodecTermLibrary(SCE_VIDEODEC_TYPE_HW_AVCDEC);
      t12_active = false;
      decoder_internal = false;
      picture.frame.opt.rgba.alpha = 0;
    } else {
      if (t12_active) {
        LOGW("DECODE/T12 two-step decoder (Internal path) at %ux%u refs=%d", setup_decoder_w,
             setup_decoder_h, setup_refs);
      }
      return VITA_VIDEO_INIT_OK;
    }
  }

  int ret = sceVideodecQueryMemSize(SCE_VIDEODEC_TYPE_HW_AVCDEC, initVideodec, libMemInfo);
  if (ret < 0) {
    log_setup_failure("sceVideodecQueryMemSize", ret, 0);
    return VITA_VIDEO_ERROR_INIT_LIB;
  }

  libMemInfo->memSize = ROUND_UP(libMemInfo->memSize, 256 * 1024);

  SceKernelAllocMemBlockOpt opt;
  sceClibMemset(&opt, 0, sizeof(SceKernelAllocMemBlockOpt));
  opt.size = sizeof(SceKernelAllocMemBlockOpt);
  opt.attr = 4;
  opt.alignment = 256 * 1024;

  videodecblock = sceKernelAllocMemBlock("videodec", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                                         libMemInfo->memSize, &opt);
  if (videodecblock < 0) {
    log_setup_failure("sceKernelAllocMemBlock(videodec)", videodecblock,
                      (unsigned int)libMemInfo->memSize);
    return VITA_VIDEO_ERROR_INIT_LIB;
  }

  ret = sceKernelGetMemBlockBase(videodecblock, &libMem);
  if (ret < 0) {
    log_setup_failure("sceKernelGetMemBlockBase(videodec)", ret, 0);
    return VITA_VIDEO_ERROR_INIT_LIB;
  }

  videodecUnmap = sceCodecEngineOpenUnmapMemBlock(libMem, libMemInfo->memSize);
  if (videodecUnmap < 0) {
    log_setup_failure("sceCodecEngineOpenUnmapMemBlock", videodecUnmap,
                      (unsigned int)libMemInfo->memSize);
    return VITA_VIDEO_ERROR_INIT_LIB;
  }

  videodecContext =
      sceCodecEngineAllocMemoryFromUnmapMemBlock(videodecUnmap, libMemInfo->memSize, 256 * 1024);
  if (videodecContext < 0) {
    log_setup_failure("sceCodecEngineAllocMemoryFromUnmapMemBlock", videodecContext,
                      (unsigned int)libMemInfo->memSize);
    return VITA_VIDEO_ERROR_INIT_LIB;
  }

  sceClibMemset(libCtrl, 0, sizeof(SceVideodecCtrl));
  libCtrl->vaContext = videodecContext;
  libCtrl->contextSize = libMemInfo->memSize;

  ret = sceVideodecInitLibraryWithUnmapMem(SCE_VIDEODEC_TYPE_HW_AVCDEC, libCtrl, initVideodec);
  if (ret < 0) {
    log_setup_failure("sceVideodecInitLibraryWithUnmapMem", ret, 0);
    return VITA_VIDEO_ERROR_INIT_LIB;
  }

  return VITA_VIDEO_INIT_OK;
}

static int video_setup_decoder_memblock(const SceVideodecQueryInitInfo *initVideodec) {
  if (decoder_info == NULL) {
    decoder_info = calloc(1, sizeof(SceAvcdecQueryDecoderInfo));
    if (decoder_info == NULL) {
      LOGE("DECODE/SETUP decoder_info calloc FAILED bytes=%u",
           (unsigned int)sizeof(SceAvcdecQueryDecoderInfo));
      return VITA_VIDEO_ERROR_NO_MEM;
    }
  }
  decoder_info->horizontal = initVideodec->hwAvc.horizontal;
  decoder_info->vertical = initVideodec->hwAvc.vertical;
  decoder_info->numOfRefFrames = initVideodec->hwAvc.numOfRefFrames;

  SceAvcdecDecoderInfo decoder_info_out = (SceAvcdecDecoderInfo){0};
  int ret = decoder_internal ? sceAvcdecQueryDecoderMemSizeInternal(SCE_VIDEODEC_TYPE_HW_AVCDEC,
                                                                    decoder_info, &decoder_info_out)
                             : sceAvcdecQueryDecoderMemSize(SCE_VIDEODEC_TYPE_HW_AVCDEC,
                                                            decoder_info, &decoder_info_out);
  if (ret < 0) {
    log_setup_failure("sceAvcdecQueryDecoderMemSize", ret,
                      (unsigned int)decoder_info_out.frameMemSize);
    return VITA_VIDEO_ERROR_QUERY_DEC_MEMSIZE;
  }

  decoder = calloc(1, sizeof(SceAvcdecCtrl));
  if (decoder == NULL) {
    LOGE("DECODE/SETUP decoder calloc FAILED bytes=%u", (unsigned int)sizeof(SceAvcdecCtrl));
    return VITA_VIDEO_ERROR_ALLOC_MEM;
  }

  decoder->frameBuf.size = decoder_info_out.frameMemSize;
  LOGD("allocating size 0x%x\n", decoder_info_out.frameMemSize);
  SceKernelAllocMemBlockOpt opt;
  sceClibMemset(&opt, 0, sizeof(SceKernelAllocMemBlockOpt));
  opt.size = sizeof(SceKernelAllocMemBlockOpt);
  opt.attr = 4;
  opt.alignment = 1024 * 1024;
  decoderblock = sceKernelAllocMemBlock("decoder", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
                                        decoder_info_out.frameMemSize, &opt);
  if (decoderblock < 0) {
    log_setup_failure("sceKernelAllocMemBlock(decoder)", decoderblock,
                      (unsigned int)decoder_info_out.frameMemSize);
    return VITA_VIDEO_ERROR_ALLOC_MEM;
  }

  ret = sceKernelGetMemBlockBase(decoderblock, &decoder->frameBuf.pBuf);
  if (ret < 0) {
    log_setup_failure("sceKernelGetMemBlockBase(decoder)", ret, 0);
    return VITA_VIDEO_ERROR_GET_MEMBASE;
  }

  return VITA_VIDEO_INIT_OK;
}

static int video_setup_decoder_instance(void) {
  LOGD("base: 0x%08x\n", decoder->frameBuf.pBuf);
  int ret = decoder_internal
                ? sceAvcdecCreateDecoderInternal(SCE_VIDEODEC_TYPE_HW_AVCDEC, decoder, decoder_info)
                : sceAvcdecCreateDecoder(SCE_VIDEODEC_TYPE_HW_AVCDEC, decoder, decoder_info);
  if (ret < 0) {
    log_setup_failure("sceAvcdecCreateDecoder", ret, 0);
    return VITA_VIDEO_ERROR_CREATE_DEC;
  }
  return VITA_VIDEO_INIT_OK;
}

/* T12: what video_setup_decoder_memblock() may have allocated before a step failed (the usual
 * cleanup skips it, as the stage was not reached). */
static void t12_free_partial_memblock(void) {
  if (decoderblock >= 0) {
    sceKernelFreeMemBlock(decoderblock);
    decoderblock = -1;
  }
  if (decoder != NULL) {
    free(decoder);
    decoder = NULL;
  }
  if (decoder_info != NULL) {
    free(decoder_info);
    decoder_info = NULL;
  }
}

void vita_h264_cleanup() {
  video_cleanup_decoder();
  video_cleanup_decoder_memblock();
  video_cleanup_avc_lib();
  video_cleanup_framebuffer();

  if (video_status == INIT_GS) {
    // gs_sps_stop();
    video_status--;
  }
}

int vita_h264_setup(int width, int height) {
  int ret = VITA_VIDEO_INIT_OK;
  LOGD("vita video setup\n");
  SceVideodecCtrl libCtrl;
  SceVideodecMemInfo libMemInfo;
  SceVideodecQueryInitInfo initVideodec;

  array_picture.numOfElm = 1;
  array_picture.pPicture = &pictures;
  picture.size = sizeof(picture);
  picture.frame.pixelType = SCE_AVCDEC_PIXELFORMAT_RGBA8888;

  au.dts.lower = 0xFFFFFFFF;
  au.dts.upper = 0xFFFFFFFF;
  au.pts.lower = 0xFFFFFFFF;
  au.pts.upper = 0xFFFFFFFF;

  if (video_status == NOT_INIT) {
    // INIT_GS
    // gs_sps_init(width, height);
    video_status++;
  }

  if (video_status == INIT_GS) {
    ret = video_setup_framebuffer(width, height);
    if (ret != VITA_VIDEO_INIT_OK)
      goto cleanup;
    video_status++;
  }

  t12_refused_now = false;
t12_retry:
  if (video_status == INIT_FRAMEBUFFER) {
    ret = video_setup_avc_lib(width, height, &libCtrl, &libMemInfo, &initVideodec);
    if (ret != VITA_VIDEO_INIT_OK)
      goto cleanup;
    video_status++;
  }

  if (video_status == INIT_AVC_LIB) {
    ret = video_setup_decoder_memblock(&initVideodec);
    if (ret != VITA_VIDEO_INIT_OK && t12_active) {
      /* T12: undo this step's allocations and the Internal library, then the usual decoder. */
      LOGW("DECODE/T12 decoder memory refused (%d): usual decoder instead", ret);
      t12_free_partial_memblock();
      video_cleanup_avc_lib();
      t12_refused_now = true;
      goto t12_retry;
    }
    if (ret != VITA_VIDEO_INIT_OK)
      goto cleanup;
    video_status++;
  }

  if (video_status == INIT_DECODER_MEMBLOCK) {
    ret = video_setup_decoder_instance();
    if (ret != VITA_VIDEO_INIT_OK && t12_active) {
      LOGW("DECODE/T12 decoder creation refused (%d): usual decoder instead", ret);
      video_cleanup_decoder_memblock();
      video_cleanup_avc_lib();
      t12_refused_now = true;
      goto t12_retry;
    }
    if (ret != VITA_VIDEO_INIT_OK)
      goto cleanup;
    video_status++;
  }

  return VITA_VIDEO_INIT_OK;

cleanup:
  vita_h264_cleanup();
  return ret;
}

/* #418 rule: a decode pointed at frame_texture may have partly written it, so a picture from an
 * earlier decode that is still unclaimed there can no longer be trusted. Withdraws it, so the UI
 * keeps showing what it showed until the next good decode, and counts it. Called with `mtx` held
 * on the decode thread. */
static void withdraw_unclaimed_picture(uint32_t frame_seq) {
  if (!frame_ready_for_display)
    return;
  frame_ready_for_display = false;
  decode_ready_dropped_count++;
  if (decode_ready_dropped_logged < DECODE_ANOM_LOG_MAX) {
    decode_ready_dropped_logged++;
    LOGE(
        "DECODE/ANOM ready_dropped count=%u frame=%u%s", decode_ready_dropped_count, frame_seq,
        decode_ready_dropped_logged == DECODE_ANOM_LOG_MAX ? " (suppressing further reports)" : "");
  }
}

/* The int both Internal decode calls share and write. Decode thread only; reset in
 * vita_h264_start. */
static SceInt32 internal_pic_state = 0;
/* Failed Internal decode calls logged this session (the calls can fail at the frame rate, so
 * only the first ones are reported). Decode thread only; reset in vita_h264_start. */
static uint32_t internal_err_logged = 0;
#define INTERNAL_ERR_LOG_MAX 20

/* #473 drain. The Internal decoder can have more than one picture ready after a unit goes in (a
 * burst after a network stall); VitaIPTV measured the same on its HD decoder and takes out every
 * ready picture (src/tsplayer.c drain_internal, up to 4 extra calls per unit). With one picture
 * taken per unit, each unit that left a second picture inside left it there for good: the hold
 * (fed - handed) stepped up in every burst and never came back (hardware log 13291197098, 3 -> 36
 * frames, about 1.2 s at 30 fps). INTERNAL_DRAIN_MAX bounds the extra calls per unit (a call that
 * finds nothing ready is cheap); a burst of about 10 extra pictures is worked off in a few units.
 */
#define INTERNAL_DRAIN_MAX 4u
/* Pictures the last decode_internal() call took out of the decoder (the first plus the drained
 * ones); decode_frame_now() hands it to the PIPE/DECHOLD accounting. Decode thread only. */
static uint32_t internal_pics_out = 0;
/* Extra pictures drained this session and since the last PIPE/INTBACKLOG line. Decode thread only;
 * reset in vita_h264_start. */
static uint32_t internal_drained_total = 0;
static uint32_t internal_drained_since_log = 0;

/* #473 safety net. The backlog is the PIPE/DECHOLD hold (units fed minus pictures out). Steady
 * state at 1080p/30 is 2 to 4 (log 13291197098: held 3-4 on a clean run). If the hold stays above
 * INTERNAL_BACKLOG_RESYNC_HOLD for INTERNAL_BACKLOG_RESYNC_FRAMES units in a row, the drain is not
 * keeping up and a resync (a reconnect that empties the decoder) is requested. 12 is three times
 * the top of the steady range (400 ms at 30 fps); 30 units is about a second, so a burst the
 * drain is still working off never trips it. At most one resync per
 * INTERNAL_BACKLOG_RESYNC_GAP_US, so it can never loop. */
#define INTERNAL_BACKLOG_RESYNC_HOLD 12u
#define INTERNAL_BACKLOG_RESYNC_FRAMES 30u
#define INTERNAL_BACKLOG_RESYNC_GAP_US 10000000ull
/* PIPE/INTBACKLOG is logged when the hold has moved by at least this much since the last line, at
 * most once per INTERNAL_BACKLOG_LOG_GAP_US, so a steady backlog (and the 1-frame flicker around
 * it) is silent. */
#define INTERNAL_BACKLOG_LOG_STEP 2u
#define INTERNAL_BACKLOG_LOG_GAP_US 1000000ull
static uint32_t internal_backlog_logged = 0;
static uint64_t internal_backlog_log_us = 0;
static uint32_t internal_backlog_over_frames = 0;
static uint64_t internal_backlog_resync_us = 0; /* survives sessions on purpose; 0 = never fired */
/* Set by internal_backlog_observe() under `mtx` when a resync is decided; carried out by
 * internal_backlog_resync_if_wanted() once `mtx` is released. Decode thread only. */
static bool internal_resync_wanted = false;

static void log_internal_call_failed(const char *call, int ret, uint32_t frame_seq) {
  if (internal_err_logged >= INTERNAL_ERR_LOG_MAX)
    return;
  internal_err_logged++;
  LOGE("DECODE/INTERNAL %s FAILED ret=0x%x frame=%u%s", call, (unsigned int)ret, frame_seq,
       internal_err_logged == INTERNAL_ERR_LOG_MAX ? " (suppressing further reports)" : "");
}

/* Pulls the ready picture out of the Internal decoder into array_picture (the output pointer is
 * already set by the caller). Follows VitaIPTV tsplayer.c decode_internal: the work-picture array
 * is zeroed and passed along. numOfOutput stays 0 while the decoder has nothing ready yet; the
 * answer comes at once, whatever the last argument says. */
static int internal_get_picture(uint32_t frame_seq) {
  static SceAvcdecPicture work_pic;
  static SceAvcdecPicture *work_pp[1];
  static SceAvcdecArrayPicture work;
  memset(&work_pic, 0, sizeof(work_pic));
  work_pp[0] = &work_pic;
  work.numOfOutput = 0;
  work.numOfElm = 0;
  work.pPicture = work_pp;
  array_picture.numOfOutput = 0;
  int r = sceAvcdecDecodeGetPictureWithWorkPictureInternal(decoder, &array_picture, &work,
                                                           &internal_pic_state);
  if (r < 0)
    log_internal_call_failed("sceAvcdecDecodeGetPictureWithWorkPictureInternal", r, frame_seq);
  return r;
}

/* Takes every ready picture out of the Internal decoder (#473, see INTERNAL_DRAIN_MAX). There is
 * one output texture, so each picture overwrites the one before and only the newest stays; the
 * older ones are dropped, never queued. A call that finds nothing ready ends the loop and leaves
 * the texture and numOfOutput untouched. On success with at least one picture, numOfOutput is 1
 * and picture.info.pts is the newest picture's; internal_pics_out is how many came out. Returns the
 * first failing call's code (the texture may then be partly written; the caller applies the #418
 * rule). */
static int internal_collect(uint32_t frame_seq) {
  internal_pics_out = 0;
  int r = internal_get_picture(frame_seq);
  if (r < 0 || array_picture.numOfOutput != 1)
    return r;
  internal_pics_out = 1;
  SceVideodecTimeStamp newest_pts = picture.info.pts;
  for (uint32_t i = 0; i < INTERNAL_DRAIN_MAX; i++) {
    r = internal_get_picture(frame_seq);
    if (r < 0)
      return r;
    if (array_picture.numOfOutput != 1)
      break;
    internal_pics_out++;
    internal_drained_total++;
    internal_drained_since_log++;
    newest_pts = picture.info.pts;
  }
  array_picture.numOfOutput = 1;
  picture.info.pts = newest_pts;
  return 0;
}

/* T12, one more read while the picture is not there. Under `mtx`: release it, sleep @wait_us so
 * that the UI thread can claim and draw, take it back and set the output pointer again, as the UI
 * may have swapped frame_texture meanwhile. With Faster display the lock is not held. */
static int t12_read_again(uint32_t frame_seq, uint32_t wait_us) {
  t12_polls++;
  if (decode_unlocked) {
    sceKernelDelayThread(wait_us);
    return internal_collect(frame_seq);
  }
  chiaki_mutex_unlock(&mtx);
  sceKernelDelayThread(wait_us);
  chiaki_mutex_lock(&mtx);
  picture.frame.pPicture[0] = vita2d_texture_get_datap(frame_texture);
  return internal_collect(frame_seq);
}

/* The trial is over, or was stopped: the pictures drawn from the last ones may be damaged. */
static void split_end(uint32_t frame_seq) {
  split_over = true;
  internal_resync_wanted = true;
  LOGW(
      "DECODE/SPLIT totals frame=%u split=%u single_slice=%u half_came_alone=%u/%u "
      "refused_first=%u refused_second=%u pictures=%u",
      frame_seq, split_fed, split_single, split_half_came,
      split_fed < SPLIT_HALF_TRIES ? split_fed : SPLIT_HALF_TRIES, split_refused_first,
      split_refused_second, split_pictures);
}

/* Gives the decoder the first part of the picture @a, when the trial is on and the picture can be
 * cut; @rest is then what is left to give. */
static bool split_feed_first(const SceAvcdecAu *a, SceAvcdecAu *rest, uint32_t frame_seq) {
  if (split_over || !t12_active || (!context.config.split_picture && split_fed == 0))
    return false;
  const uint64_t now_us = sceKernelGetProcessTimeWide();
  if (split_fed > 0 &&
      (!context.config.split_picture || now_us - split_began_us > SPLIT_TRIAL_US)) {
    split_end(frame_seq);
    /* The switch goes off by itself: the next game is not another trial. */
    context.config.split_picture = false;
    context.config_persist_pending = true;
    return false;
  }
  uint32_t slices = 0;
  const size_t cut = split_picture_at(a->es.pBuf, a->es.size, &slices);
  if (cut == 0) {
    split_single++;
    return false;
  }
  SceAvcdecAu first = *a;
  first.es.size = (SceUInt32)cut;
  const int r = sceAvcdecDecodeAuInternal(decoder, &first, &internal_pic_state);
  if (r < 0 && (unsigned int)r != AVCDEC_ERROR_INVALID_STREAM) {
    /* Nothing went in: the whole picture goes in as usual. */
    split_refused_first++;
    return false;
  }
  if (split_fed == 0)
    split_began_us = now_us;
  split_fed++;
  bool came = false;
  if (split_fed <= SPLIT_HALF_TRIES) {
    came = t12_read_again(frame_seq, SPLIT_HALF_WAIT_US) >= 0 && array_picture.numOfOutput == 1;
    split_half_came += came ? 1 : 0;
  }
  if (split_fed <= SPLIT_LOG_MAX)
    LOGD("DECODE/SPLIT frame=%u bytes=%u+%u slices=%u first=0x%08x asked_between=%d came=%d",
         frame_seq, (unsigned)cut, (unsigned)(a->es.size - cut), slices, (unsigned)r,
         split_fed <= SPLIT_HALF_TRIES ? 1 : 0, came ? 1 : 0);
  *rest = *a;
  rest->es.pBuf = (void *)((uint8_t *)a->es.pBuf + cut);
  rest->es.size = (SceUInt32)(a->es.size - cut);
  return true;
}

/* The Internal replacement for the single sceAvcdecDecode call: feed the access unit, then take
 * out the ready pictures (internal_collect). ES buffer full: an empty unit lets the decoder hand
 * pictures out, which are taken, then the unit goes in again (VitaIPTV decode_internal; in that
 * case the pictures taken are this call's result and no second collect is made, as there is one
 * output texture). An "invalid stream" answer is counted as fed: it is seen on device for units
 * that decoded fine. */
static int decode_internal(SceAvcdecAu *a, uint32_t frame_seq) {
  bool pulled = false;
  const uint32_t bytes = a->es.size;
  SceAvcdecAu rest;
  const bool split = split_feed_first(a, &rest, frame_seq);
  if (split)
    a = &rest;
  int ra = sceAvcdecDecodeAuInternal(decoder, a, &internal_pic_state);
  if (split && ra < 0) {
    split_refused_second++;
    if (split_fed <= SPLIT_LOG_MAX)
      LOGW("DECODE/SPLIT frame=%u second part refused 0x%08x", frame_seq, (unsigned)ra);
  }
  if ((unsigned int)ra == AVCDEC_ERROR_ES_BUFFER_FULL) {
    SceAvcdecAu empty = *a;
    empty.es.pBuf = NULL;
    empty.es.size = 0;
    int re = sceAvcdecDecodeAuInternal(decoder, &empty, &internal_pic_state);
    if (re < 0 && (unsigned int)re != AVCDEC_ERROR_INVALID_STREAM)
      log_internal_call_failed("sceAvcdecDecodeAuInternal(empty)", re, frame_seq);
    int rg = internal_collect(frame_seq);
    if (rg < 0)
      return rg;
    pulled = true;
    ra = sceAvcdecDecodeAuInternal(decoder, a, &internal_pic_state);
  }
  if (ra < 0 && (unsigned int)ra != AVCDEC_ERROR_INVALID_STREAM) {
    log_internal_call_failed("sceAvcdecDecodeAuInternal", ra, frame_seq);
    return pulled && array_picture.numOfOutput == 1 ? 0 : ra;
  }
  if (pulled)
    return 0;
  int rc = internal_collect(frame_seq);
  if (!t12_active || rc < 0)
    return rc;
  if (array_picture.numOfOutput == 1) {
    t12_at_once++;
    /* VitaPlay 0.1.28, Decoder Catch-up: the picture out at once is the previous frame's while
     * this one is still inside. Only in a quiet moment (no frame waits, no picture unclaimed) and
     * when the decoder echoes the frame numbers. */
    if (!context.config.decoder_catchup || picture.info.pts.upper != 0 ||
        picture.info.pts.lower + 1u != frame_seq || frame_ready_for_display ||
        decode_q_depth_pub > 1)
      return rc;
    const uint64_t at_us = sceKernelGetProcessTimeWide();
    if (at_us < t12_restep_backoff_until_us)
      return rc;
    const SceVideodecTimeStamp behind_pts = picture.info.pts;
    const uint32_t behind_out = internal_pics_out;
    for (;;) {
      const uint64_t waited_us = sceKernelGetProcessTimeWide() - at_us;
      if (waited_us >= T12_POLL_MAX_US || decode_q_depth_pub > 1)
        break;
      int rr = t12_read_again(frame_seq, T12_POLL_US);
      if (rr < 0)
        return rr;
      if (array_picture.numOfOutput == 1) {
        /* This frame's picture replaced the previous one, which is not shown. */
        t12_resteps++;
        internal_pics_out += behind_out;
        if (t12_restep_logged < T12_RESTEP_LOG_MAX) {
          t12_restep_logged++;
          LOGD("DECODE/T12 caught up at frame %u: the picture of %u is skipped, waited %u us",
               frame_seq, behind_pts.lower, (uint32_t)(sceKernelGetProcessTimeWide() - at_us));
        }
        return 0;
      }
    }
    /* Nothing new: the picture read at once is still in the texture and is this call's result. */
    t12_restep_none++;
    t12_restep_backoff_until_us = sceKernelGetProcessTimeWide() + T12_RESTEP_BACKOFF_US;
    array_picture.numOfOutput = 1;
    picture.info.pts = behind_pts;
    internal_pics_out = behind_out;
    return rc;
  }
  /* VitaPlay beta 1, T12 (VitaMoon 1.7.0-beta.3): the picture is usually ready about 11 ms after
   * the feed; read again (t12_read_again()) until it is, up to T12_POLL_MAX_US after the feed,
   * instead of leaving it inside until the next frame. Stop early when T12_QUEUE_STOP frames wait
   * and the decoder holds fewer than T12_MAX_AHEAD, so it never runs far ahead after a freeze.
   * VitaPlay 0.1.37, Foretold decoder time: the first read comes a little before the picture can
   * be there. Not while other frames wait: the rule above must be able to stop early. */
  const uint64_t fed_us = sceKernelGetProcessTimeWide();
  uint32_t wait_us = T12_POLL_US;
  if (context.config.foretold_decode && decode_q_depth_pub <= 1) {
    const uint32_t first_us = decode_foretell_first_us(&foretell, bytes);
    if (first_us > T12_POLL_US && first_us < T12_POLL_MAX_US) {
      wait_us = first_us;
      foretold_waits++;
    }
  }
  for (;;) {
    const uint64_t waited_us = sceKernelGetProcessTimeWide() - fed_us;
    if (waited_us >= T12_POLL_MAX_US) {
      t12_none++;
      break;
    }
    uint32_t queued = decode_q_depth_pub;
    uint32_t waiting = queued > 0 ? queued - 1 : 0;
    if (waiting >= T12_QUEUE_STOP && dechold_current_hold() + 1 < T12_MAX_AHEAD) {
      t12_stopped++;
      break;
    }
    rc = t12_read_again(frame_seq, wait_us);
    wait_us = T12_POLL_US;
    if (rc < 0)
      return rc;
    if (array_picture.numOfOutput == 1) {
      t12_polled++;
      split_pictures += split ? 1 : 0;
      decode_foretell_note(&foretell, bytes, (uint32_t)(sceKernelGetProcessTimeWide() - fed_us));
      break;
    }
  }
  return rc;
}

/* #473, decode thread under `mtx`, after the unit's output is accounted: logs the backlog when it
 * has moved (PIPE/INTBACKLOG) and asks for a resync when it stays far above steady state (see
 * INTERNAL_BACKLOG_RESYNC_HOLD). now_us is the caller's process-time reading. */
static void internal_backlog_observe(uint32_t frame_seq, uint64_t now_us) {
  uint32_t backlog = dechold_current_hold();
  uint32_t moved = backlog > internal_backlog_logged ? backlog - internal_backlog_logged
                                                     : internal_backlog_logged - backlog;
  if (moved >= INTERNAL_BACKLOG_LOG_STEP &&
      now_us - internal_backlog_log_us >= INTERNAL_BACKLOG_LOG_GAP_US) {
    LOGW("PIPE/INTBACKLOG backlog=%u prev=%u drained=%u drained_total=%u frame=%u", backlog,
         internal_backlog_logged, internal_drained_since_log, internal_drained_total, frame_seq);
    internal_backlog_logged = backlog;
    internal_backlog_log_us = now_us;
    internal_drained_since_log = 0;
  }

  internal_backlog_over_frames =
      backlog > INTERNAL_BACKLOG_RESYNC_HOLD ? internal_backlog_over_frames + 1 : 0;
  if (internal_backlog_over_frames < INTERNAL_BACKLOG_RESYNC_FRAMES)
    return;
  internal_backlog_over_frames = 0;
  if (internal_backlog_resync_us != 0 &&
      now_us - internal_backlog_resync_us < INTERNAL_BACKLOG_RESYNC_GAP_US)
    return;
  internal_backlog_resync_us = now_us;
  internal_resync_wanted = true;
  LOGW("PIPE/INTBACKLOG resync backlog=%u threshold=%u frame=%u (requesting)", backlog,
       INTERNAL_BACKLOG_RESYNC_HOLD, frame_seq);
}

/* Carries out the resync internal_backlog_observe() decided on. Called on the decode thread after
 * decode_frame_now() has returned, so `mtx` is not held: the request takes the session's and the
 * stream connection's locks, and no video lock may be held while it does. */
static void internal_backlog_resync_if_wanted(uint32_t frame_seq) {
  if (!internal_resync_wanted)
    return;
  internal_resync_wanted = false;
  LOGW("PIPE/INTBACKLOG resync frame=%u accepted=%d", frame_seq,
       host_request_stream_resync() ? 1 : 0);
}

typedef enum { PULL_NOT_TRIED, PULL_GOT_PICTURE, PULL_NO_PICTURE, PULL_FAILED } PullResult;

/* #413 decoder pull. The hardware decoder gives back at most one picture per sceAvcdecDecode call,
 * so every call that returns none leaves one more picture inside for good. After a normal decode
 * that left the hold above the pull floor, this makes one extra call with an empty access unit
 * (null buffer, size 0, the same timestamps) which feeds nothing and only lets the decoder hand a
 * picture back. This is the form wiliwili uses when the decoder's input buffer is full: the
 * "au.es.pBuf = NULL; au.es.size = 0; sceAvcdecDecode(...)" branch of vita_decode() in
 * https://github.com/xfangfang/wiliwili/blob/master/scripts/psv/ffmpeg/ffmpeg.patch (read at
 * blob/commit b713f72534468b98da9aeb5a3a43b972cf4f6eb2). Not yet measured on hardware.
 *
 * Runs under `mtx` and writes into the same frame_texture the normal decode used. The pull is not a
 * feed and does not count as a no-output decode. Outcomes: a picture (hold drops by one, its
 * read-back number is returned in *readback_seq when it validates), no picture (the texture was
 * not written; the floor rises to the current hold so no pull is retried at this level), or an
 * error (the caller applies the #418 rule and pulling is turned off for the session).
 * The floor decays: when DECHOLD_PULL_FLOOR_DECAY_US has passed since the last floor change it
 * drops by one step toward the session's starting floor and stops there (no probing below it in
 * calm play), so a floor raised by a hiccup does not hold the delay up for the rest of the session.
 * now_us is the caller's process-time reading. */
static PullResult decoder_pull_picture(uint32_t frame_seq, uint64_t now_us, uint32_t *readback_seq,
                                       bool *readback_valid) {
  if (dechold_pull_disabled || dechold_handed_total == 0 || decoder_internal)
    return PULL_NOT_TRIED; /* the Internal decoder is read by decode_internal() */

  if (dechold_pull_floor > dechold_pull_base &&
      now_us - dechold_pull_floor_change_us >= DECHOLD_PULL_FLOOR_DECAY_US) {
    dechold_pull_floor--;
    dechold_pull_floor_change_us = now_us;
    LOGD("PIPE/DECPULL floor=%u base=%u dir=down frame=%u", dechold_pull_floor, dechold_pull_base,
         frame_seq);
  }
  if (dechold_current_hold() <= dechold_pull_floor)
    return PULL_NOT_TRIED;

  SceAvcdecAu pull_au = au;
  pull_au.es.pBuf = NULL;
  pull_au.es.size = 0;
  array_picture.numOfOutput = 0;
  picture.info.pts.upper = DECHOLD_PTS_SENTINEL;
  picture.info.pts.lower = DECHOLD_PTS_SENTINEL;

  uint64_t pull_start_us = sceKernelGetProcessTimeWide();
  int ret = sceAvcdecDecode(decoder, &pull_au, &array_picture);
  uint64_t pull_end_us = sceKernelGetProcessTimeWide();
  uint32_t pull_us = (uint32_t)(pull_end_us - pull_start_us);

  dechold_acc.pull_try++;
  decode_pull_try_total++;
  if (pull_us > dechold_acc.pull_us_max)
    dechold_acc.pull_us_max = pull_us;

  if (ret < 0) {
    dechold_acc.pull_err++;
    decode_pull_err_total++;
    dechold_pull_disabled = true;
    LOGE("PIPE/DECPULL error=0x%08X frame=%u pulling off for this session", (unsigned int)ret,
         frame_seq);
    return PULL_FAILED;
  }

  *readback_valid = dechold_record_output(frame_seq, pull_end_us, array_picture.numOfOutput,
                                          &picture.info.pts, readback_seq);
  if (array_picture.numOfOutput == 1) {
    dechold_acc.pull_got++;
    decode_pull_got_total++;
    return PULL_GOT_PICTURE;
  }

  dechold_pull_floor = dechold_current_hold();
  dechold_pull_floor_change_us = pull_end_us;
  if (!dechold_pull_base_set) {
    dechold_pull_base = dechold_pull_floor;
    dechold_pull_base_set = true;
  }
  LOGD("PIPE/DECPULL floor=%u base=%u dir=up frame=%u", dechold_pull_floor, dechold_pull_base,
       frame_seq);
  return PULL_NO_PICTURE;
}

/* Performs the actual sceAvcdecDecode synchronously. Called only on the
 * dedicated decode thread (GH #188). buf must be a stable DECODE_SLOT_CAPACITY
 * allocation (not the borrowed frame_buf pointer from videoreceiver). */
/* VitaPlay D record: one per decoder call. outputs is -1 when the call failed; pulled is 1 when
 * the #413 pull took an extra picture and -1 when the pull failed. */
static void log_decode_record(uint32_t frame_seq, uint64_t start_us, uint32_t dur_us,
                              uint32_t since_prev_us, int outputs, uint32_t out_seq, int pulled) {
  if (!frame_records_on())
    return;
  char rec[160];
  int n = sceClibSnprintf(rec, sizeof(rec), "D|%u|%ju|%u|%u|%d|%u|%u|%d\n", frame_seq,
                          (uintmax_t)start_us, dur_us, since_prev_us, outputs, out_seq,
                          dechold_current_hold(), pulled);
  if (n > 0)
    vita_log_record(rec, (size_t)n < sizeof(rec) ? (size_t)n : sizeof(rec) - 1);
}

/* VitaPlay beta 1, Smooth: a picture the UI has not claimed yet moves to the FIFO and the decoder
 * writes into a spare texture, so the picture is shown later instead of being overwritten. Under
 * `mtx`, on the thread that takes the pictures out. */
static void queue_unclaimed_picture(void) {
  if (context.config.display_mode != VITA_DISPLAY_MODE_SMOOTH || !frame_ready_for_display ||
      last_good_texture == NULL || spare_n <= 0 || ready_n >= SMOOTH_READY_MAX)
    return;
  ReadyPicture *r = &ready_fifo[ready_n];
  r->tex = frame_texture;
  r->seq = frame_texture_seq;
  r->corrupt = incoming_frame_corrupt;
  r->first_packet_ms = incoming_frame_first_packet_ms;
  r->decode_done_us = incoming_frame_decode_done_us;
  ready_n = ready_n + 1;
  frame_texture = spare_textures[--spare_n];
  frame_ready_for_display = false;
  smooth_queued++;
}

/* The picture now in frame_texture, number `seq`, is ready for the UI thread. Under `mtx`, on the
 * thread that took it out of the decoder. */
static void publish_picture(uint32_t seq, bool corrupt, uint64_t first_packet_ms) {
  record_incoming_frame_sample();
  /* Atomically tie the corruption flag to this decoded frame while we still
   * hold the mutex. This prevents the flag from mismatching the pixels under
   * frame-overwrite scenarios. The last-good promotion (GH #245: an O(1)
   * frame_texture/last_good_texture pointer swap, no copy) happens on the UI
   * thread in vita_video_render_latest_frame() so the decode thread is never
   * stalled by it. */
  incoming_frame_corrupt = corrupt;
  incoming_frame_first_packet_ms = first_packet_of(seq, first_packet_ms);
  // PIPE/DISPLAY: stamp decode-done for the pickup_us span (see field comment above).
  // PIPE/PRESS: the frame number and the same decode-done time are published as one
  // seqlock-guarded pair (see press_pub_lock); the clock is read once, not twice.
  uint64_t decode_done_us = sceKernelGetProcessTimeWide();
  incoming_frame_decode_done_us = decode_done_us;
  press_pub_lock++;
  __sync_synchronize();
  incoming_frame_seq = seq; /* the picture's own number when the decoder echoes it */
  frame_texture_seq = seq;  /* PIPE/PRESENT: the number of the picture now in frame_texture */
  press_pub_decode_done_us = decode_done_us;
  __sync_synchronize();
  press_pub_lock++;
  // D5: Count frames overwritten before display consumed them
  if (frame_ready_for_display)
    context.stream.frame_overwrite_count++;
  frame_ready_for_display = true;
}

static int decode_frame_now(uint8_t *buf, size_t buf_size, bool frame_corrupt,
                            uint64_t frame_first_packet_ms, uint32_t frame_seq) {
  chiaki_mutex_lock(&mtx);
  first_packet_note(frame_seq, frame_first_packet_ms);

  /* The Internal decoder gets the same cap (wiliwili's ffmpeg.patch calls this on a decoder made
   * by sceAvcdecCreateDecoderInternal and feeds nothing larger). An error from it (negative) means
   * no room on the Internal path, so nothing oversized is ever fed. */
  int avail_size = sceAvcdecDecodeAvailableSize(decoder);
  size_t avail_cap = (decoder_internal && avail_size < 0) ? 0 : (size_t)avail_size;
  uint32_t avail_now = avail_size > 0 ? (uint32_t)avail_size : 0;
  if (avail_now < dechold_acc.avail_min)
    dechold_acc.avail_min = avail_now;
  if (buf_size > avail_cap) {
    decode_buf_small_count++;
    if (decode_buf_small_logged < DECODE_ANOM_LOG_MAX) {
      decode_buf_small_logged++;
      LOGE("DECODE/ANOM buf_too_small count=%u frame=%u size=%u avail=%d%s", decode_buf_small_count,
           frame_seq, (unsigned int)buf_size, avail_size,
           decode_buf_small_logged == DECODE_ANOM_LOG_MAX ? " (suppressing further reports)" : "");
    }
    chiaki_mutex_unlock(&mtx);
    return 1;
  }

  int ret = 0;
  au.es.pBuf = buf;
  au.es.size = buf_size;
  /* GH #245 ping-pong: re-read frame_texture and repoint the decoder's output
   * buffer at it on every decode, under `mtx`, immediately before the call that
   * writes into it. frame_texture may have been swapped by the UI thread
   * (promote_decoded_frame_to_last_good(), called from
   * vita_video_render_latest_frame()) since the previous decode -- see that
   * function's comment for the full state machine and why re-reading here
   * (rather than trusting a value cached from a previous call) is required for
   * correctness, and frame_texture's own declaration comment for why this
   * cross-thread read needs no additional synchronization beyond the volatile
   * qualifier already on that pointer. */
  queue_unclaimed_picture();
  picture.frame.pPicture[0] = vita2d_texture_get_datap(frame_texture);
  /* PIPE/DECHOLD: the frame's running number rides through the decoder as the presentation
   * timestamp, and the output timestamp is primed with the sentinel so a decoder that does not
   * write it back cannot leave an old (valid-looking) number behind. dts is unchanged. */
  au.pts.upper = 0;
  au.pts.lower = frame_seq;
  picture.info.pts.upper = DECHOLD_PTS_SENTINEL;
  picture.info.pts.lower = DECHOLD_PTS_SENTINEL;
  /* VitaPlay 0.1.32, Faster display: `mtx` protects the hand-over of a picture, not its decoding.
   * With no unclaimed picture in frame_texture the UI thread neither reads nor swaps it (the claim
   * takes it only when frame_ready_for_display is set, which this thread alone does), so the
   * decoder may write in it with the lock released; everything after the call is done under it as
   * before. When a picture is still unclaimed there (Smooth with its spares used up, or the other
   * modes), or with a single texture, the decode keeps the lock. */
  decode_unlocked =
      context.config.fast_display && !frame_ready_for_display && last_good_texture != NULL;
  if (decode_unlocked) {
    fast_unlocked++;
    chiaki_mutex_unlock(&mtx);
  } else {
    fast_locked++;
  }
  uint64_t decode_start_us = sceKernelGetProcessTimeWide();
  ret = decoder_internal ? decode_internal(&au, frame_seq)
                         : sceAvcdecDecode(decoder, &au, &array_picture);
  uint64_t decode_end_us = sceKernelGetProcessTimeWide();
  if (decode_unlocked)
    chiaki_mutex_lock(&mtx);
  uint32_t decode_elapsed_us = (uint32_t)(decode_end_us - decode_start_us);
  uint32_t since_prev_us =
      decode_prev_start_us != 0 ? (uint32_t)(decode_start_us - decode_prev_start_us) : 0;
  decode_prev_start_us = decode_start_us;
  record_decode_timing_sample(decode_elapsed_us);
  if (context.stream.first_decode_frame_count < 30) {
    context.stream.first_decode_frame_count++;
    LOGD("PIPE/DECODE n=%u us=%u", context.stream.first_decode_frame_count, decode_elapsed_us);
  }
  if (ret < 0) {
    LOGD("sceAvcdecDecode (len=0x%x): 0x%x numOfOutput %d\n", (unsigned int)buf_size, ret,
         array_picture.numOfOutput);
    decode_neg_ret_count++;
    if (decode_neg_ret_logged < DECODE_ANOM_LOG_MAX) {
      decode_neg_ret_logged++;
      LOGE("DECODE/ANOM neg_ret=0x%08X count=%u%s", (unsigned int)ret, decode_neg_ret_count,
           decode_neg_ret_logged == DECODE_ANOM_LOG_MAX ? " (suppressing further reports)" : "");
    }
    withdraw_unclaimed_picture(frame_seq);
    log_decode_record(frame_seq, decode_start_us, decode_elapsed_us, since_prev_us, -1, 0, 0);
    chiaki_mutex_unlock(&mtx);
    return 0;
  }

  /* PIPE/DECHOLD: count what went in and what came out, and match the output picture to the
   * frame number it carries. Must run before the numOfOutput check: a decode that returns no
   * picture is exactly a held frame. */
  uint32_t published_seq = frame_seq;
  uint32_t readback_seq = 0;
  dechold_record_feed(frame_seq, decode_start_us);
  bool have_picture = array_picture.numOfOutput == 1;
  /* The Internal decoder can hand out several pictures per unit (internal_collect); only the
   * newest is in the texture, but all of them left the decoder. */
  uint32_t num_output = decoder_internal ? internal_pics_out : (uint32_t)array_picture.numOfOutput;
  if (dechold_record_output(frame_seq, decode_end_us, num_output, &picture.info.pts, &readback_seq))
    published_seq = readback_seq;
  if (decoder_internal)
    internal_backlog_observe(frame_seq, decode_end_us);

  if (!have_picture) {
    LOGD("numOfOutput %d bufSize 0x%x\n", array_picture.numOfOutput, (unsigned int)buf_size);
    decode_no_output_count++;
    if (decode_no_output_logged < DECODE_ANOM_LOG_MAX) {
      decode_no_output_logged++;
      LOGD("DECODE/ANOM no_output count=%u bufSize=0x%X%s", decode_no_output_count,
           (unsigned int)buf_size,
           decode_no_output_logged == DECODE_ANOM_LOG_MAX ? " (suppressing further reports)" : "");
    }
    if (decode_miss_logged < DECODE_MISS_LOG_MAX) {
      decode_miss_logged++;
      LOGD("PIPE/DECMISS frame=%u since_prev_us=%u dur_us=%u hold=%u", frame_seq, since_prev_us,
           decode_elapsed_us, dechold_current_hold());
    } else {
      decode_miss_suppressed++;
    }
  }

  /* #413 pull: take one extra picture out of the decoder when it holds more than the floor. A
   * pulled picture replaces the one this decode produced (skipping that one on screen is the
   * catch-up). An empty pull wrote nothing, so this decode's own result stands. */
  uint32_t pull_seq = 0;
  bool pull_seq_valid = false;
  PullResult pull = decoder_pull_picture(frame_seq, decode_end_us, &pull_seq, &pull_seq_valid);
  if (pull == PULL_FAILED) {
    /* The texture may be partly written: nothing from this decode can be trusted (#418 rule). */
    withdraw_unclaimed_picture(frame_seq);
    log_decode_record(frame_seq, decode_start_us, decode_elapsed_us, since_prev_us, (int)num_output,
                      0, -1);
    chiaki_mutex_unlock(&mtx);
    return 0;
  }
  if (pull == PULL_GOT_PICTURE) {
    have_picture = true;
    published_seq = pull_seq_valid ? pull_seq : frame_seq;
  }
  log_decode_record(frame_seq, decode_start_us, decode_elapsed_us, since_prev_us, (int)num_output,
                    have_picture ? published_seq : 0, pull == PULL_GOT_PICTURE ? 1 : 0);
  if (!have_picture) {
    chiaki_mutex_unlock(&mtx);
    return 0;
  }
  // Signal the UI thread that a new frame is ready for display.
  // The UI thread owns all vita2d rendering, which decouples the GPU wait
  // from the Takion network receive path and eliminates ~15-20ms of blocking.
  if (active_video_thread) {
    publish_picture(published_seq, frame_corrupt, frame_first_packet_ms);
  } else {
    LOGD("inactive video thread");
  }

  chiaki_mutex_unlock(&mtx);
  return 0;
}

/* ============================================================================
 * The picture thread (VitaPlay 0.1.33, docs/design/streaming.md 19.3)
 *
 * As in Sony's own Remote Play for the Vita: the decode thread only feeds the two-step decoder, and
 * a thread of its own waits for each picture and takes it out the moment it is ready. The decoder
 * is then never left with a picture inside until the next frame comes. Option, off by default, with
 * the two-step decoder only; without it nothing below runs.
 *
 * Who touches what: the ring of frames fed and its two counters are under pt_mtx; the textures, the
 * publication and the PIPE/DECHOLD accounting under `mtx`, as everywhere. Only the picture thread
 * holds both, `mtx` first. The picture is written while `mtx` is free, in frame_texture, which the
 * UI thread neither reads nor swaps while frame_ready_for_display is false (the reasoning of Faster
 * display).
 * ============================================================================ */
#define PT_RING 64u
#define PT_WAIT_US 20000u     /* one wait for a picture; also the longest a stop waits */
#define PT_ROOM_WAIT_MS 25u   /* the decoder is full: longest wait before feeding all the same */
#define PT_GIVE_UP_US 100000u /* no picture this long after the last feed: none will come */
#define PT_FULL_TRIES 20      /* the decoder's input buffer is full: 1 ms each */

typedef struct {
  uint32_t seq;
  bool corrupt;
  uint64_t first_packet_ms;
  uint64_t fed_us;
} FedFrame;

static bool pt_on = false; /* this stream: set before its threads start, cleared once they ended */
static ChiakiThread pt_thread;
static ChiakiMutex pt_mtx;
static ChiakiCond pt_cond; /* a frame was fed, a picture came out, or stop */
static FedFrame pt_ring[PT_RING];
static uint32_t pt_fed = 0, pt_out = 0;
static uint32_t pt_last_seq = 0; /* the newest frame fed */
static uint64_t pt_last_fed_us = 0;
static bool pt_exit = false;
static uint32_t pt_given_up = 0, pt_full_waits = 0, pt_early = 0;

/* Decode thread: one frame into the decoder. */
static void picture_thread_feed(uint8_t *buf, size_t size, bool corrupt, uint64_t first_packet_ms,
                                uint32_t seq) {
  const int avail = sceAvcdecDecodeAvailableSize(decoder);
  if (avail < 0 || size > (size_t)avail) {
    decode_buf_small_count++;
    if (decode_buf_small_logged < DECODE_ANOM_LOG_MAX) {
      decode_buf_small_logged++;
      LOGE("DECODE/ANOM buf_too_small count=%u frame=%u size=%u avail=%d", decode_buf_small_count,
           seq, (unsigned int)size, avail);
    }
    return;
  }
  /* Never more than T12_MAX_AHEAD frames inside: after a freeze the others wait in the ring. */
  chiaki_mutex_lock(&pt_mtx);
  if (!pt_exit && pt_fed - pt_out >= T12_MAX_AHEAD) {
    pt_full_waits++;
    chiaki_cond_timedwait(&pt_cond, &pt_mtx, PT_ROOM_WAIT_MS);
  }
  const uint64_t start_us = sceKernelGetProcessTimeWide();
  pt_ring[seq % PT_RING] = (FedFrame){seq, corrupt, first_packet_ms, start_us};
  pt_last_seq = seq;
  chiaki_mutex_unlock(&pt_mtx);
  decode_prev_start_us = start_us;

  chiaki_mutex_lock(&mtx);
  first_packet_note(seq, first_packet_ms);
  if ((uint32_t)avail < dechold_acc.avail_min)
    dechold_acc.avail_min = (uint32_t)avail;
  chiaki_mutex_unlock(&mtx);

  SceAvcdecAu unit = au;
  unit.es.pBuf = buf;
  unit.es.size = size;
  unit.pts.upper = 0;
  unit.pts.lower = seq;
  SceInt32 state = 0;
  int r = sceAvcdecDecodeAuInternal(decoder, &unit, &state);
  for (int i = 0; (unsigned int)r == AVCDEC_ERROR_ES_BUFFER_FULL && i < PT_FULL_TRIES; i++) {
    sceKernelDelayThread(1000); /* the picture thread is emptying it */
    r = sceAvcdecDecodeAuInternal(decoder, &unit, &state);
  }
  if (r < 0 && (unsigned int)r != AVCDEC_ERROR_INVALID_STREAM) {
    log_internal_call_failed("sceAvcdecDecodeAuInternal", r, seq);
    decode_neg_ret_count++;
    return;
  }
  chiaki_mutex_lock(&mtx);
  dechold_record_feed(seq, start_us);
  chiaki_mutex_unlock(&mtx);
  chiaki_mutex_lock(&pt_mtx);
  pt_fed++;
  pt_last_fed_us = sceKernelGetProcessTimeWide();
  chiaki_cond_signal(&pt_cond);
  chiaki_mutex_unlock(&pt_mtx);
}

/* Asks the decoder for one picture in frame_texture, waiting up to wait_us for it. 1 when it came,
 * 0 when there is none, negative for an error. */
static int picture_thread_read(SceAvcdecPicture *pic, uint32_t wait_us) {
  static SceAvcdecPicture work_pic;
  static SceAvcdecPicture *work_pp[1], *out_pp[1];
  static SceAvcdecArrayPicture work, out;
  memset(&work_pic, 0, sizeof(work_pic));
  work_pp[0] = &work_pic;
  work.numOfOutput = work.numOfElm = 0;
  work.pPicture = work_pp;
  out_pp[0] = pic;
  out.numOfOutput = 0;
  out.numOfElm = 1;
  out.pPicture = out_pp;
  pic->info.pts.upper = pic->info.pts.lower = DECHOLD_PTS_SENTINEL;
  SceInt32 wait = (SceInt32)wait_us;
  const int r = sceAvcdecDecodeGetPictureWithWorkPictureInternal(decoder, &out, &work, &wait);
  if (r < 0)
    return r;
  return out.numOfOutput == 1 ? 1 : 0;
}

/* A picture came out: `mtx` held. */
static void picture_thread_publish(const SceAvcdecPicture *pic) {
  const uint64_t now_us = sceKernelGetProcessTimeWide();
  SceVideodecTimeStamp pts = pic->info.pts;
  uint32_t echoed = 0;
  chiaki_mutex_lock(&pt_mtx);
  const FedFrame newest = pt_ring[pt_last_seq % PT_RING];
  FedFrame f = pt_ring[pts.lower % PT_RING];
  chiaki_mutex_unlock(&pt_mtx);
  dechold_record_output(newest.seq, now_us, 1, &pts, &echoed);
  if (pts.upper != 0 || pts.lower == 0 || f.seq != pts.lower)
    f = newest; /* the decoder did not echo the number: it goes with the newest frame fed */
  const uint32_t took_us = (uint32_t)(now_us - f.fed_us);
  record_decode_timing_sample(took_us);
  log_decode_record(f.seq, f.fed_us, took_us, 0, 1, f.seq, 2);
  internal_backlog_observe(f.seq, now_us);
  if (active_video_thread)
    publish_picture(f.seq, f.corrupt, f.first_packet_ms);
}

static void *picture_thread_func(void *user) {
  (void)user;
#ifdef __PSVITA__
  sceKernelChangeThreadPriority(SCE_KERNEL_THREAD_ID_SELF, VITA_DECODE_THREAD_PRIORITY);
  sceKernelChangeThreadCpuAffinityMask(SCE_KERNEL_THREAD_ID_SELF, SCE_KERNEL_CPU_MASK_USER_1);
#endif
  SceAvcdecPicture pic = picture; /* the sizes and the format set up for the stream */
  for (;;) {
    chiaki_mutex_lock(&pt_mtx);
    while (!pt_exit && pt_fed == pt_out)
      chiaki_cond_wait(&pt_cond, &pt_mtx);
    const bool stop = pt_exit;
    const uint64_t last_fed_us = pt_last_fed_us;
    chiaki_mutex_unlock(&pt_mtx);
    if (stop)
      break;

    chiaki_mutex_lock(&mtx);
    queue_unclaimed_picture();
    /* A picture nobody claimed is still in the only free texture (Smooth is full, or another
     * display mode): it may be replaced, but not while the UI thread takes it. */
    const bool alone = !frame_ready_for_display;
    pic.frame.pPicture[0] = vita2d_texture_get_datap(frame_texture);
    const uint64_t asked_us = sceKernelGetProcessTimeWide();
    int r;
    if (alone) {
      chiaki_mutex_unlock(&mtx);
      r = picture_thread_read(&pic, PT_WAIT_US);
      chiaki_mutex_lock(&mtx);
    } else {
      r = picture_thread_read(&pic, 0);
    }
    if (r == 1)
      picture_thread_publish(&pic);
    else if (r < 0 && !alone)
      withdraw_unclaimed_picture(0); /* #418: it may be partly written over */
    chiaki_mutex_unlock(&mtx);
    internal_backlog_resync_if_wanted(0); /* takes locks of the core */

    const uint64_t now_us = sceKernelGetProcessTimeWide();
    bool given_up = false;
    chiaki_mutex_lock(&pt_mtx);
    if (r == 1) {
      pt_out++;
    } else if (now_us - last_fed_us > PT_GIVE_UP_US && pt_last_fed_us == last_fed_us) {
      given_up = true;
      pt_given_up += pt_fed - pt_out;
      pt_out = pt_fed;
    }
    chiaki_cond_signal(&pt_cond);
    chiaki_mutex_unlock(&pt_mtx);
    if (given_up) { /* nor are they a backlog inside the decoder */
      chiaki_mutex_lock(&mtx);
      dechold_handed_total = dechold_fed_total;
      chiaki_mutex_unlock(&mtx);
    }
    if (r < 0)
      log_internal_call_failed("sceAvcdecDecodeGetPictureWithWorkPictureInternal", r, 0);
    /* An answer without a picture that came at once must not turn into a loop. */
    if (r != 1 && now_us - asked_us < T12_POLL_US) {
      pt_early++;
      sceKernelDelayThread(T12_POLL_US);
    }
  }
  return NULL;
}

static void picture_thread_start(void) {
  pt_on = false;
  if (!t12_active || !context.config.picture_thread || last_good_texture == NULL)
    return;
  pt_fed = pt_out = 0;
  pt_last_fed_us = 0;
  pt_exit = false;
  pt_given_up = pt_full_waits = pt_early = 0;
  memset(pt_ring, 0, sizeof(pt_ring));
  chiaki_mutex_init(&pt_mtx, false);
  chiaki_cond_init(&pt_cond, &pt_mtx);
  if (chiaki_thread_create(&pt_thread, picture_thread_func, NULL) != CHIAKI_ERR_SUCCESS) {
    LOGE("DECODE/PICTURE_THREAD could not start: the usual reading instead");
    chiaki_cond_fini(&pt_cond);
    chiaki_mutex_fini(&pt_mtx);
    return;
  }
  chiaki_thread_set_name(&pt_thread, "VitaPicture");
  pt_on = true;
  LOGW("DECODE/PICTURE_THREAD on");
}

/* After the decode thread has ended, before the decoder is freed. */
static void picture_thread_stop(void) {
  if (!pt_on)
    return;
  chiaki_mutex_lock(&pt_mtx);
  pt_exit = true;
  chiaki_cond_signal(&pt_cond);
  chiaki_mutex_unlock(&pt_mtx);
  chiaki_thread_join(&pt_thread, NULL);
  chiaki_cond_fini(&pt_cond);
  chiaki_mutex_fini(&pt_mtx);
  pt_on = false;
  LOGD("DECODE/PICTURE_THREAD totals fed=%u out=%u given_up=%u full_waits=%u early=%u", pt_fed,
       pt_out, pt_given_up, pt_full_waits, pt_early);
}

/* PIPE/PRESS, recv thread, once per accepted frame: feeds the detector and, when this frame is
 * the jump for a waiting press, arms it for the UI thread. Returns the frame's sequence number.
 * Takes one clock read (the "assembled" point: the frame has just been handed to us) and no
 * lock: the press stamp is read lock-free from the feedback sender (seqlock), and the armed jump
 * goes out through the press_jump_ring hand-off. */
static uint32_t press_meter_observe_frame(size_t buf_size, bool frame_corrupt,
                                          uint64_t frame_first_packet_ms) {
  uint64_t arrive_us = sceKernelGetProcessTimeWide();
  uint32_t frame_seq = ++press_frame_seq;

  if (context.stream.session_init) {
    uint32_t press_count;
    uint64_t press_us;
    if (chiaki_feedback_sender_read_press_stamp(
            &context.stream.session.stream_connection.feedback_sender, &press_count, &press_us))
      press_meter_on_press(&press_meter, press_count, press_us);
  }

  /* frame_first_packet_ms is the lib's millisecond clock, i.e. this process-time clock cut to
   * whole milliseconds (see the clock-domain comment in vita_video_render_latest_frame()), so
   * the first-packet point is only known to 1 ms (it reads up to 999 us early). */
  PressJump jump;
  if (press_meter_on_frame(&press_meter, (uint32_t)buf_size, frame_corrupt,
                           frame_first_packet_ms * 1000ULL, arrive_us, &jump)) {
    uint32_t head = press_jump_head;
    uint32_t tail = press_jump_tail;
    __sync_synchronize(); /* the slot is written only after the tail has been read */
    if (head - tail >= PRESS_JUMP_RING_DEPTH) {
      press_lost_total++; /* the UI thread is far behind; this jump gets no sample */
    } else {
      press_jump_ring[head % PRESS_JUMP_RING_DEPTH] = jump;
      press_jump_ring_frame_seq[head % PRESS_JUMP_RING_DEPTH] = frame_seq;
      __sync_synchronize();
      press_jump_head = head + 1;
    }
  }
  return frame_seq;
}

/* When the decoder holds fewer reference frames than the stream's SPS declares (720p and 1080p
 * only; sps_rewrite_target_refs is 0 for 540p), rewrites the SPS at the start of buf so the
 * hardware decoder does not hold its output waiting for references it cannot keep. Receive
 * thread, no allocation. On a rewrite, pre[0..*pre_len) replaces the first *consumed bytes of buf
 * (start code + SPS NAL) and the caller copies the rest unchanged. Returns false when the buffer
 * is to be used as it is. */
static bool rewrite_sps_for_decoder(const uint8_t *buf, size_t size, uint8_t *pre, size_t *pre_len,
                                    size_t *consumed) {
  const int target_refs = sps_rewrite_target_refs;
  if (target_refs <= 0)
    return false;
  size_t off, len;
  if (!sps_probe_locate(buf, size, &off, &len))
    return false;
  uint8_t out[SPS_REWRITE_MAX_OUT];
  uint32_t out_len = 0;
  SpsRewriteInfo info;
  SpsRewriteStatus st = sps_rewrite_max_refs(buf + off, (uint32_t)len, (uint32_t)target_refs, out,
                                             sizeof(out), &out_len, &info);
  if (st == SPS_REWRITE_NOT_NEEDED)
    return false;
  if (st != SPS_REWRITE_DONE) {
    LOGW("DECODE/SPS rewrite refused status=%s", sps_rewrite_status_name(st));
    return false;
  }
  if (size - len + out_len > DECODE_SLOT_CAPACITY - DECODE_SLOT_PAD)
    return false;
  memcpy(pre, buf, off); /* the original start code */
  memcpy(pre + off, out, out_len);
  *pre_len = off + out_len;
  *consumed = off + len;
  if (!sps_rewrite_logged) {
    sps_rewrite_logged = true;
    LOGW("DECODE/SPS rewritten refs %u->%u dfb %d->%d len %u->%u", info.refs_old, info.refs_new,
         info.dfb_old == UINT32_MAX ? -1 : (int)info.dfb_old,
         info.dfb_new == UINT32_MAX ? -1 : (int)info.dfb_new, info.len_old, info.len_new);
  }
  return true;
}

int vita_h264_decode_frame(uint8_t *buf, size_t buf_size, bool frame_corrupt,
                           uint64_t frame_first_packet_ms, int frame_qp, int frame_deblock) {
  /* Early validation — reject garbage before touching the queue. */
  if (buf == NULL || buf_size == 0) {
    LOGD("VIDEO: Invalid frame (NULL or zero size), skipping");
    return 1;
  }
  if (buf_size < 5) {
    LOGD("VIDEO: Frame too small (%zu bytes), possibly corrupted, skipping", buf_size);
    return 1;
  }
  /* Guard against oversized frames that would overflow the slot (should never
   * occur at 540p, but defensive). Reserve DECODE_SLOT_PAD bytes for sceAvcdecDecode. */
  if (buf_size > DECODE_SLOT_CAPACITY - DECODE_SLOT_PAD) {
    LOGD("VIDEO: Frame too large for slot (%zu > %d), dropping", buf_size,
         DECODE_SLOT_CAPACITY - DECODE_SLOT_PAD);
    decode_queue_drops++;
    /* The frames after it refer to it: wait for a key frame (VitaPlay). */
    decode_resync_pending = true;
    return 0;
  }

  /* PIPE/SPS (#413): read-only look at whether this buffer begins with an SPS (a few byte
   * compares; one bounded copy or compare only when it does). buf is not modified and the
   * decoder is fed exactly as before. Parsing and printing happen on the UI thread. */
  sps_probe_observe(buf, buf_size);

  /* Prefix replaces the SPS at the buffer start when the decoder holds fewer references. */
  uint8_t sps_pre[4 + SPS_REWRITE_MAX_OUT];
  size_t sps_pre_len = 0;
  size_t sps_consumed = 0;
  bool sps_rewritten = rewrite_sps_for_decoder(buf, buf_size, sps_pre, &sps_pre_len, &sps_consumed);

  uint32_t frame_seq = press_meter_observe_frame(buf_size, frame_corrupt, frame_first_packet_ms);
  repeat_note(frame_seq, (uint32_t)buf_size);

  size_t final_size = sps_rewritten ? sps_pre_len + (buf_size - sps_consumed) : buf_size;
  if (final_size > DECODE_SLOT_CAPACITY - DECODE_SLOT_PAD) {
    decode_queue_drops++;
    return 0;
  }

  /* After an overflow, nothing is queued until a frame the decoder can start from arrives: the
   * frames in between refer to the one dropped. The console is asked for a key frame, at most
   * every DECODE_RESYNC_IDR_GAP_US. */
  if (decode_resync_pending) {
    if (!h264_frame_is_key(buf, buf_size)) {
      decode_resync_frames++;
      decode_queue_drops++;
      uint64_t now_us = sceKernelGetProcessTimeWide();
      if (now_us - decode_resync_idr_us >= DECODE_RESYNC_IDR_GAP_US) {
        decode_resync_idr_us = now_us;
        chiaki_stream_connection_request_idr(&context.stream.session.stream_connection);
      }
      return 0;
    }
    LOGD("VIDEO: decode queue resynchronised on a key frame after %u dropped frame(s)",
         decode_resync_frames);
    decode_resync_pending = false;
    decode_resync_frames = 0;
  }

  chiaki_mutex_lock(&decode_q_mtx);

  /* Backpressure: if the queue is full, wait briefly for the decode thread to free room. Bounding
   * the wait (<< one frame interval) prevents a stalled decoder from wedging the recv thread.
   *
   * VitaPlay R record: when the frame reached the queue, how long the receive thread waited for
   * room and whether it had to be dropped (the overflow path, last field). */
  uint64_t r_arrive_us = sceKernelGetProcessTimeWide();
  uint32_t r_wait_us = 0;
  uint32_t need = (uint32_t)final_size + DECODE_SLOT_PAD;
  if (!decode_ring_has_room(&decode_ring, need)) {
    chiaki_cond_timedwait(&decode_q_cond, &decode_q_mtx, 10);
    r_wait_us = (uint32_t)(sceKernelGetProcessTimeWide() - r_arrive_us);
  }

  DecodeRingEntry meta = {0};
  meta.corrupt = frame_corrupt;
  meta.first_packet_ms = frame_first_packet_ms;
  meta.seq = frame_seq;
  uint8_t *dst = decode_ring_push(&decode_ring, (uint32_t)final_size, DECODE_SLOT_PAD, &meta);
  if (!dst) {
    /* Still full: drop this frame and resynchronise on the next key frame (VitaRPS5 4.2.2 moved
     * the head here instead, past the frame being decoded, and skipped one more frame later). */
    uint32_t queued_now = decode_ring_count(&decode_ring);
    chiaki_mutex_unlock(&decode_q_mtx);
    decode_overflows++;
    decode_queue_drops++;
    decode_resync_pending = true;
    decode_resync_frames = 1;
    decode_resync_idr_us = sceKernelGetProcessTimeWide();
    chiaki_stream_connection_request_idr(&context.stream.session.stream_connection);
    LOGD(
        "VIDEO: decode queue full (%u frames, %u bytes), dropped frame %u, waiting for a key "
        "frame (overflows=%u)",
        queued_now, (unsigned)need, frame_seq, decode_overflows);
    if (frame_records_on()) {
      char rec[160];
      int n = sceClibSnprintf(rec, sizeof(rec), "R|%u|%ju|%ju|%u|%d|%u|%u|%d|%d|%d\n", frame_seq,
                              (uintmax_t)r_arrive_us, (uintmax_t)(frame_first_packet_ms * 1000ULL),
                              (unsigned)buf_size, frame_corrupt ? 1 : 0, queued_now, r_wait_us, 1,
                              frame_qp, frame_deblock);
      if (n > 0)
        vita_log_record(rec, (size_t)n < sizeof(rec) ? (size_t)n : sizeof(rec) - 1);
    }
    return 0;
  }

  /* Copy the bitstream into the queue. buf points into frame_buf (the frame-processor's single
   * reused allocation). After this callback returns, frame_buf is overwritten or freed, so we MUST
   * copy here. frame_corrupt was captured above: frames_lost is reset in videoreceiver.c right
   * after the callback returns. The zero pad follows the bitstream. */
  if (sps_rewritten) {
    sceClibMemcpy(dst, sps_pre, sps_pre_len);
    sceClibMemcpy(dst + sps_pre_len, buf + sps_consumed, buf_size - sps_consumed);
  } else {
    sceClibMemcpy(dst, buf, buf_size);
  }
  sceClibMemset(dst + final_size, 0, DECODE_SLOT_PAD);
  /* Latency investigation (item 2): depth just changed (increased). */
  uint32_t r_queued = decode_ring_count(&decode_ring);
  record_decode_queue_depth_locked(r_queued, sceKernelGetProcessTimeWide());

  chiaki_cond_signal(&decode_q_cond);
  chiaki_mutex_unlock(&decode_q_mtx);

  if (frame_records_on()) {
    char rec[160];
    int n = sceClibSnprintf(rec, sizeof(rec), "R|%u|%ju|%ju|%u|%d|%u|%u|%d|%d|%d\n", frame_seq,
                            (uintmax_t)r_arrive_us, (uintmax_t)(frame_first_packet_ms * 1000ULL),
                            (unsigned)buf_size, frame_corrupt ? 1 : 0, r_queued, r_wait_us, 0,
                            frame_qp, frame_deblock);
    if (n > 0)
      vita_log_record(rec, (size_t)n < sizeof(rec) ? (size_t)n : sizeof(rec) - 1);
  }
  return 0;
}

static void draw_streaming(vita2d_texture *tex) {
  // ui is still rendering in the background, clear the screen first
  vita2d_draw_rectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, RGBA8(0, 0, 0, 255));

  float src_w = (float)image_scaling.source_width;
  float src_h = (float)image_scaling.source_height;
  if (src_w <= 0.0f || src_h <= 0.0f) {
    static uint64_t last_invalid_source_log_us = 0;
    uint64_t now_us = sceKernelGetProcessTimeWide();
    if (last_invalid_source_log_us == 0 || (now_us - last_invalid_source_log_us) >= 1000000ULL) {
      LOGD("draw_streaming skipped invalid source dimensions (w=%.1f h=%.1f)", src_w, src_h);
      last_invalid_source_log_us = now_us;
    }
    return;
  }

  if (context.config.stretch_video) {
    // Fill Screen: scale active decoded source region to full display
    float scale_x = (float)SCREEN_WIDTH / src_w;
    float scale_y = (float)SCREEN_HEIGHT / src_h;
    vita2d_draw_texture_part_scale(tex, 0.0f, 0.0f, 0.0f, 0.0f, src_w, src_h, scale_x, scale_y);
  } else {
    // Aspect-preserving: draw active source region centered with computed scale
    float scale_x = image_scaling.region_x2 / src_w;
    float scale_y = image_scaling.region_y2 / src_h;
    /* The direct display cannot centre the picture (540 rows in 544): drawn or not, it then starts
     * at the top, so that it does not move between the two. */
    const float origin_y = direct_wanted() ? 0.0f : image_scaling.origin_y;
    vita2d_draw_texture_part_scale(tex, image_scaling.origin_x, origin_y, 0.0f, 0.0f, src_w, src_h,
                                   scale_x, scale_y);
  }
}

/* PIPE/DISPLAY: record one stage-span sample (microseconds) into a display-pipeline ring,
 * overwrite-oldest on wrap. Same idiom as the PIPE/LATENCY ring below (see its comment at the
 * `latency_window_samples_ms` write site) -- dropping the newest sample instead would hide
 * exactly the late-window stall this instrumentation exists to catch. Factored into one helper
 * (rather than four inlined copies) since vita_video_render_latest_frame() below writes to four
 * structurally-identical rings per call. UI-thread-only caller, so no locking is needed -- see
 * the PIPE/DISPLAY field comment in stream_state.h. */
static void record_display_stage_sample(uint32_t *samples, uint32_t *sample_count,
                                        uint32_t *write_idx, uint32_t *dropped_count,
                                        uint64_t elapsed_us) {
  uint32_t clamped_us = (uint32_t)(elapsed_us > UINT32_MAX ? UINT32_MAX : elapsed_us);
  uint32_t idx = *write_idx;
  samples[idx] = clamped_us;
  *write_idx = (idx + 1) % LATENCY_WINDOW_SAMPLE_CAP;
  if (*sample_count < LATENCY_WINDOW_SAMPLE_CAP) {
    (*sample_count)++;
  } else {
    (*dropped_count)++;
  }
}

/* VitaPlay, "Measure delay" (press_measure.h, streaming.md 13.2). UI thread only, except
 * press_measure_requests, which only the input thread bumps. A test belongs to one session
 * generation: a reconnect ends it. */
static PressMeasure press_measure;
static volatile uint32_t press_measure_requests = 0;
static uint32_t press_measure_requests_seen = 0;
static uint32_t press_measure_gen = 0;

void vita_video_press_measure_request(void) {
  press_measure_requests++;
}

bool vita_video_press_measure_running(void) {
  return press_measure.state == PRESS_MEASURE_RUNNING;
}

/* The last result, kept until the app closes: Tests, in the stream menu, says it again. */
static uint32_t press_last_total_ms = 0;
static char press_last_line[80] = "";

uint32_t vita_video_press_measure_last(const char **line) {
  *line = press_last_line;
  return press_last_total_ms;
}

/* The test's result in the log: a MEASURE/PRESS line and an H record, once, when it ends. */
static void press_measure_report(void) {
  const PressMeasure *pm = &press_measure;
  const bool done = pm->state == PRESS_MEASURE_DONE;
  const uint32_t secs = (uint32_t)((pm->end_us - pm->start_us) / 1000000ULL);
  const uint32_t rtt_ms = (context.stream.net_rtt_us + 500u) / 1000u;
  if (done) {
    press_last_total_ms = pm->total_ms;
    press_measure_line(pm, rtt_ms, press_last_line, sizeof(press_last_line));
  }
  if (done)
    LOGD(
        "MEASURE/PRESS done n=%u rejected=%u total_ms=%u ps5_net_ms=%u vita_ms=%u min_ms=%u "
        "max_ms=%u rtt_ms=%u secs=%u",
        pm->n, pm->rejected, pm->total_ms, pm->first_ms, pm->vita_ms, pm->min_ms, pm->max_ms,
        rtt_ms, secs);
  else
    LOGD("MEASURE/PRESS failed n=%u rejected=%u secs=%u", pm->n, pm->rejected, secs);
  char rec[320];
  int n = sceClibSnprintf(
      rec, sizeof(rec),
      "H|%ju|kind=press_measure|result=%s|n=%u|rejected=%u|total_ms=%u|ps5_net_ms=%u|vita_ms=%u|"
      "min_ms=%u|max_ms=%u|rtt_ms=%u|secs=%u|receive_ms=%u|decode_ms=%u|wait_ms=%u\n",
      (uintmax_t)pm->end_us, done ? "done" : "failed", pm->n, pm->rejected, pm->total_ms,
      pm->first_ms, pm->vita_ms, pm->min_ms, pm->max_ms, rtt_ms, secs, pm->receive_ms,
      pm->decode_ms, pm->wait_ms);
  if (n > 0)
    vita_log_record(rec, (size_t)n < sizeof(rec) ? (size_t)n : sizeof(rec) - 1);
}

const PressMeasure *vita_video_press_measure_update(uint64_t now_us) {
  if (press_measure.state != PRESS_MEASURE_IDLE &&
      press_measure_gen != context.stream.session_generation) {
    LOGD("MEASURE/PRESS ended by a reconnect n=%u", press_measure.n);
    press_measure_reset(&press_measure);
  }
  uint32_t requests = press_measure_requests;
  if (requests != press_measure_requests_seen) {
    press_measure_requests_seen = requests;
    if (press_measure.state == PRESS_MEASURE_RUNNING) {
      LOGD("MEASURE/PRESS stopped by the player n=%u rejected=%u", press_measure.n,
           press_measure.rejected);
      press_measure_reset(&press_measure);
    } else {
      press_measure_start(&press_measure, now_us);
      press_measure_gen = context.stream.session_generation;
      LOGD("MEASURE/PRESS start target=%u timeout_s=%u", PRESS_MEASURE_TARGET,
           (unsigned)(PRESS_MEASURE_TIMEOUT_US / 1000000ULL));
    }
  }
  const bool was_running = press_measure.state == PRESS_MEASURE_RUNNING;
  if (press_measure_tick(&press_measure, now_us) && was_running)
    press_measure_report();
  return &press_measure;
}

/* PIPE/PRESS, UI thread: folds one finished sample into the current window
 * (context.stream.press_acc; host_metrics.c reduces and clears it, same thread). */
static void press_window_record(const PressSample *sample) {
  PressWindow *w = &context.stream.press_acc;
  if (w->samples - w->sample_overflow < PRESS_WINDOW_SAMPLE_CAP)
    w->list[w->samples - w->sample_overflow] = *sample;
  else
    w->sample_overflow++;
  w->samples++;
  if (!sample->order_ok)
    w->order_err++;
  if (sample->waiting > 1)
    w->ambiguous++;
  context.stream.press_total_samples++;
  if (press_measure.state == PRESS_MEASURE_RUNNING &&
      press_measure_add(&press_measure, sample, sceKernelGetProcessTimeWide()))
    press_measure_report();
}

void vita_video_press_meter_totals(PressCounters *counters) {
  press_meter_counters(&press_meter, counters);
  counters->lost = press_lost_total;
}

/* PIPE/PRESENT accounting. UI thread only: written in vita_video_render_latest_frame() and read
 * and reset by vita_video_present_take(), both on the UI thread, so no lock. present_prev_seq and
 * present_last_swap_us carry across windows (0 = none yet) and are cleared with the stream. */
#define PRESENT_GAP_EDGE_1_US 12000u
#define PRESENT_GAP_EDGE_2_US 21000u
#define PRESENT_GAP_EDGE_3_US 29000u
#define PRESENT_GAP_EDGE_4_US 38000u
#define PRESENT_GAP_EDGE_5_US 55000u
static PresentWindow present_window;
static uint32_t present_prev_seq = 0;
static uint64_t present_last_swap_us = 0;

static void present_reset_session(void) {
  memset(&present_window, 0, sizeof(present_window));
  present_prev_seq = 0;
  present_last_swap_us = 0;
  frame_texture_seq = 0;
  last_good_texture_seq = 0;
}

void vita_video_present_take(PresentWindow *out) {
  *out = present_window;
  memset(&present_window, 0, sizeof(present_window));
}

/* One swap just finished at swap_us and presented a picture numbered seq (0 = unknown) as a
 * freshly decoded one (`fresh`) or as a repeat of an older one. */
static void present_record_swap(uint32_t seq, bool fresh, uint64_t swap_us) {
  PresentWindow *w = &present_window;
  if (fresh)
    w->shown++;
  if (present_last_swap_us != 0 && swap_us >= present_last_swap_us) {
    uint64_t gap_us = swap_us - present_last_swap_us;
    uint32_t gap = gap_us > UINT32_MAX ? UINT32_MAX : (uint32_t)gap_us;
    int bucket = gap < PRESENT_GAP_EDGE_1_US   ? 0
                 : gap < PRESENT_GAP_EDGE_2_US ? 1
                 : gap < PRESENT_GAP_EDGE_3_US ? 2
                 : gap < PRESENT_GAP_EDGE_4_US ? 3
                 : gap < PRESENT_GAP_EDGE_5_US ? 4
                                               : 5;
    w->gaps[bucket]++;
    if (gap > w->gap_max_us)
      w->gap_max_us = gap;
  }
  present_last_swap_us = swap_us;
  if (seq == 0)
    return;
  if (present_prev_seq != 0) {
    int32_t step = (int32_t)(seq - present_prev_seq);
    if (step < 0) {
      w->back++;
      if ((uint32_t)-step > w->back_max)
        w->back_max = (uint32_t)-step;
    } else if (step == 0) {
      w->same++;
    } else {
      w->skip_frames += (uint32_t)step - 1;
    }
  }
  present_prev_seq = seq;
}

/* Direct display: gives the decoder's picture to the screen, from its next refresh on. False when
 * the screen refuses it: it is then drawn as usual. */
static bool direct_show(vita2d_texture *tex) {
  uint32_t *px = vita2d_texture_get_datap(tex);
  /* What the decoder adds under the picture (540 rows in 544) is not part of it. */
  const uint32_t rows = image_scaling.source_height;
  if (rows < SCREEN_HEIGHT)
    sceClibMemset(px + (size_t)rows * DIRECT_ROW_PX, 0,
                  (size_t)(SCREEN_HEIGHT - rows) * DIRECT_ROW_PX * 4);
  direct_panels_blit(px);
  __sync_synchronize(); /* the pixels leave the processor before the screen reads them */
  SceDisplayFrameBuf fb;
  sceClibMemset(&fb, 0, sizeof(fb));
  fb.size = sizeof(fb);
  fb.base = px;
  fb.pitch = DIRECT_ROW_PX;
  fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
  fb.width = SCREEN_WIDTH;
  fb.height = SCREEN_HEIGHT;
  const int r = sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
  if (r < 0) {
    direct_refused = true;
    LOGE("DISPLAY/DIRECT refused 0x%08x: pictures are drawn as usual", (unsigned)r);
    return false;
  }
  scan_is_texture = true;
  direct_shown_total++;
  return true;
}

/* The oldest picture that waits in the Smooth FIFO is not shown: under `mtx`, with ready_n > 0. */
static void drop_oldest_waiting(void) {
  spare_textures[spare_n++] = ready_fifo[0].tex;
  for (int i = 1; i < ready_n; i++)
    ready_fifo[i - 1] = ready_fifo[i];
  ready_n = ready_n - 1;
  smooth_skipped++;
}

bool vita_video_render_latest_frame(void) {
  /* #418: mark entry before any early return; cleared before every return below.
   * vita_h264_stop() waits for this flag to clear before it destroys `mtx`. The full barrier
   * orders this store before the read of active_video_thread, and vita_h264_stop() does the
   * same in the other order, so one of the two sides always sees the other. */
  ui_render_in_progress = true;
  __sync_synchronize();
  present_window.passes++;
  /* Teardown gate: once vita_h264_stop() has cleared active_video_thread, this function never
   * reaches the claim's lock below. is_streaming = false is not enough, it only takes effect on
   * the UI loop's next iteration. */
  if (!active_video_thread) {
    ui_render_in_progress = false;
    return false;
  }
  /* VitaPlay beta 1: the display mode is read once per pass (it can change from the menu). */
  const int display_mode = context.config.display_mode;
  if (!frame_ready_for_display && ready_n == 0) {
    present_window.misses++;
    smooth_backlog_passes = smooth_repeat_passes = 0;
    ui_render_in_progress = false;
    return false;
  }
  /* Lowest Latency draws a picture as soon as it is decoded, but at most twice per screen refresh:
   * a third swap in the same refresh would only replace one that is never seen. */
  if (display_mode == VITA_DISPLAY_MODE_LOWEST) {
    uint32_t vc = (uint32_t)sceDisplayGetVcount();
    if (vc != lowest_vcount) {
      lowest_vcount = vc;
      lowest_draws = 0;
    }
    if (lowest_draws >= 2) {
      present_window.misses++;
      ui_render_in_progress = false;
      return false;
    }
  }

  /* PIPE/DISPLAY: the render-entry clock read, taken before the claim lock below so the
   * `snapshot` stage (render_entry_us to after_snapshot_us) includes any wait for `mtx`. */
  uint64_t render_entry_us = sceKernelGetProcessTimeWide();

  /* THE CLAIM: one critical section under `mtx` takes the next decoded frame. Clearing
   * frame_ready_for_display, reading everything the decode thread publishes per picture (the
   * corrupt flag, the two stamps, the picture number, the PIPE/PRESS pair) and the
   * frame_texture/last_good_texture swap all happen while `mtx` is held. decode_frame_now()
   * holds `mtx` across the whole decode and publish (Faster display: when it starts and when it
   * publishes), so it can never complete a frame between
   * any two of these steps: the facts read here belong to exactly the picture the swap hands to
   * the draw, the flag cannot be left set for a picture that was already taken, and an
   * overwritten picture is counted (frame_overwrite_count). The two unlocked early returns above
   * stay lock-free (a miss takes no lock); after the lock is taken the flag can only be false if
   * vita_h264_stop() cleared it, or if decode_frame_now() cleared it after a failed decode that
   * may have written the unclaimed picture's texture (#418); both are treated as a miss. Nothing
   * in here blocks, logs, allocates or reads a clock, and `mtx` is taken once and released once
   * per pass. */
  chiaki_mutex_lock(&mtx);
  /* VitaPlay beta 1: a picture can also wait in the Smooth FIFO. In Smooth the oldest is shown
   * first. In the other modes (after a switch away from Smooth) the FIFO is old: its newest picture
   * is kept only when nothing newer waits in frame_texture, the rest go back to the spares. */
  bool from_fifo = false;
  ReadyPicture fifo_pic = {0};
  vita2d_texture *fifo_release_after_draw = NULL;
  if (scan_release != NULL && scan_release_due != 0 &&
      vblank_unwrap((uint32_t)sceDisplayGetVcount()) >= scan_release_due) {
    spare_textures[spare_n++] = scan_release; /* another picture has replaced it on screen */
    scan_release = NULL;
  }
  if (late_drop_left > 0) {
    late_drop_left--;
    if (display_mode == VITA_DISPLAY_MODE_SMOOTH && ready_n > 0 &&
        ready_n + (frame_ready_for_display ? 1 : 0) >= 2) {
      drop_oldest_waiting();
      late_drop_left = 0;
    }
  }
  if (ready_n == 0)
    smooth_backlog_passes = smooth_repeat_passes = 0;  // at most one picture waits: no backlog
  if (ready_n > 0) {
    if (display_mode == VITA_DISPLAY_MODE_SMOOTH && context.config.skip_repeats) {
      if (ready_n + (frame_ready_for_display ? 1 : 0) < 2) {
        smooth_repeat_passes = 0;
      } else if (++smooth_repeat_passes >= SKIP_REPEATS_LIMIT && skip_waiting_repeat()) {
        smooth_repeat_passes = 0;
        smooth_backlog_passes = 0;
        smooth_repeats_skipped++;
      }
    }
    if (display_mode == VITA_DISPLAY_MODE_SMOOTH) {
      /* VitaPlay beta 2, Smooth Catch-up: a backlog of two that lasts SMOOTH_BACKLOG_LIMIT
       * refreshes loses its oldest picture, so Smooth stops showing everything one refresh late. */
      if (context.config.smooth_catchup && ready_n + (frame_ready_for_display ? 1 : 0) >= 2) {
        /* VitaPlay 0.1.28: with Smooth Late Draw, 2 s (streaming.md 15.4). */
        const bool direct = direct_wanted();
        const uint32_t backlog_limit = direct ? SMOOTH_BACKLOG_LIMIT_DIRECT
                                       : context.config.smooth_late_draw ? SMOOTH_BACKLOG_LIMIT_LATE
                                                                         : SMOOTH_BACKLOG_LIMIT;
        if (++smooth_backlog_passes >= backlog_limit && direct && skip_waiting_repeat()) {
          smooth_repeats_skipped++; /* nothing of the motion is lost */
          smooth_backlog_passes = 0;
        } else if (smooth_backlog_passes >= backlog_limit) {
          drop_oldest_waiting();
          smooth_catchup_drops++;
          smooth_backlog_passes = 0;
        }
      } else {
        smooth_backlog_passes = 0;
      }
    }
    if (display_mode == VITA_DISPLAY_MODE_SMOOTH && ready_n > 0) {
      fifo_pic = ready_fifo[0];
      for (int i = 1; i < ready_n; i++)
        ready_fifo[i - 1] = ready_fifo[i];
      ready_n = ready_n - 1;
      from_fifo = true;
    } else if (display_mode != VITA_DISPLAY_MODE_SMOOTH) {
      int keep = frame_ready_for_display ? -1 : ready_n - 1;
      for (int i = 0; i < ready_n; i++) {
        if (i == keep)
          continue;
        spare_textures[spare_n++] = ready_fifo[i].tex;
        smooth_skipped++;
      }
      if (keep >= 0) {
        fifo_pic = ready_fifo[keep];
        from_fifo = true;
      }
      ready_n = 0;
    }
  }
  if (!from_fifo && !frame_ready_for_display) {
    chiaki_mutex_unlock(&mtx);
    present_window.misses++;
    ui_render_in_progress = false;
    return false;
  }
  /* Latency investigation (item 1): snapshot the frame's timestamps once, before the draw.
   * PIPE/DISPLAY: the decode-done stamp is snapshotted together with it. */
  uint64_t frame_first_packet_ms_snapshot;
  uint64_t decode_done_us_snapshot;
  bool corrupt;
  /* PIPE/PRESENT: the number of the picture just claimed (it sits in frame_texture until the swap,
   * or in the FIFO entry). */
  uint32_t claimed_seq;
  if (from_fifo) {
    frame_first_packet_ms_snapshot = fifo_pic.first_packet_ms;
    decode_done_us_snapshot = fifo_pic.decode_done_us;
    corrupt = fifo_pic.corrupt;
    claimed_seq = fifo_pic.seq;
  } else {
    frame_ready_for_display = false;
    frame_first_packet_ms_snapshot = incoming_frame_first_packet_ms;
    decode_done_us_snapshot = incoming_frame_decode_done_us;
    corrupt = incoming_frame_corrupt;
    claimed_seq = frame_texture_seq;
  }
  if (display_mode == VITA_DISPLAY_MODE_LOWEST)
    lowest_draws++;

  /* PIPE/PRESS: only while a jump is waiting to be shown, take the (frame number, decode-done
   * time) pair of the claimed frame. Written under `mtx` by the decode thread, so it is
   * consistent here by construction; the seqlock read is kept as it was. Costs one volatile
   * compare per pass otherwise. */
  bool press_pending = press_jump_head != press_jump_tail;
  bool press_pub_ok = false;
  uint32_t press_pub_frame_seq = 0;
  uint64_t press_pub_decode_done = 0;
  if (press_pending && from_fifo) {
    /* The FIFO entry carries its own number and decode-done time. */
    press_pub_ok = true;
    press_pub_frame_seq = fifo_pic.seq;
    press_pub_decode_done = fifo_pic.decode_done_us;
  } else if (press_pending) {
    for (int attempt = 0; attempt < PRESS_SEQLOCK_READ_ATTEMPTS && !press_pub_ok; attempt++) {
      uint32_t lock_before = press_pub_lock;
      if (lock_before & 1)
        continue;
      __sync_synchronize();
      press_pub_frame_seq = incoming_frame_seq;
      press_pub_decode_done = press_pub_decode_done_us;
      __sync_synchronize();
      press_pub_ok = press_pub_lock == lock_before;
    }
  }

  /* A swap is due exactly when the frame is clean. A FIFO picture becomes last-good the same way,
   * the old last-good going back to the spares; a corrupt one that is frozen over goes back at
   * once, and one shown at the freeze cap goes back after its draw. */
  vita2d_texture *clean_texture = NULL;
  if (from_fifo) {
    if (!corrupt) {
      if (scan_is_texture && scan_release == NULL) {
        scan_release = last_good_texture; /* still on screen */
        scan_release_due = 0;
      } else {
        spare_textures[spare_n++] = last_good_texture;
      }
      last_good_texture = fifo_pic.tex;
      last_good_texture_seq = fifo_pic.seq;
      clean_texture = last_good_texture;
    } else if (last_good_texture != NULL && frozen_frame_streak < FREEZE_MAX_STREAK) {
      spare_textures[spare_n++] = fifo_pic.tex;
    } else {
      fifo_release_after_draw = fifo_pic.tex;
    }
  } else if (!corrupt && scan_is_texture && scan_release == NULL && spare_n > 0) {
    /* The decoder's next target must not be the picture on screen: a spare instead. */
    scan_release = last_good_texture;
    scan_release_due = 0;
    last_good_texture = frame_texture;
    last_good_texture_seq = frame_texture_seq;
    frame_texture = spare_textures[--spare_n];
    frame_texture_seq = 0;
    clean_texture = last_good_texture;
  } else {
    clean_texture = corrupt ? NULL : promote_decoded_frame_to_last_good();
  }
  chiaki_mutex_unlock(&mtx);

  /* PIPE/DISPLAY: pickup span, from the decode-done stamp to this pass's entry clock read.
   * Cross-thread stamp, so the same defensive out-of-order guard as
   * feedback_sender_record_input_latency() (lib/src/feedbacksender.c); 0 means no frame has ever
   * been decoded this session. */
  bool pickup_valid = decode_done_us_snapshot != 0 && render_entry_us >= decode_done_us_snapshot;
  if (pickup_valid) {
    record_display_stage_sample(
        context.stream.display_pickup_samples_us, &context.stream.display_pickup_sample_count,
        &context.stream.display_pickup_write_idx, &context.stream.display_pickup_dropped_count,
        render_entry_us - decode_done_us_snapshot);
  }

  /* Determine which texture to present.
   *
   * If the incoming frame is flagged corrupt AND we have a clean snapshot AND
   * we haven't held the freeze beyond FREEZE_MAX_STREAK, show the last good
   * frame instead. At the cap, fall through to present whatever decoded — this
   * guarantees the picture always resumes even under sustained loss.
   *
   * The corruption flag is updated under mtx inside decode_frame_now() on the
   * decode thread, so it is always consistent with the pixels in frame_texture
   * when we read it here. For a clean frame the promotion to last-good (an O(1)
   * pointer swap, GH #245) was already done in the claim above, under `mtx` -- see
   * promote_decoded_frame_to_last_good(). */
  vita2d_texture *present_texture = frame_texture;
  uint32_t present_seq = claimed_seq; /* PIPE/PRESENT: the number of the texture drawn */
  bool showing_decoded_frame = true;  /* PIPE/PRESS: false when an older picture is re-shown */

  if (corrupt && last_good_texture != NULL && frozen_frame_streak < FREEZE_MAX_STREAK) {
    showing_decoded_frame = false;
    frozen_frame_streak++;
    context.stream.freeze_engaged_count++;
    if (frozen_frame_streak == 1) {
      context.stream.freeze_event_count++; /* VitaPlay Sessions: one per freeze, not per frame */
      LOGD("PIPE/FREEZE engaged streak=%d", frozen_frame_streak);
    }
    present_texture = last_good_texture;
    present_seq = last_good_texture_seq;
  } else if (!corrupt) {
    /* Clean frame — it was promoted to last-good in the claim above (UI thread, under
     * `mtx`), BEFORE drawing and not after: the swap lands before draw_streaming() below
     * submits the GPU draw call, so that by the time the decode thread re-reads
     * frame_texture (its next write target) it already sees the OTHER, unrelated texture
     * rather than the one currently being drawn. clean_texture is the promoted texture.
     * See promote_decoded_frame_to_last_good() for the full ordering argument. */
    if (frozen_frame_streak > 0) {
      LOGD("PIPE/FREEZE cleared streak=%d", frozen_frame_streak);
      frozen_frame_streak = 0;
    }
    present_texture = clean_texture;
  } else {
    /* corrupt && (last_good_texture == NULL || streak >= FREEZE_MAX_STREAK) */
    if (frozen_frame_streak >= FREEZE_MAX_STREAK)
      LOGD("PIPE/FREEZE cap-released streak=%d", frozen_frame_streak);
    frozen_frame_streak = 0;
    present_texture = from_fifo ? fifo_release_after_draw : frame_texture;
  }

  /* PIPE/DISPLAY: read here, right after the if/else chain above, NOT inside any one
   * branch -- the corrupt/freeze and cap-release branches skip the promotion swap
   * (the swap itself, an O(1) pointer exchange, now happens in the claim for the clean
   * branch only), but since #416 the stage runs from render entry through the claim, so in
   * all three branches it includes the wait for `mtx` (up to one decode), and the
   * boundary itself must land at the same point in all three branches for draw_us below to
   * mean the same thing regardless of which branch was taken. */
  uint64_t after_snapshot_us = sceKernelGetProcessTimeWide();

  /* VitaPlay 0.1.31 (streaming.md 17.1): the smoothing of edges (4x MSAA) is for the menus; on the
   * picture it costs the graphics chip half of its time and changes nothing. Kept while the stream
   * menu is open, whose shapes need it. */
  const bool direct = direct_pass && !corrupt && direct_show(present_texture);
  if (!direct) {
    vita2d_set_smoothing(!context.config.plain_picture || vitavideo_overlay_menu_open());
    vita2d_start_drawing();

    draw_streaming(present_texture);
    vitavideo_overlay_render();

    vita2d_end_drawing();
  }

  /* PIPE/DISPLAY: vita2d command submission (draw_streaming + overlay + end_drawing) is
   * done; wait_rendering_done()/swap_buffers() below is the GPU-wait + swap span. */
  uint64_t after_draw_us = sceKernelGetProcessTimeWide();

  if (!direct)
    vita2d_wait_rendering_done();
  /* VitaPlay beta 1: the GPU is done with a FIFO picture drawn at the freeze cap. */
  if (fifo_release_after_draw != NULL) {
    chiaki_mutex_lock(&mtx);
    spare_textures[spare_n++] = fifo_release_after_draw;
    chiaki_mutex_unlock(&mtx);
  }
  /* VitaPlay (patch 4): split the GPU wait (rendering, including the 4x MSAA resolve) from the
   * swap itself for the V record. */
  uint64_t after_gpu_wait_us = sceKernelGetProcessTimeWide();
  if (!direct) {
    stream_keyboard_before_swap();
    vita2d_swap_buffers();
    UI_DRAW_STATS_SWAP("stream");
    scan_is_texture = false;
    direct_panels_due = true;
  }
  /* VitaPlay 0.1.28: the refresh counter is read before the clock, so a vblank between the two
   * can only make the sample later, never earlier than the vblank it is counted from. */
  const uint32_t swap_vcount = (uint32_t)sceDisplayGetVcount();

  // D7: Track actual frames rendered to screen per second
  uint64_t now_us = sceKernelGetProcessTimeWide();
  if (late_pass) {
    const uint32_t missed = late.missed;
    late_draw_swapped(&late, direct ? now_us : render_entry_us, now_us);
    late_window.missed += late.missed - missed;
    if (direct)
      late_window.direct++;
    else
      late_window.drawn++;
  }
  /* VitaPlay 0.1.28 (streaming.md 15.6): the refresh that shows this swap, and its time. */
  uint64_t scan_us = now_us;
  {
    const uint64_t n = vblank_unwrap(swap_vcount);
    vblank_phase_sample(now_us, n);
    uint64_t flip = n + 1;
    /* A direct picture waits for nobody: it takes the next refresh, and replaces one handed over in
     * the same refresh. Counted behind it until 0.1.35: one refresh too many from then on. */
    if (!direct && ui_vblank_wait_is_on() && vb_last_flip >= flip)
      flip = vb_last_flip + 1;
    vb_last_flip = flip;
    late_behind = late_pass && !direct && flip > n + 1 ? late_behind + 1 : 0;
    if (scan_release != NULL && scan_release_due == 0)
      scan_release_due = flip;
    uint64_t t;
    if (vblank_time_us(flip, &t) && t > now_us && t - now_us < 4u * VBLANK_P_US)
      scan_us = t;
  }
  // PIPE/DISPLAY: now_us above is already "right after vita2d_swap_buffers()" -- reused
  // as the swap-span endpoint instead of taking a redundant fifth clock read.
  record_display_stage_sample(
      context.stream.display_snapshot_samples_us, &context.stream.display_snapshot_sample_count,
      &context.stream.display_snapshot_write_idx, &context.stream.display_snapshot_dropped_count,
      after_snapshot_us - render_entry_us);
  record_display_stage_sample(
      context.stream.display_draw_samples_us, &context.stream.display_draw_sample_count,
      &context.stream.display_draw_write_idx, &context.stream.display_draw_dropped_count,
      after_draw_us - after_snapshot_us);
  record_display_stage_sample(context.stream.display_swap_samples_us,
                              &context.stream.display_swap_sample_count,
                              &context.stream.display_swap_write_idx,
                              &context.stream.display_swap_dropped_count, now_us - after_draw_us);
  {
    if (context.stream.display_fps_window_start_us == 0)
      context.stream.display_fps_window_start_us = now_us;
    context.stream.display_frame_count++;
    if (now_us - context.stream.display_fps_window_start_us >= 1000000) {
      context.stream.display_fps = context.stream.display_frame_count;
      context.stream.display_frame_count = 0;
      context.stream.display_fps_window_start_us = now_us;
    }
  }

  // Latency investigation (item 1): true end-to-end frame latency, first-packet-arrival
  // to on-screen swap.
  //
  // CLOCK DOMAIN: cur_frame_first_packet_ms (lib/src/videoreceiver.c) is stamped via
  // chiaki_time_now_monotonic_ms(), which on Vita (lib/src/time.c) resolves to
  // sceKernelGetProcessTime() -- "process time" in microseconds, monotonic, since process
  // start. now_us above is read via sceKernelGetProcessTimeWide() -- per the VitaSDK, the
  // "Wide" entry point reads the exact same process-time clock, just returning a plain
  // SceUInt64 instead of the SceKernelSysClock the narrow API uses; every other file under
  // vita/src/ already standardizes on the Wide variant for this reason (see host_metrics.c,
  // host_feedback.c, ui.c, etc.), while lib/ (shared with non-Vita platforms) goes through
  // the portable chiaki_time_now_monotonic_us() wrapper around the narrow API. They are NOT
  // two different clocks needing an epoch/offset conversion -- they are the same underlying
  // monotonic counter reached via two different VitaSDK entry points. The only real
  // conversion needed is therefore a UNIT conversion (us -> ms, matching the ms granularity
  // cur_frame_first_packet_ms already uses), done explicitly right here at the boundary
  // where the timestamp crosses from "carried through the lib+decode-queue pipeline" to
  // "compared against a fresh vita-side read".
  /* VitaPlay 0.1.28 (streaming.md 15.6): counted to the modelled scan-out of this swap, not to
   * the swap (Real delay, PIPE/LATENCY and the Home summary all read these samples). */
  if (frame_first_packet_ms_snapshot > 0) {
    uint64_t now_ms = scan_us / 1000;
    if (now_ms >= frame_first_packet_ms_snapshot) {
      uint64_t latency_ms = now_ms - frame_first_packet_ms_snapshot;
      uint32_t clamped_ms = (uint32_t)(latency_ms > UINT32_MAX ? UINT32_MAX : latency_ms);
      /* Code review fix: this window's live view is a ring buffer, not a fill-once array.
       * The window boundary (refresh_rtt in host_metrics.c) is a "check once per UI pass"
       * gate, not a hard timer, so real windows commonly run past LATENCY_WINDOW_SAMPLE_CAP
       * worth of frames -- and dropping the NEWEST samples past the cap discards exactly
       * the late-window spike a post-event latency step would show up as. Always write;
       * once full, overwrite the oldest slot instead. latency_window_dropped_count now
       * counts overwrites (i.e. "this window ran long enough to wrap"), not "sample lost
       * with no record at all" -- host_metrics.c publishes it per-window (latency_dropped_n)
       * precisely so a truncated window is visible instead of silently reporting stale data. */
      uint32_t write_idx = context.stream.latency_window_write_idx;
      context.stream.latency_window_samples_ms[write_idx] = clamped_ms;
      context.stream.latency_window_write_idx = (write_idx + 1) % LATENCY_WINDOW_SAMPLE_CAP;
      if (context.stream.latency_window_sample_count < LATENCY_WINDOW_SAMPLE_CAP) {
        context.stream.latency_window_sample_count++;
      } else {
        context.stream.latency_window_dropped_count++;
      }
    }
  }

  present_record_swap(present_seq, showing_decoded_frame, now_us);
  if (frame_records_on()) {
    char rec[160];
    int n = sceClibSnprintf(
        rec, sizeof(rec), "V|%u|%ju|%d|%u|%u|%u|%u|%u|%d\n", present_seq, (uintmax_t)now_us,
        showing_decoded_frame ? 1 : 0, (uint32_t)(after_draw_us - after_snapshot_us),
        (uint32_t)(after_gpu_wait_us - after_draw_us), (uint32_t)(now_us - after_gpu_wait_us),
        swap_vcount, (uint32_t)(scan_us - now_us), direct ? 1 : 0);
    if (n > 0)
      vita_log_record(rec, (size_t)n < sizeof(rec) ? (size_t)n : sizeof(rec) - 1);
  }

  /* PIPE/PRESS: "shown" for the armed jumps = the first swap that presents a decoded picture
   * which is the jump frame or newer (sequence numbers compared with wrap-safe subtraction).
   * Every armed jump the shown picture has reached completes at this swap, oldest first; a jump
   * whose frame is still ahead of the picture stays armed. now_us above is the swap clock read;
   * no extra clock read here. The tail is written only here; the slot is fully read before the
   * tail moves past it, which is what lets the recv thread reuse it. */
  if (press_pending && press_pub_ok && showing_decoded_frame) {
    uint32_t tail = press_jump_tail;
    uint32_t head = press_jump_head;
    __sync_synchronize();
    while (tail != head) {
      PressJump jump = press_jump_ring[tail % PRESS_JUMP_RING_DEPTH];
      uint32_t jump_frame_seq = press_jump_ring_frame_seq[tail % PRESS_JUMP_RING_DEPTH];
      if ((int32_t)(press_pub_frame_seq - jump_frame_seq) < 0)
        break;
      PressSample sample;
      press_meter_complete(&jump, press_pub_decode_done, now_us, &sample);
      press_window_record(&sample);
      __sync_synchronize();
      press_jump_tail = ++tail;
    }
  }

  ui_render_in_progress = false;
  return true;
}

bool vita_video_late_draw_possible(void) {
  return t12_active;
}

uint32_t vita_video_draw_margin_us(void) {
  /* 19.1: also for the few pictures the direct display has drawn. */
  if (context.config.auto_draw_margin || direct_wanted())
    return late_draw_auto_margin_us(&late);
  return context.config.short_draw_margin ? SHORT_DRAW_MARGIN_US : LATE_DRAW_MARGIN_US;
}

/* How long before the refresh a drawing may still start. */
static uint32_t late_last_call_us(void) {
  if (context.config.auto_draw_margin || direct_wanted())
    return vita_video_draw_margin_us() - (LATE_DRAW_MARGIN_US - LATE_DRAW_LAST_CALL_US);
  if (!context.config.short_draw_margin)
    return LATE_DRAW_LAST_CALL_US;
  return context.config.plain_picture ? SHORT_DRAW_LAST_CALL_US : SHORT_DRAW_LAST_CALL_SMOOTHED_US;
}

void vita_video_late_draw_take(LateDrawWindow *out) {
  *out = late_window;
  out->margin_us = direct_wanted() ? DIRECT_MARGIN_US : vita_video_draw_margin_us();
  out->cost_us = late.cost_us;
  memset(&late_window, 0, sizeof(late_window));
}

bool vita_video_direct_ready(void) {
  return direct_sized && !direct_refused;
}

void vita_video_acts(VitaVideoActs *out) {
  out->late_draws = late_draw_passes;
  out->direct = direct_shown_total;
  out->repeats_skipped = smooth_repeats_skipped;
  out->catchups = t12_resteps;
}

void vita_video_late_draw_wait(void) {
  const uint32_t unwaited = late.unwaited;
  uint64_t t0 =
      late_draw_begun(&late, sceKernelGetProcessTimeWide(), VBLANK_P_US, late_last_call_us());
  late_window.unwaited += late.unwaited - unwaited;
  if (t0 == 0) {
    sceDisplayWaitVblankStart();
    const uint32_t vc = (uint32_t)sceDisplayGetVcount();
    t0 = sceKernelGetProcessTimeWide();
    const uint64_t n = vblank_unwrap(vc);
    vblank_phase_sample(t0, n);
    /* This thread wakes a little after the refresh begins: take the refresh's own time. */
    uint64_t begun;
    if (vblank_time_us(n, &begun) && begun < t0 && t0 - begun < VBLANK_P_US / 4)
      t0 = begun;
  }
  late_t0_us = t0;
  late.next_us = t0 + VBLANK_P_US;
}

/* The screen's queue is one picture late (late_behind): waits until it is empty. True when it did
 * wait: the refresh is spent. At the beginning of a refresh the queue is empty unless it is late.
 */
static bool late_draw_catch_up(void) {
  if (late_behind < LATE_BEHIND_PASSES || vitavideo_overlay_menu_open())
    return false;
  late_behind = 0;
  const uint64_t from_us = sceKernelGetProcessTimeWide();
  sceGxmDisplayQueueFinish();
  const uint32_t took_us = (uint32_t)(sceKernelGetProcessTimeWide() - from_us);
  vb_last_flip = 0; /* nothing waits any more, or the count was wrong */
  if (took_us < LATE_QUEUE_WAITED_US)
    return false;
  late_drop_left = LATE_DROP_CLAIMS;
  late_caught_up++;
  LOGD("DISPLAY/LATE_DRAW one refresh late: caught up in %u us, one picture left out", took_us);
  return true;
}

bool vita_video_late_draw_pass(void) {
  late_draw_passes++;
  if (late_draw_catch_up()) {
    late_draw_empty++;
    return false;
  }
  const bool wanted = direct_wanted();
  vitavideo_overlay_set_still(wanted);
  direct_pass = wanted && !vitavideo_overlay_needs_drawing();
  if (direct_pass && direct_panels_due) {
    /* The last picture was drawn: its panels are read back now, while the pass has time, once its
     * swap is over. */
    sceGxmDisplayQueueFinish();
    UiRect rects[DIRECT_PANELS_MAX];
    const int count = vitavideo_overlay_still_panels(rects);
    direct_pass = direct_panels_capture(vita2d_get_current_fb(), rects, count);
    direct_panels_due = false;
    if (!direct_pass)
      direct_refused = true; /* a panel that cannot be copied: draw everything, as usual */
  }
  /* VitaPlay 0.1.37 (streaming.md 22.6): with the stream menu open a drawing takes most of a
   * refresh at 111 MHz. */
  const bool whole = !direct_pass && vitavideo_overlay_menu_open();
  const uint32_t margin_us = whole         ? VBLANK_P_US
                             : direct_pass ? DIRECT_MARGIN_US
                                           : vita_video_draw_margin_us();
  const uint32_t last_call_us = whole         ? late_draw_whole_last_call_us(&late)
                                : direct_pass ? DIRECT_LAST_CALL_US
                                              : late_last_call_us();
  const uint64_t claim_at = late_t0_us + VBLANK_P_US - margin_us;
  const uint64_t last_call = late_t0_us + VBLANK_P_US - last_call_us;
  uint64_t now = sceKernelGetProcessTimeWide();
  if (now < claim_at)
    sceKernelDelayThread((SceUInt)(claim_at - now));
  bool drawn = false;
  late_pass = true;
  for (;;) {
    drawn = vita_video_render_latest_frame();
    if (drawn || sceKernelGetProcessTimeWide() >= last_call)
      break;
    sceKernelDelayThread(1000);
  }
  late_pass = false;
  direct_pass = false;
  if (!drawn)
    late_draw_empty++;
  return drawn;
}

/* Decode thread: pops compressed frames from the SPSC queue and calls
 * decode_frame_now(). Pinned to USER_1 so decode no longer competes with
 * the recv thread (USER_0) or audio (USER_2) for CPU time. */
static void *decode_thread_func(void *user) {
  (void)user;
#ifdef __PSVITA__
  /* Pin to USER_1 — recv is USER_0, audio is USER_2. */
  sceKernelChangeThreadPriority(SCE_KERNEL_THREAD_ID_SELF, VITA_DECODE_THREAD_PRIORITY);
  sceKernelChangeThreadCpuAffinityMask(SCE_KERNEL_THREAD_ID_SELF, SCE_KERNEL_CPU_MASK_USER_1);
#endif
  LOGD("VIDEO: decode thread started (USER_1)");

  for (;;) {
    chiaki_mutex_lock(&decode_q_mtx);
    /* Wait for work or exit signal. Drain the queue before honouring exit
     * so in-flight frames are decoded in order. */
    while (!decode_thread_should_exit && decode_ring_count(&decode_ring) == 0)
      chiaki_cond_wait(&decode_q_cond, &decode_q_mtx);

    if (decode_thread_should_exit && decode_ring_count(&decode_ring) == 0) {
      chiaki_mutex_unlock(&decode_q_mtx);
      break;
    }

    /* Peek, do not pop: the entry stays in the ring until its decode is done, so the producer
     * never reuses its bytes while the decoder reads them. */
    const DecodeRingEntry *head = decode_ring_peek(&decode_ring);
    uint8_t *frame_data = decode_ring_data(&decode_ring, head);
    size_t frame_size = head->size;
    bool corrupt = head->corrupt;
    uint64_t frame_first_packet_ms = head->first_packet_ms;
    uint32_t frame_seq = head->seq;
    uint32_t waiting_behind = decode_ring_count(&decode_ring) - 1;
    chiaki_mutex_unlock(&decode_q_mtx);

    /* T9, spaced decoder calls (VitaMoon 1.7.0-beta.1): a feed less than 10 ms after the previous
     * one often gives no picture, and every empty answer leaves one more picture inside the
     * decoder. Wait for the rest of the 10 ms unless 3 frames or more wait behind this one. */
    if (context.config.spaced_decoder_calls && decode_prev_start_us != 0) {
      uint64_t since = sceKernelGetProcessTimeWide() - decode_prev_start_us;
      uint32_t wait_us = decode_spacing_wait_us(since > UINT32_MAX ? UINT32_MAX : (uint32_t)since,
                                                waiting_behind, decode_ring_capacity);
      if (wait_us > 0) {
        sceKernelDelayThread(wait_us);
        spacing_waits++;
        spacing_wait_us_total += wait_us;
      }
    }

    /* Decode the frame. Its bytes are ours until the pop below. */
    if (pt_on) {
      picture_thread_feed(frame_data, frame_size, corrupt, frame_first_packet_ms, frame_seq);
    } else {
      decode_frame_now(frame_data, frame_size, corrupt, frame_first_packet_ms, frame_seq);
      internal_backlog_resync_if_wanted(frame_seq); /* after the unlock: takes lib locks */
    }

    /* Release the entry now that decode is done. Signal any blocked producer. */
    chiaki_mutex_lock(&decode_q_mtx);
    decode_ring_pop(&decode_ring);
    /* Latency investigation (item 2): depth just changed (decreased). */
    record_decode_queue_depth_locked(decode_ring_count(&decode_ring),
                                     sceKernelGetProcessTimeWide());
    chiaki_cond_signal(&decode_q_cond);
    chiaki_mutex_unlock(&decode_q_mtx);
  }

  LOGD("VIDEO: decode thread exiting");
  return NULL;
}

bool vita_h264_start(void) {
  active_video_thread = true;
  chiaki_mutex_init(&mtx, false);
  frame_ready_for_display = false;
  incoming_frame_corrupt = false;
  incoming_frame_first_packet_ms = 0;
  incoming_frame_decode_done_us = 0;
  press_meter_reset(&press_meter);
  sps_probe_reset();
  sps_rewrite_logged = false;
  internal_pic_state = 0;
  internal_err_logged = 0;
  internal_pics_out = 0;
  internal_drained_total = 0;
  internal_drained_since_log = 0;
  internal_backlog_logged = 0;
  internal_backlog_log_us = 0;
  internal_backlog_over_frames = 0;
  internal_resync_wanted = false;
  press_frame_seq = 0;
  press_lost_total = 0;
  press_jump_head = 0;
  press_jump_tail = 0;
  press_pub_lock = 0;
  incoming_frame_seq = 0;
  press_pub_decode_done_us = 0;
  dechold_reset_session();
  present_reset_session();
  frozen_frame_streak = 0;
  smooth_queued = 0;
  smooth_skipped = 0;
  smooth_backlog_passes = 0;
  smooth_catchup_drops = 0;
  smooth_repeat_passes = smooth_repeats_skipped = 0;
  repeat_detect_reset(&repeat_detect);
  for (uint32_t i = 0; i < REPEAT_RING; i++)
    repeat_ring[i] = 0;
  vblank_model_reset();
  late_draw_passes = late_draw_empty = 0;
  late_behind = late_caught_up = 0;
  late_drop_left = 0;
  scan_release_due = 0;
  memset(&late, 0, sizeof(late));
  memset(&late_window, 0, sizeof(late_window));
  late_t0_us = 0;
  late_pass = direct_pass = direct_refused = false;
  direct_panels_due = true;
  scan_is_texture = false;
  scan_release = NULL;
  direct_shown_total = 0;
  first_packet_ring_misses = 0;
  memset(first_packet_ring_seq, 0, sizeof(first_packet_ring_seq));
  memset(first_packet_ring_ms, 0, sizeof(first_packet_ring_ms));
  t12_at_once = t12_polled = t12_none = t12_stopped = t12_polls = 0;
  t12_resteps = t12_restep_none = t12_restep_logged = 0;
  decode_unlocked = false;
  fast_unlocked = fast_locked = 0;
  decode_foretell_reset(&foretell);
  foretold_waits = 0;
  split_over = false;
  split_fed = split_single = split_half_came = split_refused_first = split_refused_second =
      split_pictures = 0;
  t12_restep_backoff_until_us = 0;
  lowest_vcount = 0;
  lowest_draws = 0;
  /* GH #245 code review round 2: no render call is in flight at session start --
   * matches the same "reset to the idle value" treatment as frame_ready_for_display
   * above. See the declaration comment for the cross-thread invariant this flag
   * establishes with vita_h264_stop(). */
  ui_render_in_progress = false;
  /* frame_texture/last_good_texture (GH #245 ping-pong roles) are deliberately NOT
   * reset here. vita_h264_setup() -> video_setup_framebuffer() always runs
   * immediately before this function (see host.c) and unconditionally reassigns
   * both to freshly-allocated textures, which already establishes the canonical
   * starting roles for a new session. There is no code path today where
   * vita_h264_start() runs without a preceding vita_h264_setup() call, so no
   * separate reset is needed here -- but if that pairing ever changes, this
   * comment is the tripwire to come back and add one. */
  context.stream.display_fps = 0;
  context.stream.display_frame_count = 0;
  context.stream.display_fps_window_start_us = 0;

  /* --- Decode queue init (GH #188) --- */
  chiaki_mutex_init(&decode_q_mtx, false);
  chiaki_cond_init(&decode_q_cond, &decode_q_mtx);
  decode_thread_should_exit = false;
  decode_thread_started = false;
  decode_queue_drops = 0;
  decode_resync_pending = false;
  decode_resync_idr_us = 0;
  decode_resync_frames = 0;
  decode_overflows = 0;
  spacing_waits = 0;
  spacing_wait_us_total = 0;
  decode_q_occ_area_us = 0;
  decode_q_occ_window_start_us = 0;
  decode_q_occ_last_change_us = 0;
  decode_q_occ_last_depth = 0;
  decode_q_depth_pub = 0;
  decode_q_occ_max_sample = 0;

  /* Allocate the queue once, up front. On failure skip thread creation entirely: the producer
   * finds a ring with no storage, has no room and drops every frame (logged once below). */
  bool long_queue = context.config.long_decode_queue;
  uint32_t ring_bytes = long_queue ? DECODE_QUEUE_LONG_BYTES : DECODE_QUEUE_SHORT_BYTES;
  uint32_t ring_entries = long_queue ? DECODE_QUEUE_LONG_ENTRIES : DECODE_QUEUE_SHORT_ENTRIES;
  decode_ring_capacity = ring_entries;
  decode_ring_storage = malloc(ring_bytes);
  bool slots_ok =
      decode_ring_storage != NULL && decode_ring_init(&decode_ring, decode_ring_storage, ring_bytes,
                                                      decode_ring_entries, ring_entries);
  if (!slots_ok) {
    LOGE("VIDEO: failed to allocate the decode queue (%u bytes) — decode thread disabled",
         (unsigned)ring_bytes);
    free(decode_ring_storage);
    decode_ring_storage = NULL;
    decode_ring_init(&decode_ring, NULL, 0, NULL, 0);
  } else {
    LOGD("VIDEO: decode queue %s: %u frames, %u KB", long_queue ? "long" : "short",
         (unsigned)ring_entries, (unsigned)(ring_bytes / 1024));
  }

  if (slots_ok) {
    picture_thread_start(); /* before the decode thread, which feeds it */
    ChiakiErrorCode thread_err = chiaki_thread_create(&decode_thread, decode_thread_func, NULL);
    if (thread_err != CHIAKI_ERR_SUCCESS) {
      LOGE("VIDEO: failed to create decode thread: %d — freeing the queue", thread_err);
      picture_thread_stop();
      free(decode_ring_storage);
      decode_ring_storage = NULL;
      decode_ring_init(&decode_ring, NULL, 0, NULL, 0);
    } else {
      chiaki_thread_set_name(&decode_thread, "VitaDecode");
      decode_thread_started = true;
    }
  }

  vitavideo_overlay_on_stream_start();
  return decode_thread_started;
}

/* #418: vita_h264_stop() waits without a bound for the UI thread to leave
 * vita_video_render_latest_frame(). After this long it starts logging that it is still waiting,
 * and repeats the line every UI_RENDER_QUIESCENCE_REPORT_INTERVAL_US. A normal wait ends in a few
 * ms (one draw, a GPU wait and a vsync). */
#define UI_RENDER_QUIESCENCE_WARN_US (50 * 1000)
#define UI_RENDER_QUIESCENCE_REPORT_INTERVAL_US (1000 * 1000)
/* Poll granularity of the wait -- matches the 1 ms sleep ui.c's main loop uses for the same
 * "nothing to do yet" situation. */
#define UI_RENDER_QUIESCENCE_POLL_US 1000

void vita_h264_stop() {
  active_video_thread = false;
  __sync_synchronize(); /* pairs with the barrier in vita_video_render_latest_frame() */
  frame_ready_for_display = false;
  incoming_frame_corrupt = false;
  incoming_frame_first_packet_ms = 0;
  incoming_frame_decode_done_us = 0;
  frozen_frame_streak = 0;

  /* --- Decode thread shutdown (GH #188) ---
   * Signal and JOIN the decode thread BEFORE destroying the decode mutex
   * and BEFORE vita_h264_cleanup() frees decoder/frame_texture. The join
   * guarantees no sceAvcdecDecode is running on a freed decoder.
   * Guard on decode_thread_started so we never join a thread that was never
   * created (e.g. slot alloc failure or chiaki_thread_create failure). */
  if (decode_thread_started) {
    chiaki_mutex_lock(&decode_q_mtx);
    decode_thread_should_exit = true;
    chiaki_cond_signal(&decode_q_cond);
    chiaki_mutex_unlock(&decode_q_mtx);
    chiaki_thread_join(&decode_thread, NULL);
    decode_thread_started = false;
  }
  picture_thread_stop();

  /* GH #251 A/B totals: the join above is the happens-before edge that makes it
   * safe to read the DECODE/ANOM counters here on the
   * session/stop thread even though they are written without locking on the
   * decode thread (see their declaration comment). This runs exactly once per
   * stream end regardless of whether the decode thread ever started, so the
   * reset below always leaves all the counters -- magnitude and log-suppression
   * alike -- at 0 for the next stream. */
  LOGD(
      "DECODE/ANOM totals neg_ret=%u no_output=%u ready_dropped=%u buf_too_small=%u "
      "miss_suppressed=%u pull_try=%u pull_got=%u pull_err=%u pull_disabled=%u",
      decode_neg_ret_count, decode_no_output_count, decode_ready_dropped_count,
      decode_buf_small_count, decode_miss_suppressed, decode_pull_try_total, decode_pull_got_total,
      decode_pull_err_total, dechold_pull_disabled ? 1u : 0u);
  decode_neg_ret_count = 0;
  decode_no_output_count = 0;
  decode_ready_dropped_count = 0;
  decode_neg_ret_logged = 0;
  decode_no_output_logged = 0;
  decode_ready_dropped_logged = 0;
  decode_buf_small_count = 0;
  decode_buf_small_logged = 0;
  decode_miss_logged = 0;
  decode_miss_suppressed = 0;
  decode_pull_try_total = 0;
  decode_pull_got_total = 0;
  decode_pull_err_total = 0;
  decode_prev_start_us = 0;

  /* VitaPlay beta 1: what the queue and T9 did this stream. */
  if (t12_active)
    LOGD(
        "DECODE/T12 totals at_once=%u polled=%u none=%u stopped=%u polls=%u caught_up=%u "
        "catchup_none=%u foretold=%u",
        t12_at_once, t12_polled, t12_none, t12_stopped, t12_polls, t12_resteps, t12_restep_none,
        foretold_waits);
  if (split_fed > 0 && !split_over)
    split_end(0);
  if (fast_unlocked > 0)
    LOGD("DISPLAY/FAST totals decodes_unlocked=%u decodes_locked=%u", fast_unlocked, fast_locked);
  LOGD(
      "DISPLAY/MODE totals mode=%d smooth_queued=%u smooth_skipped=%u catchup_drops=%u "
      "first_packet_misses=%u late_draw_passes=%u late_draw_empty=%u repeats_skipped=%u "
      "late_missed=%u late_unwaited=%u direct_shown=%u late_caught_up=%u",
      context.config.display_mode, smooth_queued, smooth_skipped, smooth_catchup_drops,
      first_packet_ring_misses, late_draw_passes, late_draw_empty, smooth_repeats_skipped,
      late.missed, late.unwaited, direct_shown_total, late_caught_up);
  LOGD(
      "DECODE/QUEUE totals drops=%u overflows=%u resync_pending=%d spacing_waits=%u "
      "spacing_wait_ms=%u",
      decode_queue_drops, decode_overflows, decode_resync_pending ? 1 : 0, spacing_waits,
      (unsigned)(spacing_wait_us_total / 1000));
  /* Free the queue. NULL when allocation failed, so free() is a safe no-op. */
  free(decode_ring_storage);
  decode_ring_storage = NULL;
  decode_ring_init(&decode_ring, NULL, 0, NULL, 0);
  chiaki_cond_fini(&decode_q_cond);
  chiaki_mutex_fini(&decode_q_mtx);

  /* The join above covers the decode thread only. The UI thread also takes `mtx` and draws
   * from the textures, and this function runs on a third thread (the Chiaki session thread, or
   * the connect thread on a failed start). The teardown gate in
   * vita_video_render_latest_frame() plus the barriers decide who sees whom: a pass that starts
   * after active_video_thread was cleared returns without touching `mtx`; a pass that started
   * earlier is visible here as ui_render_in_progress. This wait is what guarantees the UI thread
   * has left the render call before `mtx` is destroyed and before the caller frees the textures.
   * It has no bound on purpose: giving up would mean locking a destroyed mutex and drawing a
   * freed texture, so a stuck wait is logged every second instead. Do not move the
   * active_video_thread clear (and its barrier) later in this function. */
  if (ui_render_in_progress) {
    uint64_t wait_start_us = sceKernelGetProcessTimeWide();
    uint64_t next_report_us = wait_start_us + UI_RENDER_QUIESCENCE_WARN_US;
    bool warned = false;
    while (ui_render_in_progress) {
      uint64_t now_us = sceKernelGetProcessTimeWide();
      if (now_us >= next_report_us) {
        warned = true;
        LOGE(
            "VIDEO/STOP ui_wait still waiting for the UI thread to leave the render call "
            "elapsed_us=%llu",
            (unsigned long long)(now_us - wait_start_us));
        next_report_us = now_us + UI_RENDER_QUIESCENCE_REPORT_INTERVAL_US;
      }
      sceKernelDelayThread(UI_RENDER_QUIESCENCE_POLL_US);
    }
    if (warned) {
      LOGE("VIDEO/STOP ui_wait done elapsed_us=%llu",
           (unsigned long long)(sceKernelGetProcessTimeWide() - wait_start_us));
    }
  }

  /* The caller frees the textures: the screen must not be showing one (19.2). It stays black until
   * the menus or the Reconnecting screen swap their next frame. */
  if (scan_is_texture) {
    sceDisplaySetFrameBuf(NULL, SCE_DISPLAY_SETBUF_NEXTFRAME);
    sceDisplayWaitVblankStart();
    sceDisplayWaitVblankStart();
    scan_is_texture = false;
  }
  scan_release = NULL;
  direct_panels_free();

  chiaki_mutex_fini(&mtx);
  vitavideo_overlay_on_stream_stop();
}

uint32_t vita_video_decode_queue_drops(void) {
  return decode_queue_drops;
}
