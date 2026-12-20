/**
 * @file ui_bg_scenes.c
 * @brief VitaPlay backgrounds Lumiere, Halo, Swell and Crest (see ui_bg_scenes.h)
 *
 * Every shape is a triangle list or strip with per-vertex colours, so gradients come from
 * colour interpolation: linear gradients are a grid (exact inside one stop segment), radial ones
 * a fan whose rim is transparent, soft glows a band of rows across a curve with the alpha of each
 * row (a Gaussian sampled at a few offsets), and thin lines a band with transparent outer rows
 * (anti-aliasing without MSAA). Strips of one band are joined with degenerate triangles, so a
 * band is one draw. No allocation: the point buffers are static and the mesh is the caller's.
 */

#include "ui/ui_bg_scenes.h"

#include <math.h>
#include <string.h>

#define SCREEN_W 960.0f
#define SCREEN_H 544.0f
#define TWO_PI 6.2831853f
#define MAX_POINTS 160

typedef struct {
  float r, g, b; /* 0..255 */
  float a;       /* 0..1 */
} Col;

static Col col(float r, float g, float b, float a) {
  Col c = {r, g, b, a};
  return c;
}

static Col hex(uint32_t rgb, float a) {
  return col((float)((rgb >> 16) & 0xFF), (float)((rgb >> 8) & 0xFF), (float)(rgb & 0xFF), a);
}

static Col mix(Col p, Col q, float k) {
  return col(p.r + (q.r - p.r) * k, p.g + (q.g - p.g) * k, p.b + (q.b - p.b) * k,
             p.a + (q.a - p.a) * k);
}

static Col with_a(Col c, float a) {
  c.a = a;
  return c;
}

static uint8_t byte_of(float v) {
  if (v <= 0.0f)
    return 0;
  if (v >= 255.0f)
    return 255;
  return (uint8_t)(v + 0.5f);
}

static uint32_t pack(Col c) {
  return ui_bg_rgba(byte_of(c.r), byte_of(c.g), byte_of(c.b), byte_of(c.a * 255.0f));
}

/* ---------------------------------------------------------------------------
 * Mesh building: a draw is opened, filled, then closed; one that does not fit is dropped whole.
 * --------------------------------------------------------------------------- */

static uint32_t s_draw_first;
static float s_z;

static void draw_open(UiBgMesh *m) {
  s_draw_first = m->nv;
}

static void put(UiBgMesh *m, float x, float y, Col c) {
  if (m->nv >= UI_BG_MESH_MAX_VERTS) {
    m->overflow = true;
    return;
  }
  UiBgVertex *v = &m->v[m->nv++];
  v->x = x;
  v->y = y;
  v->z = s_z;
  v->color = pack(c);
}

static void draw_close(UiBgMesh *m, UiBgDrawMode mode) {
  uint32_t count = m->nv - s_draw_first;
  if (m->overflow || m->nd >= UI_BG_MESH_MAX_DRAWS || count == 0) {
    if (m->nd >= UI_BG_MESH_MAX_DRAWS)
      m->overflow = true;
    m->nv = s_draw_first;
    return;
  }
  UiBgDraw *d = &m->d[m->nd++];
  d->mode = mode;
  d->first = (uint16_t)s_draw_first;
  d->count = (uint16_t)count;
}

/* Repeats the last vertex: with put() of the next strip's first vertex twice, it joins two strips
 * by degenerate triangles. */
static void strip_break(UiBgMesh *m) {
  if (m->nv > s_draw_first && m->nv < UI_BG_MESH_MAX_VERTS) {
    m->v[m->nv] = m->v[m->nv - 1];
    m->nv++;
  } else if (m->nv >= UI_BG_MESH_MAX_VERTS) {
    m->overflow = true;
  }
}

/* ---------------------------------------------------------------------------
 * Gradients
 * --------------------------------------------------------------------------- */

typedef struct {
  float pos;
  Col c;
} Stop;

static Col stops_at(const Stop *s, int n, float t) {
  if (t <= s[0].pos)
    return s[0].c;
  for (int i = 1; i < n; i++) {
    if (t <= s[i].pos) {
      float k = (t - s[i - 1].pos) / (s[i].pos - s[i - 1].pos);
      return mix(s[i - 1].c, s[i].c, k);
    }
  }
  return s[n - 1].c;
}

