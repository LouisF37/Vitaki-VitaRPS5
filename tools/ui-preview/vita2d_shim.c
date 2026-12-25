/* Host preview: a software vita2d for rendering the VitaPlay UI to PNG on a PC.
 * Straight-alpha blending in sRGB space, bilinear texture sampling at pixel centres, as the
 * Vita's GPU does with LINEAR filters. Only what the UI uses is implemented. */
#include <math.h>
#include <png.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vita2d.h>

#define FB_W 960
#define FB_H 544

typedef struct {
  vita2d_texture base;
  int w, h, stride_px, bpp;
  SceGxmTextureFormat fmt;
  uint8_t *data;
  int linear;
} ShimTex;

static float fb[FB_H][FB_W][3];
static unsigned int clear_color = 0xFF000000u;
static int clip_on = 0, clip_x0 = 0, clip_y0 = 0, clip_x1 = FB_W, clip_y1 = FB_H;
static uint8_t pool[8 * 1024 * 1024];
static size_t pool_used = 0;
static int shim_draw_count = 0;
int shim_blind = 0; /* 1: count the draws, paint nothing (the random walk) */

int shim_draws(void) {
  return shim_draw_count;
}

static inline void blend(int x, int y, float r, float g, float b, float a) {
  if (x < 0 || y < 0 || x >= FB_W || y >= FB_H || a <= 0.0f)
    return;
  if (clip_on && (x < clip_x0 || x >= clip_x1 || y < clip_y0 || y >= clip_y1))
    return;
  if (a > 1.0f)
    a = 1.0f;
  float *p = fb[y][x];
  p[0] = r * a + p[0] * (1.0f - a);
  p[1] = g * a + p[1] * (1.0f - a);
  p[2] = b * a + p[2] * (1.0f - a);
}

static inline void unpack(unsigned int c, float *r, float *g, float *b, float *a) {
  *r = (float)(c & 0xFF) / 255.0f;
  *g = (float)((c >> 8) & 0xFF) / 255.0f;
  *b = (float)((c >> 16) & 0xFF) / 255.0f;
  *a = (float)((c >> 24) & 0xFF) / 255.0f;
}

int vita2d_init(void) {
  return 0;
}
int vita2d_init_advanced(unsigned int s) {
  (void)s;
  return 0;
}
int vita2d_init_advanced_with_msaa(unsigned int s, SceGxmMultisampleMode m) {
  (void)s;
  (void)m;
  return 0;
}
int vita2d_fini(void) {
  return 0;
}
void vita2d_wait_rendering_done(void) {}
void vita2d_set_clear_color(unsigned int c) {
  clear_color = c;
}
unsigned int vita2d_get_clear_color(void) {
  return clear_color;
}
void vita2d_clear_screen(void) {
  if (shim_blind) {
    shim_draw_count = 0;
    return;
  }
  float r, g, b, a;
  unpack(clear_color, &r, &g, &b, &a);
  for (int y = 0; y < FB_H; y++)
    for (int x = 0; x < FB_W; x++) {
      fb[y][x][0] = r;
      fb[y][x][1] = g;
      fb[y][x][2] = b;
    }
  shim_draw_count = 0;
}
void vita2d_swap_buffers(void) {}
void vita2d_start_drawing(void) {
  pool_used = 0;
}
void vita2d_start_drawing_advanced(vita2d_texture *t, unsigned int f) {
  (void)t;
  (void)f;
}
void vita2d_end_drawing(void) {}
int vita2d_common_dialog_update(void) {
  return 0;
}
void vita2d_set_vblank_wait(int e) {
  (void)e;
}
static uint32_t fake_fb[FB_W * FB_H];
void shim_fb_to_rgba(uint32_t *out);
void *vita2d_get_current_fb(void) {
  shim_fb_to_rgba(fake_fb);
  return fake_fb;
}
void vita2d_set_region_clip(SceGxmRegionClipMode mode, unsigned int x0, unsigned int y0,
                            unsigned int x1, unsigned int y1) {
  clip_on = mode != SCE_GXM_REGION_CLIP_NONE;
  clip_x0 = (int)x0;
  clip_y0 = (int)y0;
  clip_x1 = (int)x1 + 1;
  clip_y1 = (int)y1 + 1;
}
static int clip_enabled_flag = 0;
void vita2d_enable_clipping(void) {
  clip_enabled_flag = 1;
  clip_on = 1;
}
void vita2d_disable_clipping(void) {
  clip_enabled_flag = 0;
  clip_on = 0;
}
int vita2d_get_clipping_enabled(void) {
  return clip_enabled_flag;
}
void vita2d_set_clip_rectangle(int x0, int y0, int x1, int y1) {
  clip_x0 = x0;
  clip_y0 = y0;
  clip_x1 = x1;
  clip_y1 = y1;
}
void vita2d_get_clip_rectangle(int *x0, int *y0, int *x1, int *y1) {
  *x0 = clip_x0;
  *y0 = clip_y0;
  *x1 = clip_x1;
  *y1 = clip_y1;
}
void vita2d_set_blend_mode_add(int e) {
  (void)e;
}

