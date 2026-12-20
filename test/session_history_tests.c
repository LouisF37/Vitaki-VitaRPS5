// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for the Sessions history file, vita/include/session_history.h (VitaPlay).
// Run with ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "session_history.h"

static const char *PATH = "session_history_test.txt";

static SessionRecord rec(int date, int hhmm, int minutes, int delay, const char *name) {
  SessionRecord r;
  memset(&r, 0, sizeof(r));
  r.date = date;
  r.hhmm = hhmm;
  r.minutes = minutes;
  r.delay_ms = delay;
  r.shown_x10 = 594;
  r.freezes = 2;
  r.height = 540;
  r.fps = 60;
  r.rtt_ms = 5;
  snprintf(r.console, sizeof(r.console), "%s", name);
  return r;
}

/* catches: a record not read back as written, the newest not first, a missing file not empty,
 * and a console name with a separator breaking the line. */
static void test_roundtrip_newest_first(void) {
  remove(PATH);
  SessionRecord out[8];
  assert(session_history_load(PATH, out, 8) == 0);
  SessionRecord a = rec(20261218, 1002, 15, 58, "Living Room");
  SessionRecord b = rec(20261220, 1946, 42, 44, "Office|PS4");
  assert(session_history_append(PATH, &a));
  assert(session_history_append(PATH, &b));
  assert(session_history_load(PATH, out, 8) == 2);
  assert(out[0].date == 20261220 && out[0].hhmm == 1946 && out[0].minutes == 42);
  assert(out[0].delay_ms == 44 && out[0].shown_x10 == 594 && out[0].rtt_ms == 5);
  assert(strcmp(out[0].console, "Office PS4") == 0);
  assert(strcmp(out[1].console, "Living Room") == 0);
  remove(PATH);
}

/* catches: the file growing forever, or the trim losing the newest records. */
static void test_trim_keeps_newest(void) {
  remove(PATH);
  for (int i = 0; i < SESSION_HISTORY_KEEP * 2 + 5; i++) {
    SessionRecord r = rec(20260101 + (i % 28), 1200, i, 50, "PS5");
    assert(session_history_append(PATH, &r));
  }
  FILE *f = fopen(PATH, "r");
  int lines = 0;
  char buf[256];
  while (fgets(buf, sizeof(buf), f))
    lines++;
  fclose(f);
  assert(lines <= SESSION_HISTORY_KEEP * 2);
  SessionRecord out[SESSION_HISTORY_KEEP];
  int n = session_history_load(PATH, out, SESSION_HISTORY_KEEP);
  assert(n == SESSION_HISTORY_KEEP);
  assert(out[0].minutes == SESSION_HISTORY_KEEP * 2 + 4);
  remove(PATH);
}

/* catches: broken or future-format lines breaking the load. */
static void test_bad_lines_skipped(void) {
  FILE *f = fopen(PATH, "w");
  fputs("garbage\nv2|whatever\nv1|20261220|1946|42|44|594|0|540|60|5|Good\nv1|1|2\n", f);
  fclose(f);
  SessionRecord out[4];
  assert(session_history_load(PATH, out, 4) == 1);
  assert(strcmp(out[0].console, "Good") == 0);
  remove(PATH);
}

/* catches: day counts wrong across months and years (Today, Yesterday, 30-day window). */
static void test_days_between(void) {
  assert(session_history_days_between(20261220, 20261220) == 0);
  assert(session_history_days_between(20261219, 20261220) == 1);
  assert(session_history_days_between(20261130, 20261201) == 1);
  assert(session_history_days_between(20261231, 20270101) == 1);
  assert(session_history_days_between(20240228, 20240301) == 2); /* leap year */
  assert(session_history_days_between(20261221, 20261220) == -1);
}

/* catches: the 30-day summary counting old sessions, a wrong median, or minute weighting. */
static void test_summary(void) {
  SessionRecord r[4] = {rec(20261220, 1946, 40, 44, "A"), rec(20261219, 2110, 72, 47, "A"),
                        rec(20261218, 1002, 15, 58, "A"), rec(20261101, 900, 30, 91, "B")};
  r[0].freezes = 0;
  r[1].freezes = 2;
  r[2].freezes = 1;
  r[3].freezes = 6;
  r[2].shown_x10 = 588;
  SessionSummary s = session_history_summary(r, 4, 20261220, 30);
  assert(s.count == 3 && s.minutes == 127);
  assert(s.delay_ms_median == 47);
  assert(s.freezes_per_hour_x10 == 14); /* 3 freezes in 127 min = 1.4 an hour */
  assert(s.shown_x10_avg == (594 * 40 + 594 * 72 + 588 * 15) / 127);
  SessionSummary none = session_history_summary(r, 0, 20261220, 30);
  assert(none.count == 0 && none.delay_ms_median == 0 && none.shown_x10_avg == 0);
}

int main(void) {
  test_roundtrip_newest_first();
  test_trim_keeps_newest();
  test_bad_lines_skipped();
  test_days_between();
  test_summary();
  printf("session_history_tests: all passed\n");
  return 0;
}