/* A linear gradient over the whole screen along the line (x0, y0) -> (x1, y1), as a grid of
 * @cols x @rows quads (triangles). */
static void linear_screen(UiBgMesh *m, float x0, float y0, float x1, float y1, const Stop *s, int n,
                          int cols, int rows) {
  const float dx = x1 - x0, dy = y1 - y0;
  const float len2 = dx * dx + dy * dy;
  draw_open(m);
  for (int j = 0; j < rows; j++) {
    for (int i = 0; i < cols; i++) {
      float xs[2] = {SCREEN_W * i / cols, SCREEN_W * (i + 1) / cols};
      float ys[2] = {SCREEN_H * j / rows, SCREEN_H * (j + 1) / rows};
      Col c[2][2];
      for (int a = 0; a < 2; a++)
        for (int b = 0; b < 2; b++)
          c[a][b] = stops_at(s, n, ((xs[a] - x0) * dx + (ys[b] - y0) * dy) / len2);
      put(m, xs[0], ys[0], c[0][0]);
      put(m, xs[1], ys[0], c[1][0]);
      put(m, xs[0], ys[1], c[0][1]);
      put(m, xs[1], ys[0], c[1][0]);
      put(m, xs[1], ys[1], c[1][1]);
      put(m, xs[0], ys[1], c[0][1]);
    }
  }
  draw_close(m, UI_BG_DRAW_TRIANGLES);
}

/* The gradient line of a CSS linear-gradient(@deg) over the screen. */
static void css_angle_line(float deg, float *x0, float *y0, float *x1, float *y1) {
  const float r = deg * TWO_PI / 360.0f;
  const float dx = sinf(r), dy = -cosf(r);
  const float len = fabsf(SCREEN_W * dx) + fabsf(SCREEN_H * dy);
  *x0 = SCREEN_W / 2 - dx * len / 2;
  *y0 = SCREEN_H / 2 - dy * len / 2;
  *x1 = SCREEN_W / 2 + dx * len / 2;
  *y1 = SCREEN_H / 2 + dy * len / 2;
}

/* An elliptic radial glow: @c at the centre, transparent at @edge times the radii. */
static void radial(UiBgMesh *m, float cx, float cy, float rx, float ry, Col c, float edge,
                   int segments) {
  draw_open(m);
  const Col rim = with_a(c, 0.0f);
  for (int i = 0; i < segments; i++) {
    float a0 = TWO_PI * i / segments, a1 = TWO_PI * (i + 1) / segments;
    put(m, cx, cy, c);
    put(m, cx + cosf(a0) * rx * edge, cy + sinf(a0) * ry * edge, rim);
    put(m, cx + cosf(a1) * rx * edge, cy + sinf(a1) * ry * edge, rim);
  }
  draw_close(m, UI_BG_DRAW_TRIANGLES);
}

static void solid_screen(UiBgMesh *m, Col c) {
  draw_open(m);
  put(m, 0, 0, c);
  put(m, SCREEN_W, 0, c);
  put(m, 0, SCREEN_H, c);
  put(m, SCREEN_W, SCREEN_H, c);
  draw_close(m, UI_BG_DRAW_STRIP);
}

/* ---------------------------------------------------------------------------
 * Curves and bands
 * --------------------------------------------------------------------------- */

static float s_px[MAX_POINTS], s_py[MAX_POINTS], s_nx[MAX_POINTS], s_ny[MAX_POINTS];
static Col s_pc[MAX_POINTS]; /* per-point colour of a band */
static int s_n;

static void bezier(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3,
                   int n) {
  s_n = n;
  for (int i = 0; i < n; i++) {
    float s = (float)i / (float)(n - 1), u = 1.0f - s;
    s_px[i] = u * u * u * x0 + 3 * u * u * s * x1 + 3 * u * s * s * x2 + s * s * s * x3;
    s_py[i] = u * u * u * y0 + 3 * u * u * s * y1 + 3 * u * s * s * y2 + s * s * s * y3;
  }
}