void *vita2d_pool_malloc(unsigned int size) {
  return vita2d_pool_memalign(size, 16);
}
void *vita2d_pool_memalign(unsigned int size, unsigned int alignment) {
  size_t start = (pool_used + alignment - 1) / alignment * alignment;
  if (start + size > sizeof(pool))
    return NULL;
  pool_used = start + size;
  return pool + start;
}
unsigned int vita2d_pool_free_space(void) {
  return (unsigned int)(sizeof(pool) - pool_used);
}
void vita2d_pool_reset(void) {
  pool_used = 0;
}

void vita2d_draw_pixel(float x, float y, unsigned int color) {
  float r, g, b, a;
  unpack(color, &r, &g, &b, &a);
  blend((int)x, (int)y, r, g, b, a);
}

void vita2d_draw_rectangle(float x, float y, float w, float h, unsigned int color) {
  shim_draw_count++;
  if (shim_blind)
    return;
  float r, g, b, a;
  unpack(color, &r, &g, &b, &a);
  int x0 = (int)floorf(x + 0.5f), y0 = (int)floorf(y + 0.5f);
  int x1 = (int)floorf(x + w + 0.5f), y1 = (int)floorf(y + h + 0.5f);
  for (int py = y0; py < y1; py++)
    for (int px = x0; px < x1; px++)
      blend(px, py, r, g, b, a);
}

void vita2d_draw_line(float x0, float y0, float x1, float y1, unsigned int color) {
  shim_draw_count++;
  if (shim_blind)
    return;
  float r, g, b, a;
  unpack(color, &r, &g, &b, &a);
  float dx = x1 - x0, dy = y1 - y0;
  int n = (int)(fmaxf(fabsf(dx), fabsf(dy)) + 1.0f);
  int lx = -99999, ly = -99999;
  for (int i = 0; i <= n; i++) {
    int px = (int)floorf(x0 + dx * i / n), py = (int)floorf(y0 + dy * i / n);
    if (px == lx && py == ly)
      continue;
    blend(px, py, r, g, b, a);
    lx = px;
    ly = py;
  }
}

void vita2d_draw_fill_circle(float cx, float cy, float rad, unsigned int color) {
  shim_draw_count++;
  if (shim_blind)
    return;
  float r, g, b, a;
  unpack(color, &r, &g, &b, &a);
  for (int py = (int)(cy - rad - 1); py <= (int)(cy + rad + 1); py++)
    for (int px = (int)(cx - rad - 1); px <= (int)(cx + rad + 1); px++) {
      float d = sqrtf((px + 0.5f - cx) * (px + 0.5f - cx) + (py + 0.5f - cy) * (py + 0.5f - cy));
      float cov = rad + 0.5f - d;
      if (cov <= 0)
        continue;
      blend(px, py, r, g, b, a * (cov > 1 ? 1 : cov));
    }
}

