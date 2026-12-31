/**
 * @file session_history.c
 * @brief VitaPlay: the history of streams for Home's Sessions page (see session_history.h)
 */

#include "session_history.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LINE_MAX_LEN 200
#define TRIM_AT (SESSION_HISTORY_KEEP * 2)

static bool parse_line(const char *line, SessionRecord *r) {
  int consumed = 0;
  if (strncmp(line, "v2|", 3) == 0) {
    if (sscanf(line + 3, "%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%n", &r->date, &r->hhmm,
               &r->minutes, &r->delay_ms, &r->shown_x10, &r->freezes, &r->height, &r->fps,
               &r->rtt_ms, &r->start_kbps, &r->end_kbps, &r->cause, &r->internet,
               &consumed) != 13 ||
        consumed <= 0)
      return false;
  } else if (strncmp(line, "v1|", 3) == 0) {
    if (sscanf(line + 3, "%d|%d|%d|%d|%d|%d|%d|%d|%d|%n", &r->date, &r->hhmm, &r->minutes,
               &r->delay_ms, &r->shown_x10, &r->freezes, &r->height, &r->fps, &r->rtt_ms,
               &consumed) != 9 ||
        consumed <= 0)
      return false;
  } else {
    return false;
  }
  const char *name = line + 3 + consumed;
  size_t len = strcspn(name, "\r\n");
  if (len >= SESSION_NAME_MAX)
    len = SESSION_NAME_MAX - 1;
  memcpy(r->console, name, len);
  r->console[len] = '\0';
  return r->date > 19700101 && r->minutes >= 0;
}

static void format_line(char *out, size_t size, const SessionRecord *r) {
  char name[SESSION_NAME_MAX];
  size_t j = 0;
  for (size_t i = 0; r->console[i] && j + 1 < sizeof(name); i++) {
    char c = r->console[i];
    name[j++] = (c == '|' || c == '\n' || c == '\r') ? ' ' : c;
  }
  name[j] = '\0';
  snprintf(out, size, "v2|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%s\n", r->date, r->hhmm,
           r->minutes, r->delay_ms, r->shown_x10, r->freezes, r->height, r->fps, r->rtt_ms,
           r->start_kbps, r->end_kbps, r->cause, r->internet ? 1 : 0, name);
}

/* Reads every line of @path into @lines (at most @max, the newest kept). Returns the count. */
static int read_lines(const char *path, char (*lines)[LINE_MAX_LEN], int max, int *total) {
  *total = 0;
  FILE *f = fopen(path, "r");
  if (!f)
    return 0;
  char buf[LINE_MAX_LEN];
  int n = 0;
  while (fgets(buf, sizeof(buf), f)) {
    (*total)++;
    if (n < max) {
      memcpy(lines[n++], buf, sizeof(buf));
    } else {
      memmove(lines[0], lines[1], (size_t)(max - 1) * LINE_MAX_LEN);
      memcpy(lines[max - 1], buf, sizeof(buf));
    }
  }
  fclose(f);
  return n;
}

static volatile uint32_t s_changes = 0;

uint32_t session_history_changes(void) {
  return s_changes;
}

bool session_history_append(const char *path, const SessionRecord *r) {
  s_changes++;
  char line[LINE_MAX_LEN];
  format_line(line, sizeof(line), r);
  static char lines[TRIM_AT][LINE_MAX_LEN];
  int total = 0;
  int n = read_lines(path, lines, SESSION_HISTORY_KEEP, &total);
  if (total < TRIM_AT) {
    FILE *f = fopen(path, "a");
    if (!f)
      return false;
    bool ok = fputs(line, f) >= 0;
    ok = fclose(f) == 0 && ok;
    return ok;
  }
  /* Long: keep the newest SESSION_HISTORY_KEEP - 1 and the new one. */
  FILE *f = fopen(path, "w");
  if (!f)
    return false;
  bool ok = true;
  for (int i = n > SESSION_HISTORY_KEEP - 1 ? n - (SESSION_HISTORY_KEEP - 1) : 0; i < n; i++)
    ok = fputs(lines[i], f) >= 0 && ok;
  ok = fputs(line, f) >= 0 && ok;
  ok = fclose(f) == 0 && ok;
  return ok;
}