/* Unit normals of the current points (left of the direction of travel). */
static void normals(void) {
  for (int i = 0; i < s_n; i++) {
    int a = i > 0 ? i - 1 : i, b = i < s_n - 1 ? i + 1 : i;
    float dx = s_px[b] - s_px[a], dy = s_py[b] - s_py[a];
    float l = sqrtf(dx * dx + dy * dy);
    if (l < 1e-6f)
      l = 1.0f;
    s_nx[i] = -dy / l;
    s_ny[i] = dx / l;
  }
}

static void points_colour(Col c) {
  for (int i = 0; i < s_n; i++)
    s_pc[i] = c;
}

/* A band across the current points: rows at the lateral @offs (pixels along the normal), each
 * row's alpha the point colour's alpha times @alphas. One draw. */
static void band(UiBgMesh *m, const float *offs, const float *alphas, int rows) {
  normals();
  draw_open(m);
  for (int k = 0; k + 1 < rows; k++) {
    for (int i = 0; i < s_n; i++) {
      Col c = s_pc[i];
      float o0 = offs[k], o1 = offs[k + 1];
      if (k > 0 && i == 0) /* join the previous strip */
        put(m, s_px[i] + s_nx[i] * o0, s_py[i] + s_ny[i] * o0, with_a(c, c.a * alphas[k]));
      put(m, s_px[i] + s_nx[i] * o0, s_py[i] + s_ny[i] * o0, with_a(c, c.a * alphas[k]));
      put(m, s_px[i] + s_nx[i] * o1, s_py[i] + s_ny[i] * o1, with_a(c, c.a * alphas[k + 1]));
    }
    if (k + 2 < rows)
      strip_break(m);
  }
  draw_close(m, UI_BG_DRAW_STRIP);
}

/* A thin anti-aliased line of @width pixels in the point colours. */
static void line(UiBgMesh *m, float width) {
  const float h = width * 0.5f;
  if (width < 1.5f) { /* thin: one bright centre row, so 2 strips instead of 3 */
    const float offs[3] = {-h - 0.7f, 0.0f, h + 0.7f};
    const float alphas[3] = {0.0f, 1.0f, 0.0f};
    band(m, offs, alphas, 3);
    return;
  }
  const float offs[4] = {-h - 0.8f, -h + 0.2f, h - 0.2f, h + 0.8f};
  const float alphas[4] = {0.0f, 1.0f, 1.0f, 0.0f};
  band(m, offs, alphas, 4);
}

/* A soft glow about @half_width pixels each side (a sampled Gaussian), peak = point alpha. */
static void glow(UiBgMesh *m, float half_width) {
  const float f[5] = {-1.0f, -0.45f, 0.0f, 0.45f, 1.0f};
  const float alphas[5] = {0.0f, 0.42f, 1.0f, 0.42f, 0.0f};
  float offs[5];
  for (int i = 0; i < 5; i++)
    offs[i] = f[i] * half_width;
  band(m, offs, alphas, 5);
}

/* The area between the current points and the vertical @to_y, rows at fractions @fr (0 = the
 * curve, 1 = @to_y) with the colours @rc. One draw. */
static void fill_down(UiBgMesh *m, float to_y, const float *fr, const Col *rc, int rows) {
  draw_open(m);
  for (int k = 0; k + 1 < rows; k++) {
    for (int i = 0; i < s_n; i++) {
      float y0 = s_py[i] + (to_y - s_py[i]) * fr[k];
      float y1 = s_py[i] + (to_y - s_py[i]) * fr[k + 1];
      if (k > 0 && i == 0)
        put(m, s_px[i], y0, rc[k]);
      put(m, s_px[i], y0, rc[k]);
      put(m, s_px[i], y1, rc[k + 1]);
    }
    if (k + 2 < rows)
      strip_break(m);
  }
  draw_close(m, UI_BG_DRAW_STRIP);
}

/* The area between the current points and the vertical line x = @to_x, in @c. */
static void fill_right(UiBgMesh *m, float to_x, Col c) {
  draw_open(m);
  for (int i = 0; i < s_n; i++) {
    put(m, s_px[i], s_py[i], c);
    put(m, to_x, s_py[i], c);
  }
  draw_close(m, UI_BG_DRAW_STRIP);
}