static void tri(const vita2d_color_vertex *v0, const vita2d_color_vertex *v1,
                const vita2d_color_vertex *v2) {
  float minx = fminf(v0->x, fminf(v1->x, v2->x)), maxx = fmaxf(v0->x, fmaxf(v1->x, v2->x));
  float miny = fminf(v0->y, fminf(v1->y, v2->y)), maxy = fmaxf(v0->y, fmaxf(v1->y, v2->y));
  float area = (v1->x - v0->x) * (v2->y - v0->y) - (v2->x - v0->x) * (v1->y - v0->y);
  if (fabsf(area) < 1e-6f)
    return;
  float c[3][4];
  unpack(v0->color, &c[0][0], &c[0][1], &c[0][2], &c[0][3]);
  unpack(v1->color, &c[1][0], &c[1][1], &c[1][2], &c[1][3]);
  unpack(v2->color, &c[2][0], &c[2][1], &c[2][2], &c[2][3]);
  int x0 = (int)fmaxf(0, floorf(minx)), x1 = (int)fminf(FB_W - 1, ceilf(maxx));
  int y0 = (int)fmaxf(0, floorf(miny)), y1 = (int)fminf(FB_H - 1, ceilf(maxy));
  for (int py = y0; py <= y1; py++)
    for (int px = x0; px <= x1; px++) {
      float x = px + 0.5f, y = py + 0.5f;
      float w0 = ((v1->x - x) * (v2->y - y) - (v2->x - x) * (v1->y - y)) / area;
      float w1 = ((v2->x - x) * (v0->y - y) - (v0->x - x) * (v2->y - y)) / area;
      float w2 = 1.0f - w0 - w1;
      if (w0 < -1e-5f || w1 < -1e-5f || w2 < -1e-5f)
        continue;
      float r = w0 * c[0][0] + w1 * c[1][0] + w2 * c[2][0];
      float g = w0 * c[0][1] + w1 * c[1][1] + w2 * c[2][1];
      float b = w0 * c[0][2] + w1 * c[1][2] + w2 * c[2][2];
      float a = w0 * c[0][3] + w1 * c[1][3] + w2 * c[2][3];
      blend(px, py, r, g, b, a);
    }
}

/* A small mesh (a ring) rendered as the Vita's 4x MSAA would: per pixel, the share of 4 sample
 * points covered by any of its triangles, so shared edges leave no seam. */
static int inside(const vita2d_color_vertex *a, const vita2d_color_vertex *b,
                  const vita2d_color_vertex *c, float x, float y, float *w) {
  float area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
  if (fabsf(area) < 1e-6f)
    return 0;
  float w0 = ((b->x - x) * (c->y - y) - (c->x - x) * (b->y - y)) / area;
  float w1 = ((c->x - x) * (a->y - y) - (a->x - x) * (c->y - y)) / area;
  float w2 = 1.0f - w0 - w1;
  if (w0 < -1e-5f || w1 < -1e-5f || w2 < -1e-5f)
    return 0;
  if (w) {
    w[0] = w0;
    w[1] = w1;
    w[2] = w2;
  }
  return 1;
}

