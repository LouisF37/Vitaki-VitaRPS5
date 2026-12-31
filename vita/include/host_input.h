#pragma once

#include <stdbool.h>

#include "debug_tools.h"

// Input sampling thread priority. Lower priority number = higher scheduling
// priority on Vita, so 96 is below decode/audio/recv (64) and the feedback
// sender (65) in this codebase's priority hierarchy; not pinned to a
// specific USER core.
#define VITA_INPUT_THREAD_PRIORITY 96

void *host_input_thread_func(void *user);
void host_request_stream_stop_from_input(const char *reason);
/**
 * host_input_quick_menu() - VitaPlay beta 1: true while the stream menu is open, with the selected
 * row and whether Quit waits for its second press. Published by the input thread after each
 * sample; read by the UI thread to draw the menu.
 */
bool host_input_quick_menu(int *selected, bool *confirm_quit);

/* GH #275: ends the live session as a user stop would, marked as a resync so host_quit.c
 * reconnects at once. Used by the debug widget and by the 1080p decoder-backlog safety net (#473).
 * Returns false (and changes nothing) if there is no session to stop or a stop is already under
 * way. It calls chiaki_session_stop, which takes the session's and the stream connection's state
 * mutexes, so it must never be called with a video lock (`mtx` in video.c) held; the decode thread
 * calls it only after decode_frame_now() has returned. */
bool host_request_stream_resync(void);

/* VitaPlay beta 3: why a stream starts (H stream_start record, Sessions page). */
enum {
  HOST_START_CONNECT = 0,   /* the player pressed Connect */
  HOST_START_AUTO_RELAUNCH, /* Auto relaunch reconnected (streaming.md 11.6) */
  HOST_START_RELAUNCH_NOW,  /* the player chose Relaunch now in the stream menu */
  HOST_START_RECONNECT,     /* recovery or another resync */
  HOST_START_LATE_LINK,     /* 0.1.35: the picture was too late, at a lower bitrate */
  HOST_START_BITRATE,       /* 0.1.35: the player chose a bitrate in the stream menu */
  HOST_START_NO_PICTURE,    /* 0.1.37: no picture came any more (stream_watch.h) */
  HOST_START_TRIAL,         /* 0.1.37: a trial with the PS5 was given up (console_trial.h) */
};

/* host_request_stream_resync() with the cause the next stream records (HOST_START_*). */
bool host_request_stream_resync_for(uint8_t cause);

/* "connect", "auto_relaunch", "relaunch_now" or "reconnect". */
const char *host_start_cause_name(uint8_t cause);
