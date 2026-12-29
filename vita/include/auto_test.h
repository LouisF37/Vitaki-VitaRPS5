/**
 * @file auto_test.h
 * @brief The automatic test of an option while the player plays (VitaPlay 0.1.31; pure,
 * host-tested)
 *
 * What an A-B-A test asked of the player, the app does: the option chosen in Test options is off
 * for two minutes, on for two, off again, for half an hour, whatever connections break in between
 * (until 0.1.32 it was ten, ten and ten: a scene or an hour of the network weighed on one side
 * only). The seconds that follow a change or a connection do not count. auto_test_run.c feeds it
 * and changes the option; Home shows the result (ui_home_notice.c).
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define AUTO_TEST_PARTS 12 /* off, on, off, on... */
#define AUTO_TEST_PART_S 120
#define AUTO_TEST_SETTLE_S 15        /* not counted after a change */
#define AUTO_TEST_SETTLE_STREAM_S 60 /* nor after a connection: the console finds its bitrate */
#define AUTO_TEST_ENOUGH_S 240       /* each way, for a result */
#define AUTO_TEST_DELAY_MAX_MS 255

/** What a second of play measured. */
typedef struct {
  uint32_t delay_ms;
  uint32_t shown;   /* pictures */
  uint32_t target;  /* pictures a second asked for */
  uint32_t freezes; /* the stream's total so far */
  uint32_t acts;    /* how many times the option had something to do, the stream's total so far */
} AutoTestSecond;

/** The seconds spent with the option one way. */
typedef struct {
  uint32_t delay_hist[AUTO_TEST_DELAY_MAX_MS + 1];
  uint32_t seconds;
  uint64_t shown;  /* pictures */
  uint32_t uneven; /* seconds with more than one picture in twelve missing */
  uint32_t freezes;
  uint32_t acts;
} AutoTestSide;

typedef struct {
  bool running;
  int part;              /* even off, odd on; AUTO_TEST_PARTS once over */
  uint32_t part_s;       /* seconds counted in this part */
  uint32_t settle_s;     /* seconds still not counted */
  uint32_t freezes_seen; /* the stream's totals at the last second */
  uint32_t acts_seen;
  AutoTestSide side[2]; /* off, on */
} AutoTest;

typedef enum {
  AUTO_TEST_TOO_SHORT = 0,
  AUTO_TEST_SAME,
  AUTO_TEST_BETTER, /* on is better */
  AUTO_TEST_WORSE,
  AUTO_TEST_MIXED, /* better in one way, worse in another */
  AUTO_TEST_IDLE,  /* on, the option never had anything to do: nothing to conclude */
} AutoTestVerdict;

/** One way's figures; x10 are tenths. */
typedef struct {
  int minutes;
  int delay_ms;   /* median */
  int shown_x10;  /* pictures a second, average */
  int uneven_x10; /* uneven seconds in ten minutes */
  int freezes_x10;
  int acts;
} AutoTestFigures;

typedef struct {
  AutoTestVerdict verdict;
  AutoTestFigures off, on;
} AutoTestResult;

/** auto_test_start() - A new test, its first part (off) about to begin. */
void auto_test_start(AutoTest *t);

/** auto_test_wants_on() - Whether the option must be on now. */
bool auto_test_wants_on(const AutoTest *t);

/** auto_test_stream_started() - A connection began, or began again: its first minute is not
 * counted and its totals start from zero. */
void auto_test_stream_started(AutoTest *t);

/** auto_test_second() - A second of play. Returns true when a part has just ended
 * (auto_test_wants_on() has changed, or the test is over). */
bool auto_test_second(AutoTest *t, const AutoTestSecond *second);

/** auto_test_over() - Every part is done. */
static inline bool auto_test_over(const AutoTest *t) {
  return t->part >= AUTO_TEST_PARTS;
}

/** auto_test_minutes_left() - Minutes of play until the end, rounded up. */
int auto_test_minutes_left(const AutoTest *t);

/** auto_test_result() - What the test says. @changes_rate: the option shows fewer pictures on
 * purpose (Skip repeated pictures), so their number is given but not judged. */
AutoTestResult auto_test_result(const AutoTest *t, bool changes_rate);