static void msaa_mesh(const vita2d_color_vertex *(*t)[3], int n) {
  float minx = 1e9f, miny = 1e9f, maxx = -1e9f, maxy = -1e9f;
  for (int i = 0; i < n; i++)
    for (int k = 0; k < 3; k++) {
      minx = fminf(minx, t[i][k]->x);
      maxx = fmaxf(maxx, t[i][k]->x);
      miny = fminf(miny, t[i][k]->y);
      maxy = fmaxf(maxy, t[i][k]->y);
    }
  static const float SX[4] = {0.375f, 0.875f, 0.125f, 0.625f};
  static const float SY[4] = {0.125f, 0.375f, 0.625f, 0.875f};
  int x0 = (int)fmaxf(0, floorf(minx)), x1 = (int)fminf(FB_W - 1, ceilf(maxx));
  int y0 = (int)fmaxf(0, floorf(miny)), y1 = (int)fminf(FB_H - 1, ceilf(maxy));
  for (int py = y0; py <= y1; py++)
    for (int px = x0; px <= x1; px++) {
      int cov = 0, first = -1;
      float w[3] = {0};
      for (int sidx = 0; sidx < 4; sidx++)
        for (int i = 0; i < n; i++)
          if (inside(t[i][0], t[i][1], t[i][2], px + SX[sidx], py + SY[sidx],
                     first < 0 ? w : NULL)) {
            cov++;
            if (first < 0)
              first = i;
            break;
          }
      if (!cov)
        continue;
      float c[3][4];
      for (int k = 0; k < 3; k++)
        unpack(t[first][k]->color, &c[k][0], &c[k][1], &c[k][2], &c[k][3]);
      float r = w[0] * c[0][0] + w[1] * c[1][0] + w[2] * c[2][0];
      float g = w[0] * c[0][1] + w[1] * c[1][1] + w[2] * c[2][1];
      float b = w[0] * c[0][2] + w[1] * c[1][2] + w[2] * c[2][2];
      float a = w[0] * c[0][3] + w[1] * c[1][3] + w[2] * c[2][3];
      blend(px, py, r, g, b, a * (float)cov / 4.0f);
    }
}

void vita2d_draw_array(SceGxmPrimitiveType mode, const vita2d_color_vertex *v, size_t count) {
  shim_draw_count++;
  if (shim_blind)
    return;
  float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
  for (size_t i = 0; i < count; i++) {
    bx0 = fminf(bx0, v[i].x);
    bx1 = fmaxf(bx1, v[i].x);
    by0 = fminf(by0, v[i].y);
    by1 = fmaxf(by1, v[i].y);
  }
  if (mode == SCE_GXM_PRIMITIVE_TRIANGLE_STRIP && count >= 3 && count - 2 <= 64 &&
      (bx1 - bx0) <= 64 && (by1 - by0) <= 64) {
    const vita2d_color_vertex *t[64][3];
    int n = 0;
    for (size_t i = 0; i + 2 < count; i++, n++) {
      t[n][0] = &v[i];
      t[n][1] = &v[i + 1];
      t[n][2] = &v[i + 2];
    }
    msaa_mesh(t, n);
    return;
  }
  if (mode == SCE_GXM_PRIMITIVE_TRIANGLES) {
    for (size_t i = 0; i + 2 < count; i += 3)
      tri(&v[i], &v[i + 1], &v[i + 2]);
  } else if (mode == SCE_GXM_PRIMITIVE_TRIANGLE_STRIP) {
    for (size_t i = 0; i + 2 < count; i++)
      tri(&v[i], &v[i + 1], &v[i + 2]);
  } else if (mode == SCE_GXM_PRIMITIVE_TRIANGLE_FAN) {
    for (size_t i = 1; i + 1 < count; i++)
      tri(&v[0], &v[i], &v[i + 1]);
  }
}

/* ---- textures ---- */
static int bpp_of(SceGxmTextureFormat f) {
  if (f == SCE_GXM_TEXTURE_FORMAT_U8_R111 || f == SCE_GXM_TEXTURE_FORMAT_U8_1RRR ||
      f == SCE_GXM_TEXTURE_FORMAT_U8_R000 || f == SCE_GXM_TEXTURE_FORMAT_U8_RRRR)
    return 1;
  return 4;
}