/* ---------------------------------------------------------------------------
 * Scenes
 * --------------------------------------------------------------------------- */

static Col accent_of(const UiBgParams *p, float a) {
  return col(p->accent[0], p->accent[1], p->accent[2], a);
}

static const Col WHITE = {255, 255, 255, 1};

float ui_bg_day_light(float hour) {
  float d = cosf(((hour - 13.0f) / 24.0f) * TWO_PI);
  return d > 0.0f ? d : 0.0f;
}

static void dark_diagonal(UiBgMesh *m, float x0, float y0, float x1, float y1) {
  const Stop s[3] = {{0.0f, hex(0x12151C, 1)}, {0.7f, hex(0x08090C, 1)}, {1.0f, hex(0x08090C, 1)}};
  linear_screen(m, x0, y0, x1, y1, s, 3, 8, 6);
}

/* Lumiere: a near-black diagonal, two faint panels on the right and one blue thread of light
 * (the PS5's light strip). It breathes and sways slowly. */
static void lumiere(UiBgMesh *m, const UiBgParams *p) {
  float x0, y0, x1, y1;
  css_angle_line(160.0f, &x0, &y0, &x1, &y1);
  dark_diagonal(m, x0, y0, x1, y1);
  const float sway = 10.0f * sinf(TWO_PI * p->t / 16.0f);
  const float breathe = 0.85f + 0.15f * sinf(TWO_PI * p->t / 7.0f);
  bezier(690, -20, 815 + sway, 118, 848 + sway, 330, 752, 564, 28);
  fill_right(m, 980, with_a(WHITE, 0.035f));
  bezier(772, -20, 884 + sway * 0.7f, 140, 904 + sway * 0.7f, 332, 834, 564, 28);
  fill_right(m, 980, with_a(WHITE, 0.03f));
  bezier(731, -20, 852 + sway, 128, 878 + sway, 332, 793, 564, 40);
  points_colour(accent_of(p, 0.14f * breathe));
  glow(m, 26.0f);
  points_colour(accent_of(p, 0.9f));
  line(m, 1.6f);
}

/* Halo: two soft clouds of the accent over near-black, drifting and breathing. */
static void halo(UiBgMesh *m, const UiBgParams *p) {
  solid_screen(m, hex(0x06080E, 1));
  const float breathe = 0.9f + 0.1f * sinf(TWO_PI * p->t / 9.0f);
  radial(m, 650 + 18 * sinf(TWO_PI * p->t / 23.0f), 190 + 12 * cosf(TWO_PI * p->t / 19.0f), 560,
         380, accent_of(p, 0.24f * breathe), 0.72f, 48);
  radial(m, 940 + 10 * sinf(TWO_PI * p->t / 29.0f), 560, 420, 260, accent_of(p, 0.10f * breathe),
         0.70f, 40);
}

/* Swell (Houle): four layered swells under a sky that is lighter by day, as the PS3 did. */
typedef struct {
  float y, a, k, w, p, c;
} SwellLayer;

static const SwellLayer SWELL_LAYERS[4] = {
    {318, 20, 0.0068f, 0.20f, 0.0f, 0.34f},
    {352, 26, 0.0054f, -0.16f, 1.7f, 0.26f},
    {392, 30, 0.0047f, 0.13f, 3.1f, 0.18f},
    {438, 24, 0.0061f, -0.11f, 4.4f, 0.11f},
};

static Col scale_rgb(Col c, float k) {
  return col(c.r * k, c.g * k, c.b * k, c.a);
}

