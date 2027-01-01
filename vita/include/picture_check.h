// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/**
 * @file picture_check.h
 * @brief A look at a decoded picture: did the decoder fill it? (VitaPlay 0.1.38, streaming.md 23.3)
 *
 * What the decoder leaves untouched is zero in its own format, which comes out as one exact green.
 * The "Split picture" trial of 0.1.37 showed half a picture of it for half a minute and nothing in
 * the session log said so. A few rows are looked at, a few points in each: a row whose points all
 * have the very same empty green was not decoded. A game's grass or a green menu is not that even.
 *
 * Pure: no Vita call, tested in test/picture_check_tests.c.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define PICTURE_CHECK_ROWS 9u
#define PICTURE_CHECK_POINTS 8u
/** This many empty rows: the picture is not whole. */
#define PICTURE_CHECK_BAD_ROWS 2u

/** picture_check_empty_rows() - How many of PICTURE_CHECK_ROWS rows were not decoded. @pixels: red
 * in the low byte, @stride pixels from one line to the next. */
unsigned picture_check_empty_rows(const volatile uint32_t *pixels, uint32_t stride, uint32_t width,
                                  uint32_t height);

/** Pictures found not whole this close together: it is not an accident. */
#define PICTURE_ALARM_TIMES 3u
#define PICTURE_ALARM_US 2000000ull

typedef struct picture_alarm_t {
  uint64_t at_us[PICTURE_ALARM_TIMES];
  uint32_t count;
} PictureAlarm;

/** picture_alarm_note() - One more at @now_us. True: PICTURE_ALARM_TIMES of them within
 * PICTURE_ALARM_US; the count starts again. */
bool picture_alarm_note(PictureAlarm *a, uint64_t now_us);