vita2d_texture *vita2d_create_empty_texture_format(unsigned int w, unsigned int h,
                                                   SceGxmTextureFormat format) {
  ShimTex *t = calloc(1, sizeof(ShimTex));
  t->w = (int)w;
  t->h = (int)h;
  t->fmt = format;
  t->bpp = bpp_of(format);
  t->stride_px = ((int)w + 7) & ~7;
  t->data = calloc((size_t)t->stride_px * h, (size_t)t->bpp);
  t->linear = 1;
  return &t->base;
}
vita2d_texture *vita2d_create_empty_texture(unsigned int w, unsigned int h) {
  return vita2d_create_empty_texture_format(w, h, SCE_GXM_TEXTURE_FORMAT_A8B8G8R8);
}
vita2d_texture *vita2d_create_empty_texture_rendertarget(unsigned int w, unsigned int h,
                                                         SceGxmTextureFormat f) {
  return vita2d_create_empty_texture_format(w, h, f);
}
void vita2d_free_texture(vita2d_texture *tex) {
  if (!tex)
    return;
  ShimTex *t = (ShimTex *)tex;
  free(t->data);
  free(t);
}
unsigned int vita2d_texture_get_width(const vita2d_texture *t) {
  return t ? ((const ShimTex *)t)->w : 0;
}
unsigned int vita2d_texture_get_height(const vita2d_texture *t) {
  return t ? ((const ShimTex *)t)->h : 0;
}
unsigned int vita2d_texture_get_stride(const vita2d_texture *t) {
  const ShimTex *s = (const ShimTex *)t;
  return (unsigned int)(s->stride_px * s->bpp);
}
SceGxmTextureFormat vita2d_texture_get_format(const vita2d_texture *t) {
  return ((const ShimTex *)t)->fmt;
}
void *vita2d_texture_get_datap(const vita2d_texture *t) {
  return ((const ShimTex *)t)->data;
}
void *vita2d_texture_get_palette(const vita2d_texture *t) {
  (void)t;
  return NULL;
}
SceGxmTextureFilter vita2d_texture_get_min_filter(const vita2d_texture *t) {
  (void)t;
  return SCE_GXM_TEXTURE_FILTER_LINEAR;
}
SceGxmTextureFilter vita2d_texture_get_mag_filter(const vita2d_texture *t) {
  (void)t;
  return SCE_GXM_TEXTURE_FILTER_LINEAR;
}
void vita2d_texture_set_filters(vita2d_texture *t, SceGxmTextureFilter a, SceGxmTextureFilter b) {
  ((ShimTex *)t)->linear =
      !(a == SCE_GXM_TEXTURE_FILTER_POINT && b == SCE_GXM_TEXTURE_FILTER_POINT);
}
void vita2d_texture_set_alloc_memblock_type(SceKernelMemBlockType type) {
  (void)type;
}

static inline void texel(const ShimTex *t, int x, int y, float out[4]) {
  if (x < 0 || y < 0 || x >= t->w || y >= t->h) {
    out[0] = out[1] = out[2] = out[3] = 0;
    return;
  }
  if (t->bpp == 1) {
    float v = t->data[y * t->stride_px + x] / 255.0f;
    out[0] = out[1] = out[2] = 1.0f;
    out[3] = v;
    return;
  }
  const uint8_t *p = &t->data[(y * t->stride_px + x) * 4];
  out[0] = p[0] / 255.0f;
  out[1] = p[1] / 255.0f;
  out[2] = p[2] / 255.0f;
  out[3] = p[3] / 255.0f;
}

/* Bilinear with clamp-to-edge inside the part rectangle (the GPU clamps to the texture; parts of
 * an atlas have transparent padding). */
static void sample(const ShimTex *t, float u, float v, int px0, int py0, int px1, int py1,
                   float out[4]) {
  if (!t->linear) {
    int x = (int)floorf(u), y = (int)floorf(v);
    if (x < px0)
      x = px0;
    if (y < py0)
      y = py0;
    if (x >= px1)
      x = px1 - 1;
    if (y >= py1)
      y = py1 - 1;
    texel(t, x, y, out);
    return;
  }
  u -= 0.5f;
  v -= 0.5f;
  int x = (int)floorf(u), y = (int)floorf(v);
  float fx = u - x, fy = v - y;
  float c[4][4];
  int xs[2] = {x, x + 1}, ys[2] = {y, y + 1};
  for (int j = 0; j < 2; j++)
    for (int i = 0; i < 2; i++) {
      int sx = xs[i], sy = ys[j];
      if (sx < px0)
        sx = px0;
      if (sy < py0)
        sy = py0;
      if (sx >= px1)
        sx = px1 - 1;
      if (sy >= py1)
        sy = py1 - 1;
      texel(t, sx, sy, c[j * 2 + i]);
    }
  for (int k = 0; k < 4; k++) {
    /* premultiply for the filter, as the GPU filters each channel; vita2d textures are straight
     * alpha, so filter straight channels as the hardware does */
    float top = c[0][k] * (1 - fx) + c[1][k] * fx;
    float bot = c[2][k] * (1 - fx) + c[3][k] * fx;
    out[k] = top * (1 - fy) + bot * fy;
  }
}

