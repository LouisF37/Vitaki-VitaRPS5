// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for vita/src/late_link.c (VitaPlay 0.1.35): how far behind the console the stream
// arrives. Run with ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "late_link.h"

/* A made-up stream: at each second, how late the picture and the sound are, and how many pictures
 * the console never made. */
typedef struct {
  LateLink link;
  uint64_t now_us;
  uint64_t start_us;
  uint32_t skipped;
} Stream;

static void begin(Stream *s) {
  late_link_reset(&s->link);
  s->start_us = s->now_us = 5000000;
  s->skipped = 0;
}

static uint32_t second(Stream *s, uint32_t picture_late_ms, uint32_t sound_late_ms) {
  s->now_us += 1000000;
  const uint64_t t = s->now_us - s->start_us;
  const LateLinkSample sample = {
      .now_us = s->now_us,
      .has_picture = true,
      .picture = (uint16_t)(65000 + (t - picture_late_ms * 1000ull) * 60 / 1001000 - s->skipped),
      .fps = 60,
      .has_sound = true,
      .sound = (uint16_t)(65500 + (t - sound_late_ms * 1000ull) / 10000),
      .sound_us = 10000,
  };
  return late_link_second(&s->link, &sample);
}

/* catches: a clean stream called late, over the wrap of both counters too. */
static void test_a_clean_stream(void) {
  Stream s;
  begin(&s);
  for (int i = 0; i < 1500; i++) {
    assert(second(&s, 5 + i % 3, 8) < 40);
    assert(!late_link_should_act(&s.link));
  }
  assert(!late_link_in_trouble(&s.link, s.now_us, 1000000000));
}

/* The stall of 30/12/2026: both fall behind, for 15 s, up to seven seconds. */
static void test_a_stall(void) {
  Stream s;
  begin(&s);
  for (int i = 0; i < 60; i++)
    second(&s, 5, 5);
  uint32_t last = 0;
  int acted = 0;
  for (int i = 1; i <= 14; i++) {
    last = second(&s, 500u * i, 450u * i);
    if (!acted && late_link_should_act(&s.link))
      acted = i;
  }
  assert(last > 6200 && last < 6400); /* the lesser of the two */
  assert(acted == 4);                 /* 1 350 ms, then 1 800 */
  assert(late_link_in_trouble(&s.link, s.now_us, 1000000));
  /* It drains: no longer acts, and the trouble is remembered a while. */
  assert(second(&s, 10, 10) < 40);
  assert(!late_link_should_act(&s.link));
  for (int i = 0; i < 9; i++)
    second(&s, 5, 5);
  assert(late_link_in_trouble(&s.link, s.now_us, 12000000));
  assert(!late_link_in_trouble(&s.link, s.now_us, 5000000));
}

/* catches: a loading screen (pictures the console never made) taken for a slow network. */
static void test_skipped_pictures(void) {
  Stream s;
  begin(&s);
  for (int i = 0; i < 30; i++)
    second(&s, 5, 5);
  for (int i = 0; i < 40; i++) {
    s.skipped += 40;
    assert(second(&s, 5, 5) < 40);
  }
}

/* catches: acting when nothing arrives any more: a dead link is not a late one. */
static void test_a_dead_link(void) {
  Stream s;
  begin(&s);
  for (int i = 0; i < 30; i++)
    second(&s, 5, 5);
  for (uint32_t i = 1; i <= 10; i++)
    second(&s, 5 + 1000 * i, 5 + 1000 * i);
  assert(s.link.late_ms > 9000 && !s.link.moved && !late_link_should_act(&s.link));
}

/* catches: a stream called late for ever after a soft restart, whose console counts from zero again,
 * before the middle of the counters' range or after it; and one that came again taken for that. */
static void test_a_soft_restart(void) {
  static const uint16_t FROM[] = {9000, 40000, 65000};
  for (int i = 0; i < 3; i++) {
    LateLink l;
    late_link_reset(&l);
    LateLinkSample s = {.has_picture = true, .picture = FROM[i], .fps = 60, .has_sound = true,
                        .sound = (uint16_t)(FROM[i] + 300), .sound_us = 10000};
    for (int t = 0; t < 40; t++) {
      s.now_us += 1000000, s.picture += 60, s.sound += 100;
      late_link_second(&l, &s);
    }
    s.picture = s.sound = 0;
    for (int t = 0; t < 120; t++) {
      s.now_us += 1000000, s.picture += 60, s.sound += 100;
      assert(late_link_second(&l, &s) < 100 && !late_link_should_act(&l));
    }
    s.now_us += 1000000, s.picture -= 2, s.sound += 100;
    assert(late_link_second(&l, &s) < 100 && l.seconds == 121);
  }
}

/* catches: a decision in the first seconds, or with the sound or the picture missing. */
static void test_what_is_not_known(void) {
  Stream s;
  begin(&s);
  for (int i = 0; i < LATE_LINK_SETTLE_SECONDS; i++)
    assert(second(&s, (uint32_t)i * 300, (uint32_t)i * 300) == 0);
  late_link_reset(&s.link);
  LateLinkSample sample = {.has_picture = true, .fps = 60};
  for (int i = 0; i < 40; i++) {
    sample.now_us += 1000000;
    sample.picture += 20; /* a third of what is due, no sound */
    assert(late_link_second(&s.link, &sample) == 0);
  }
  sample = (LateLinkSample){.now_us = 1};
  assert(late_link_second(&s.link, &sample) == 0);
}

int main(void) {
  test_a_clean_stream();
  test_a_stall();
  test_skipped_pictures();
  test_a_dead_link();
  test_a_soft_restart();
  test_what_is_not_known();
  printf("late_link_tests: all passed\n");
  return 0;
}