static void swell(UiBgMesh *m, const UiBgParams *p) {
  const float day = ui_bg_day_light(p->hour);
  const Col a = accent_of(p, 1.0f);
  const Col sky_top = mix(col(8, 10, 18, 1), scale_rgb(a, 0.30f), day);
  const Col sky_bot = mix(col(16, 20, 32, 1), scale_rgb(a, 0.62f), day);
  const Stop sky[2] = {{0.0f, sky_top}, {1.0f, sky_bot}};
  linear_screen(m, 0, 0, 0, SCREEN_H, sky, 2, 1, 1);
  radial(m, 480, 330, 520, 520, with_a(mix(a, WHITE, 0.3f), 0.10f + 0.08f * day), 1.0f, 40);
  for (int l = 0; l < 4; l++) {
    const SwellLayer *L = &SWELL_LAYERS[l];
    s_n = 0;
    for (float x = -20; x <= 994.0f && s_n < MAX_POINTS; x += 14.0f) {
      s_px[s_n] = x;
      s_py[s_n] = L->y - 0.06f * x + L->a * sinf(L->k * x + L->w * p->t + L->p) +
                  9.0f * sinf(0.017f * x - 0.3f * p->t + L->p);
      s_n++;
    }
    float k = 1.0f - L->c * 2.2f;
    if (k < 0.0f)
      k = 0.0f;
    const Col tint = mix(mix(sky_bot, a, 0.55f), col(6, 8, 14, 1), k);
    /* The shadow the layer casts upwards (blur 26, offset -6 in the mock): a band from 32 px
     * above the edge (clear) to 2 px below it, which the layer then covers. */
    draw_open(m);
    for (int i = 0; i < s_n; i++) {
      put(m, s_px[i], s_py[i] - 32.0f, col(0, 0, 0, 0.0f));
      put(m, s_px[i], s_py[i] + 2.0f, col(0, 0, 0, 0.30f));
    }
    draw_close(m, UI_BG_DRAW_STRIP);
    const float fr[2] = {0.0f, 1.0f};
    const Col fc[2] = {tint, tint};
    fill_down(m, 560.0f, fr, fc, 2);
    points_colour(with_a(mix(a, WHITE, 0.5f), 0.14f + L->c * 0.5f));
    line(m, 1.2f);
  }
}

/* Crest (Crete): one crest line over a soft fill, with a light that travels along it. */
static float crest_y(float x, float t, float ph, float amp) {
  return 430.0f - 0.15f * x + amp * sinf(0.0058f * x + 0.3f * t + ph) +
         14.0f * sinf(0.017f * x - 0.5f * t + ph);
}

static float crest_fill_alpha(float y) {
  if (y <= 200.0f)
    return 0.20f;
  if (y <= 355.0f)
    return 0.20f - 0.15f * (y - 200.0f) / 155.0f;
  if (y <= 544.0f)
    return 0.05f - 0.05f * (y - 355.0f) / 189.0f;
  return 0.0f;
}

static void crest(UiBgMesh *m, const UiBgParams *p) {
  dark_diagonal(m, 0, 0, SCREEN_W, SCREEN_H);
  const Col a = accent_of(p, 1.0f);
  /* faint echo above */
  s_n = 0;
  for (float x = -20; x <= 988.0f && s_n < MAX_POINTS; x += 12.0f) {
    s_px[s_n] = x;
    s_py[s_n] = crest_y(x, p->t, 1.1f, 34.0f) - 26.0f;
    s_n++;
  }
  points_colour(with_a(a, 0.22f));
  line(m, 1.0f);
  /* the crest */
  s_n = 0;
  for (float x = -20; x <= 988.0f && s_n < MAX_POINTS; x += 12.0f) {
    s_px[s_n] = x;
    s_py[s_n] = crest_y(x, p->t, 0.0f, 42.0f);
    s_n++;
  }
  /* soft fill under it: rows at the crest, 40 % of the way down and the bottom */
  draw_open(m);
  const float fr[3] = {0.0f, 0.4f, 1.0f};
  for (int k = 0; k < 2; k++) {
    for (int i = 0; i < s_n; i++) {
      float y0 = s_py[i] + (SCREEN_H - s_py[i]) * fr[k];
      float y1 = s_py[i] + (SCREEN_H - s_py[i]) * fr[k + 1];
      if (k > 0 && i == 0)
        put(m, s_px[i], y0, with_a(a, crest_fill_alpha(y0)));
      put(m, s_px[i], y0, with_a(a, crest_fill_alpha(y0)));
      put(m, s_px[i], y1, with_a(a, crest_fill_alpha(y1)));
    }
    if (k == 0)
      strip_break(m);
  }
  draw_close(m, UI_BG_DRAW_STRIP);
  /* the light: a Gaussian 140 px wide crossing every 6 s */
  const float cycle = p->t / 6.0f - floorf(p->t / 6.0f);
  const float sx = cycle * 1300.0f - 170.0f;
  for (int i = 0; i < s_n; i++) {
    float d = (s_px[i] - sx) / 140.0f;
    float boost = expf(-d * d);
    s_pc[i] = with_a(a, 0.18f + 0.22f * boost);
  }
  glow(m, 14.0f);
  for (int i = 0; i < s_n; i++) {
    float d = (s_px[i] - sx) / 140.0f;
    float boost = expf(-d * d);
    s_pc[i] = with_a(mix(a, WHITE, 0.2f + 0.7f * boost), 0.55f + 0.45f * boost);
  }
  line(m, 2.0f);
}