static void draw_part(const vita2d_texture *tex, float x, float y, float tx, float ty, float tw,
                      float th, float sx, float sy, unsigned int tint) {
  if (!tex)
    return;
  shim_draw_count++;
  if (shim_blind)
    return;
  const ShimTex *t = (const ShimTex *)tex;
  float tr, tg, tb, ta;
  unpack(tint, &tr, &tg, &tb, &ta);
  float dw = tw * sx, dh = th * sy;
  if (dw < 0) {
    x += dw;
    dw = -dw;
  }
  if (dh < 0) {
    y += dh;
    dh = -dh;
  }
  int x0 = (int)floorf(x), y0 = (int)floorf(y);
  int x1 = (int)ceilf(x + dw), y1 = (int)ceilf(y + dh);
  int px0 = (int)tx, py0 = (int)ty, px1 = (int)(tx + tw), py1 = (int)(ty + th);
  for (int py = y0; py < y1; py++) {
    float cy = py + 0.5f;
    if (cy < y || cy >= y + dh)
      continue;
    float v = ty + (cy - y) / fabsf(sy);
    for (int px = x0; px < x1; px++) {
      float cx = px + 0.5f;
      if (cx < x || cx >= x + dw)
        continue;
      float u = tx + (cx - x) / fabsf(sx);
      float s[4];
      sample(t, u, v, px0, py0, px1, py1, s);
      blend(px, py, s[0] * tr, s[1] * tg, s[2] * tb, s[3] * ta);
    }
  }
}

void vita2d_draw_texture(const vita2d_texture *t, float x, float y) {
  draw_part(t, x, y, 0, 0, vita2d_texture_get_width(t), vita2d_texture_get_height(t), 1, 1,
            0xFFFFFFFFu);
}
void vita2d_draw_texture_scale(const vita2d_texture *t, float x, float y, float sx, float sy) {
  draw_part(t, x, y, 0, 0, vita2d_texture_get_width(t), vita2d_texture_get_height(t), sx, sy,
            0xFFFFFFFFu);
}
void vita2d_draw_texture_part(const vita2d_texture *t, float x, float y, float tx, float ty,
                              float tw, float th) {
  draw_part(t, x, y, tx, ty, tw, th, 1, 1, 0xFFFFFFFFu);
}
void vita2d_draw_texture_part_scale(const vita2d_texture *t, float x, float y, float tx, float ty,
                                    float tw, float th, float sx, float sy) {
  draw_part(t, x, y, tx, ty, tw, th, sx, sy, 0xFFFFFFFFu);
}
void vita2d_draw_texture_tint(const vita2d_texture *t, float x, float y, unsigned int c) {
  draw_part(t, x, y, 0, 0, vita2d_texture_get_width(t), vita2d_texture_get_height(t), 1, 1, c);
}
void vita2d_draw_texture_tint_scale(const vita2d_texture *t, float x, float y, float sx, float sy,
                                    unsigned int c) {
  draw_part(t, x, y, 0, 0, vita2d_texture_get_width(t), vita2d_texture_get_height(t), sx, sy, c);
}
void vita2d_draw_texture_tint_part(const vita2d_texture *t, float x, float y, float tx, float ty,
                                   float tw, float th, unsigned int c) {
  draw_part(t, x, y, tx, ty, tw, th, 1, 1, c);
}
void vita2d_draw_texture_tint_part_scale(const vita2d_texture *t, float x, float y, float tx,
                                         float ty, float tw, float th, float sx, float sy,
                                         unsigned int c) {
  draw_part(t, x, y, tx, ty, tw, th, sx, sy, c);
}
/* rotation: drawn unrotated (the UI rotates only the splash ribbon) */
void vita2d_draw_texture_rotate(const vita2d_texture *t, float x, float y, float rad) {
  (void)rad;
  float w = vita2d_texture_get_width(t), h = vita2d_texture_get_height(t);
  draw_part(t, x - w / 2, y - h / 2, 0, 0, w, h, 1, 1, 0xFFFFFFFFu);
}
void vita2d_draw_texture_tint_scale_rotate(const vita2d_texture *t, float x, float y, float sx,
                                           float sy, float rad, unsigned int c) {
  (void)rad;
  float w = vita2d_texture_get_width(t) * sx, h = vita2d_texture_get_height(t) * sy;
  draw_part(t, x - w / 2, y - h / 2, 0, 0, vita2d_texture_get_width(t),
            vita2d_texture_get_height(t), sx, sy, c);
}
void vita2d_draw_texture_scale_rotate(const vita2d_texture *t, float x, float y, float sx, float sy,
                                      float rad) {
  vita2d_draw_texture_tint_scale_rotate(t, x, y, sx, sy, rad, 0xFFFFFFFFu);
}
void vita2d_draw_texture_tint_rotate(const vita2d_texture *t, float x, float y, float rad,
                                     unsigned int c) {
  vita2d_draw_texture_tint_scale_rotate(t, x, y, 1, 1, rad, c);
}
void vita2d_draw_texture_part_tint_scale_rotate(const vita2d_texture *t, float x, float y, float tx,
                                                float ty, float tw, float th, float sx, float sy,
                                                float rad, unsigned int c) {
  (void)rad;
  draw_part(t, x - tw * sx / 2, y - th * sy / 2, tx, ty, tw, th, sx, sy, c);
}

