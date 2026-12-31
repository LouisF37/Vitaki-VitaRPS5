/**
 * @file session_history.h
 * @brief VitaPlay: the history of streams for Home's Sessions page (plain C file I/O, host-tested)
 *
 * One line per stream of 30 s or more, appended at its end to ux0:data/VitaPlay/sessions.txt:
 *   v2|YYYYMMDD|HHMM|minutes|delay_ms|shown_x10|freezes|height|fps|rtt_ms|start_kbps|end_kbps|
 *      cause|internet|console name
 * (delay_ms: median of the per-second real delay; shown_x10: pictures shown per second, average,
 * times 10; rtt_ms: median network round trip, 0 unknown; start_kbps and end_kbps: the console's
 * first and last target bitrate, 0 unknown; cause: why the stream started, HOST_START_* of
 * host_input.h; internet: 1 over PSN). Beta 3 added the v2 fields; v1 lines still load, with them
 * at 0. The file keeps the newest
 * SESSION_HISTORY_KEEP lines: when it grows past twice that, it is rewritten with them. Unknown
 * or broken lines are skipped, so a later format can add fields. Tested natively
 * (test/session_history_tests.c).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SESSION_HISTORY_KEEP 60
#define SESSION_NAME_MAX 32

typedef struct {
  int date; /* YYYYMMDD */
  int hhmm; /* HHMM, local time when the stream ended */
  int minutes;
  int delay_ms;
  int shown_x10;
  int freezes;
  int height;
  int fps;
  int rtt_ms;
  int start_kbps; /* v2 */
  int end_kbps;   /* v2 */
  int cause;      /* v2: HOST_START_* */
  int internet;   /* v2: 1 over PSN */
  char console[SESSION_NAME_MAX];
} SessionRecord;

/** session_history_append() - Add @r at the end of @path, trimming the file when it is long.
 * Returns false when the file could not be written. */
bool session_history_append(const char *path, const SessionRecord *r);

/** session_history_remove() - Take @r, as session_history_load() gave it, out of @path (VitaPlay
 * 0.1.37). The other lines stay as they are, even those this version does not read. False when it
 * is not there or the file could not be written: nothing changed then. */
bool session_history_remove(const char *path, const SessionRecord *r);

/** session_history_changes() - How many records were added or removed since the app started: a list
 * in memory is up to date while this number has not changed. */
uint32_t session_history_changes(void);

/** session_history_load() - Read the newest records, newest first, at most @max. Returns how many
 * (0 when the file is missing). */
int session_history_load(const char *path, SessionRecord *out, int max);

/** session_history_days_between() - Whole days from @date_a to @date_b (both YYYYMMDD), b - a. */
int session_history_days_between(int date_a, int date_b);

/** The Sessions page's summary of the records of the last @days days before @today. */
typedef struct {
  int count;
  int delay_ms_median;      /* median of the sessions' medians, 0 when none */
  int shown_x10_avg;        /* minute-weighted */
  int freezes_per_hour_x10; /* freezes per hour of play, times 10 */
  int minutes;
} SessionSummary;

SessionSummary session_history_summary(const SessionRecord *r, int n, int today, int days);