void ui_bg_mesh_reset(UiBgMesh *mesh, float z) {
  mesh->nv = 0;
  mesh->nd = 0;
  mesh->overflow = false;
  s_z = z;
}

void ui_bg_stroke(UiBgMesh *mesh, const float *xs, const float *ys, int n, const uint8_t rgb[3],
                  float alpha, float width, float glow_half, float glow_alpha) {
  if (n < 2)
    return;
  s_n = n < MAX_POINTS ? n : MAX_POINTS;
  for (int i = 0; i < s_n; i++) {
    s_px[i] = xs[i];
    s_py[i] = ys[i];
  }
  if (glow_alpha > 0.0f && glow_half > 0.0f) {
    points_colour(col(rgb[0], rgb[1], rgb[2], glow_alpha));
    glow(mesh, glow_half);
  }
  points_colour(col(rgb[0], rgb[1], rgb[2], alpha));
  line(mesh, width);
}

void ui_bg_rect(UiBgMesh *mesh, float x, float y, float w, float h, const uint8_t rgb[3],
                float alpha) {
  const Col c = col(rgb[0], rgb[1], rgb[2], alpha);
  draw_open(mesh);
  put(mesh, x, y, c);
  put(mesh, x + w, y, c);
  put(mesh, x, y + h, c);
  put(mesh, x + w, y + h, c);
  draw_close(mesh, UI_BG_DRAW_STRIP);
}

void ui_bg_light_bar(UiBgMesh *mesh, float x, float y, float w, float h, float phase,
                     const uint8_t rgb[3], float alpha) {
  static const uint8_t WHITE_RGB[3] = {255, 255, 255};
  ui_bg_rect(mesh, x, y, w, h, WHITE_RGB, 0.10f * alpha);
  const float lw = 60.0f;
  float sx = x - lw + (w + lw) * phase;
  /* clip the light to the bar */
  const float l0 = sx < x ? x : sx;
  const float l2 = sx + lw > x + w ? x + w : sx + lw;
  if (l2 <= l0)
    return;
  const float mid = sx + lw / 2.0f;
  const Col edge = col(rgb[0], rgb[1], rgb[2], 0.0f);
  const Col peak = col(255, 255, 255, alpha);
  /* colour at a given x along the light: transparent accent at its ends, white in the middle */
  float xs[3] = {l0, mid < l0 ? l0 : (mid > l2 ? l2 : mid), l2};
  draw_open(mesh);
  for (int i = 0; i < 3; i++) {
    float k = 1.0f - fabsf(xs[i] - mid) / (lw / 2.0f);
    if (k < 0.0f)
      k = 0.0f;
    const Col c = mix(edge, peak, k);
    put(mesh, xs[i], y - 1.0f, c);
    put(mesh, xs[i], y + h + 1.0f, c);
  }
  draw_close(mesh, UI_BG_DRAW_STRIP);
}

void ui_bg_scene_build(UiBgMesh *mesh, UiBgScene scene, const UiBgParams *params) {
  ui_bg_mesh_reset(mesh, params->z);
  switch (scene) {
    case UI_BG_SCENE_HALO:
      halo(mesh, params);
      break;
    case UI_BG_SCENE_SWELL:
      swell(mesh, params);
      break;
    case UI_BG_SCENE_CREST:
      crest(mesh, params);
      break;
    case UI_BG_SCENE_LUMIERE:
    default:
      lumiere(mesh, params);
      break;
  }
}