/* ---- PNG ---- */
static vita2d_texture *png_from_rows(png_structp png, png_infop info) {
  png_read_info(png, info);
  png_uint_32 w = png_get_image_width(png, info), h = png_get_image_height(png, info);
  int ct = png_get_color_type(png, info), bd = png_get_bit_depth(png, info);
  if (bd == 16)
    png_set_strip_16(png);
  if (ct == PNG_COLOR_TYPE_PALETTE)
    png_set_palette_to_rgb(png);
  if (ct == PNG_COLOR_TYPE_GRAY && bd < 8)
    png_set_expand_gray_1_2_4_to_8(png);
  if (png_get_valid(png, info, PNG_INFO_tRNS))
    png_set_tRNS_to_alpha(png);
  if (ct == PNG_COLOR_TYPE_RGB || ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_PALETTE)
    png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
  if (ct == PNG_COLOR_TYPE_GRAY || ct == PNG_COLOR_TYPE_GRAY_ALPHA)
    png_set_gray_to_rgb(png);
  png_read_update_info(png, info);
  vita2d_texture *tex = vita2d_create_empty_texture(w, h);
  ShimTex *t = (ShimTex *)tex;
  png_bytep *rows = malloc(sizeof(png_bytep) * h);
  for (png_uint_32 y = 0; y < h; y++)
    rows[y] = t->data + (size_t)y * t->stride_px * 4;
  png_read_image(png, rows);
  free(rows);
  return tex;
}

vita2d_texture *vita2d_load_PNG_file(const char *filename) {
  FILE *f = fopen(filename, "rb");
  if (!f) {
    fprintf(stderr, "[shim] PNG not found: %s\n", filename);
    return NULL;
  }
  png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
  png_infop info = png_create_info_struct(png);
  if (setjmp(png_jmpbuf(png))) {
    fclose(f);
    return NULL;
  }
  png_init_io(png, f);
  vita2d_texture *t = png_from_rows(png, info);
  png_destroy_read_struct(&png, &info, NULL);
  fclose(f);
  return t;
}