static bool same_record(const SessionRecord *a, const SessionRecord *b) {
  return a->date == b->date && a->hhmm == b->hhmm && a->minutes == b->minutes &&
         a->delay_ms == b->delay_ms && a->shown_x10 == b->shown_x10 && a->freezes == b->freezes &&
         a->height == b->height && a->fps == b->fps && a->rtt_ms == b->rtt_ms &&
         a->start_kbps == b->start_kbps && a->end_kbps == b->end_kbps && a->cause == b->cause &&
         a->internet == b->internet && strcmp(a->console, b->console) == 0;
}

bool session_history_remove(const char *path, const SessionRecord *r) {
  /* The file never holds more lines than this: session_history_append() shortens it. */
  static char lines[TRIM_AT][LINE_MAX_LEN];
  int total = 0;
  const int n = read_lines(path, lines, TRIM_AT, &total);
  int at = -1;
  for (int i = 0; i < n && at < 0; i++) {
    SessionRecord line;
    memset(&line, 0, sizeof(line));
    if (parse_line(lines[i], &line) && same_record(&line, r))
      at = i;
  }
  if (at < 0)
    return false;
  /* Whole in another file first: a write that fails leaves the history as it was. */
  char draft[256];
  snprintf(draft, sizeof(draft), "%s.tmp", path);
  FILE *f = fopen(draft, "w");
  if (!f)
    return false;
  bool ok = true;
  for (int i = 0; i < n; i++)
    if (i != at)
      ok = fputs(lines[i], f) >= 0 && ok;
  ok = fclose(f) == 0 && ok;
  /* The Vita does not rename over a file: the old one steps aside, and comes back if need be. */
  char old[256];
  snprintf(old, sizeof(old), "%s.old", path);
  if (ok) {
    remove(old);
    ok = rename(path, old) == 0;
    if (ok && rename(draft, path) != 0) {
      rename(old, path);
      ok = false;
    }
  }
  remove(ok ? old : draft);
  if (ok)
    s_changes++;
  return ok;
}

int session_history_load(const char *path, SessionRecord *out, int max) {
  static char lines[SESSION_HISTORY_KEEP * 2][LINE_MAX_LEN];
  int total = 0;
  int n = read_lines(path, lines, SESSION_HISTORY_KEEP * 2, &total);
  int count = 0;
  for (int i = n - 1; i >= 0 && count < max; i--) {
    SessionRecord r;
    memset(&r, 0, sizeof(r));
    if (parse_line(lines[i], &r))
      out[count++] = r;
  }
  return count;
}

/* Days since 1970-01-01 of a YYYYMMDD date (civil-from-days inverse, valid for any Gregorian). */
static long days_of(int date) {
  int y = date / 10000, m = (date / 100) % 100, d = date % 100;
  y -= m <= 2;
  const long era = (y >= 0 ? y : y - 399) / 400;
  const long yoe = y - era * 400;
  const long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

int session_history_days_between(int date_a, int date_b) {
  return (int)(days_of(date_b) - days_of(date_a));
}

static int cmp_int(const void *a, const void *b) {
  int x = *(const int *)a, y = *(const int *)b;
  return (x > y) - (x < y);
}

SessionSummary session_history_summary(const SessionRecord *r, int n, int today, int days) {
  SessionSummary s;
  memset(&s, 0, sizeof(s));
  int delays[SESSION_HISTORY_KEEP * 2];
  long shown_weighted = 0;
  int freezes = 0;
  for (int i = 0; i < n; i++) {
    const int age = session_history_days_between(r[i].date, today);
    if (age < 0 || age >= days)
      continue;
    if (s.count < (int)(sizeof(delays) / sizeof(delays[0])) && r[i].delay_ms > 0)
      delays[s.count] = r[i].delay_ms;
    else if (s.count < (int)(sizeof(delays) / sizeof(delays[0])))
      delays[s.count] = -1;
    s.count++;
    s.minutes += r[i].minutes;
    shown_weighted += (long)r[i].shown_x10 * r[i].minutes;
    freezes += r[i].freezes;
  }
  int k = 0;
  for (int i = 0; i < s.count && i < (int)(sizeof(delays) / sizeof(delays[0])); i++)
    if (delays[i] > 0)
      delays[k++] = delays[i];
  if (k > 0) {
    qsort(delays, (size_t)k, sizeof(int), cmp_int);
    s.delay_ms_median = (k % 2) ? delays[k / 2] : (delays[k / 2 - 1] + delays[k / 2]) / 2;
  }
  if (s.minutes > 0) {
    s.shown_x10_avg = (int)(shown_weighted / s.minutes);
    s.freezes_per_hour_x10 = (freezes * 600 + s.minutes / 2) / s.minutes;
  }
  return s;
}
