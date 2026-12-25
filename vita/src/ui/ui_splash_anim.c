/**
 * @file ui_splash_anim.c
 * @brief VitaPlay start-up animation timeline (see ui_splash_anim.h)
 */

#include "ui/ui_splash_anim.h"

#include <math.h>

static float clamp01(float x) {
  return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x);
}

/* Linear 0..1 over [@a, @a + @d]. */
static float lin(float t, float a, float d) {
  return clamp01((t - a) / d);
}

/* Ease-out cubic over [@a, @a + @d]. */
static float seg(float t, float a, float d) {
  const float x = lin(t, a, d);
  const float u = 1.0f - x;
  return 1.0f - u * u * u;
}

SplashFrame splash_anim_at(float t, float fly_t) {
  SplashFrame f;
  f.trace = lin(t, 50.0f, 300.0f);
  f.fill = lin(t, 350.0f, 80.0f);
  f.outline = (t >= 50.0f ? 1.0f : 0.0f) * (1.0f - f.fill);
  f.wave = seg(t, 430.0f, 150.0f);
  const float w = seg(t, 500.0f, 200.0f);
  f.word = w;
  f.word_rise = 8.0f * (1.0f - w);
  f.bar = lin(t, SPLASH_ANIM_INTRO_MS, 200.0f);
  f.bar_phase =
      t >= SPLASH_ANIM_INTRO_MS ? fmodf((t - SPLASH_ANIM_INTRO_MS) / 1100.0f, 1.0f) : 0.0f;
  f.fly = 0.0f;
  if (fly_t >= 0.0f) {
    f.fly = seg(fly_t, 0.0f, SPLASH_ANIM_FLY_MS);
    /* The word and the bar leave quickly; the mark keeps flying. */
    f.word *= 1.0f - lin(fly_t, 0.0f, 150.0f);
    f.bar *= 1.0f - lin(fly_t, 0.0f, 200.0f);
    /* A skip before the intro finished completes it at once. */
    f.trace = 1.0f;
    f.fill = 1.0f;
    f.outline = 0.0f;
    f.wave = 1.0f;
  }
  return f;
}

/* The mark path of the top bar's mark (100 x 100 box):
 * M30,15 C25,12 22,14 22,19 V81 C22,86 25,88 30,85 L84,54 C89,51 89,49 84,46 Z */
typedef struct {
  float x, y;
} P;

static P cubic(P a, P b, P c, P d, float s) {
  const float u = 1.0f - s;
  P p = {u * u * u * a.x + 3 * u * u * s * b.x + 3 * u * s * s * c.x + s * s * s * d.x,
         u * u * u * a.y + 3 * u * u * s * b.y + 3 * u * s * s * c.y + s * s * s * d.y};
  return p;
}

void splash_mark_outline(float xs[SPLASH_MARK_POINTS], float ys[SPLASH_MARK_POINTS]) {
  /* Six pieces: corner, left edge, corner, lower edge, corner, upper edge; points shared out by
   * length so the trace runs at an even speed. */
  const P c1[4] = {{30, 15}, {25, 12}, {22, 14}, {22, 19}};
  const P c2[4] = {{22, 81}, {22, 86}, {25, 88}, {30, 85}};
  const P c3[4] = {{84, 54}, {89, 51}, {89, 49}, {84, 46}};
  const int corner = 4, left = 12, lower = 18, upper = 18; /* 3*4 + 12 + 18 + 18 = 60 */
  int n = 0;
  for (int i = 0; i < corner; i++) {
    P p = cubic(c1[0], c1[1], c1[2], c1[3], (float)i / corner);
    xs[n] = p.x;
    ys[n++] = p.y;
  }
  for (int i = 0; i < left; i++) {
    xs[n] = 22.0f;
    ys[n++] = 19.0f + (81.0f - 19.0f) * (float)i / left;
  }
  for (int i = 0; i < corner; i++) {
    P p = cubic(c2[0], c2[1], c2[2], c2[3], (float)i / corner);
    xs[n] = p.x;
    ys[n++] = p.y;
  }
  for (int i = 0; i < lower; i++) {
    const float s = (float)i / lower;
    xs[n] = 30.0f + (84.0f - 30.0f) * s;
    ys[n++] = 85.0f + (54.0f - 85.0f) * s;
  }
  for (int i = 0; i < corner; i++) {
    P p = cubic(c3[0], c3[1], c3[2], c3[3], (float)i / corner);
    xs[n] = p.x;
    ys[n++] = p.y;
  }
  for (int i = 0; i < upper && n < SPLASH_MARK_POINTS; i++) {
    const float s = (float)i / upper;
    xs[n] = 84.0f + (30.0f - 84.0f) * s;
    ys[n++] = 46.0f + (15.0f - 46.0f) * s;
  }
  /* close the loop and pad */
  while (n < SPLASH_MARK_POINTS) {
    xs[n] = 30.0f;
    ys[n++] = 15.0f;
  }
}