typedef struct {
  const uint8_t *p;
} MemRead;
static void mem_read(png_structp png, png_bytep out, png_size_t n) {
  MemRead *m = png_get_io_ptr(png);
  memcpy(out, m->p, n);
  m->p += n;
}
vita2d_texture *vita2d_load_PNG_buffer(const void *buffer) {
  png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
  png_infop info = png_create_info_struct(png);
  MemRead m = {buffer};
  if (setjmp(png_jmpbuf(png)))
    return NULL;
  png_set_read_fn(png, &m, mem_read);
  vita2d_texture *t = png_from_rows(png, info);
  png_destroy_read_struct(&png, &info, NULL);
  return t;
}

/* ---- output ---- */
int shim_write_png(const char *path, int scale) {
  FILE *f = fopen(path, "wb");
  if (!f)
    return -1;
  png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
  png_infop info = png_create_info_struct(png);
  png_init_io(png, f);
  png_set_IHDR(png, info, FB_W * scale, FB_H * scale, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE,
               PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
  png_set_compression_level(png, 3);
  png_write_info(png, info);
  uint8_t *row = malloc((size_t)FB_W * scale * 3);
  for (int y = 0; y < FB_H; y++) {
    for (int x = 0; x < FB_W; x++)
      for (int s = 0; s < scale; s++)
        for (int k = 0; k < 3; k++) {
          float v = fb[y][x][k];
          row[(x * scale + s) * 3 + k] = (uint8_t)(v <= 0 ? 0 : v >= 1 ? 255 : v * 255.0f + 0.5f);
        }
    for (int s = 0; s < scale; s++)
      png_write_row(png, row);
  }
  png_write_end(png, NULL);
  png_destroy_write_struct(&png, &info);
  free(row);
  fclose(f);
  return 0;
}

/* The freeze reads the screen: give it the float framebuffer as RGBA8. */
void shim_fb_to_rgba(uint32_t *out) {
  for (int y = 0; y < FB_H; y++)
    for (int x = 0; x < FB_W; x++) {
      uint32_t r = (uint32_t)(fb[y][x][0] * 255.0f + 0.5f),
               g = (uint32_t)(fb[y][x][1] * 255.0f + 0.5f),
               b = (uint32_t)(fb[y][x][2] * 255.0f + 0.5f);
      out[y * FB_W + x] = 0xFF000000u | (b << 16) | (g << 8) | r;
    }
}

/* A text drawn in one call: 6 vertices for each glyph, two triangles that make its box. */
void vita2d_draw_array_textured(const vita2d_texture *t, SceGxmPrimitiveType mode,
                                const vita2d_texture_vertex *v, size_t n, unsigned int c) {
  (void)mode;
  float w = vita2d_texture_get_width(t), h = vita2d_texture_get_height(t);
  int d = shim_draw_count;
  for (size_t i = 0; i + 6 <= n; i += 6) {
    float tw = (v[i + 5].u - v[i].u) * w, th = (v[i + 5].v - v[i].v) * h;
    draw_part(t, v[i].x, v[i].y, roundf(v[i].u * w), roundf(v[i].v * h), roundf(tw), roundf(th),
              (v[i + 5].x - v[i].x) / roundf(tw), (v[i + 5].y - v[i].y) / roundf(th), c);
  }
  shim_draw_count = d + 1;
}
void vita2d_set_smoothing(int e) {
  (void)e;
}
int utf8_to_ucs2(const char *utf8, unsigned int *character) {
  if (((utf8[0] & 0xF0) == 0xE0) && ((utf8[1] & 0xC0) == 0x80) && ((utf8[2] & 0xC0) == 0x80)) {
    *character = ((utf8[0] & 0x0F) << 12) | ((utf8[1] & 0x3F) << 6) | (utf8[2] & 0x3F);
    return 3;
  } else if (((utf8[0] & 0xE0) == 0xC0) && ((utf8[1] & 0xC0) == 0x80)) {
    *character = ((utf8[0] & 0x1F) << 6) | (utf8[1] & 0x3F);
    return 2;
  } else {
    *character = utf8[0];
    return 1;
  }
}
