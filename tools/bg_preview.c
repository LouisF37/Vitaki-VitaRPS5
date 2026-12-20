// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/*
 * Host preview of the VitaPlay backgrounds (vita/src/ui/ui_bg_scenes.c): builds one scene and
 * rasterises its triangles to a PPM picture (software, alpha "over", no MSAA), to compare a scene
 * with the design mock-ups without a Vita.
 *
 *   cc -O2 -I vita/include tools/bg_preview.c vita/src/ui/ui_bg_scenes.c -lm -o /tmp/bg_preview
 *   /tmp/bg_preview <scene 0-3> <time s> <hour 0-24> out.ppm [r g b]
 *
 * Scenes: 0 Light, 1 Halo, 2 Swell, 3 Crest. r g b: the theme accent (default Ocean).
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ui/ui_bg_scenes.h"
#define W 960
#define H 544
static float img[H][W][3];
static void blend(int x, int y, float r, float g, float b, float a) {
  if (x < 0 || y < 0 || x >= W || y >= H) return;
  float *p = img[y][x];
  p[0] = p[0] * (1 - a) + r * a; p[1] = p[1] * (1 - a) + g * a; p[2] = p[2] * (1 - a) + b * a;
}
static void unpack(uint32_t c, float *r, float *g, float *b, float *a) {
  *r = c & 0xFF; *g = (c >> 8) & 0xFF; *b = (c >> 16) & 0xFF; *a = ((c >> 24) & 0xFF) / 255.0f;
}
static void tri(const UiBgVertex *v0, const UiBgVertex *v1, const UiBgVertex *v2) {
  float minx = fminf(v0->x, fminf(v1->x, v2->x)), maxx = fmaxf(v0->x, fmaxf(v1->x, v2->x));
  float miny = fminf(v0->y, fminf(v1->y, v2->y)), maxy = fmaxf(v0->y, fmaxf(v1->y, v2->y));
  float area = (v1->x - v0->x) * (v2->y - v0->y) - (v2->x - v0->x) * (v1->y - v0->y);
  if (fabsf(area) < 1e-6f) return;
  float c[3][4];
  unpack(v0->color, &c[0][0], &c[0][1], &c[0][2], &c[0][3]);
  unpack(v1->color, &c[1][0], &c[1][1], &c[1][2], &c[1][3]);
  unpack(v2->color, &c[2][0], &c[2][1], &c[2][2], &c[2][3]);
  int x0 = (int)floorf(fmaxf(minx, 0)), x1 = (int)ceilf(fminf(maxx, W - 1));
  int y0 = (int)floorf(fmaxf(miny, 0)), y1 = (int)ceilf(fminf(maxy, H - 1));
  for (int y = y0; y <= y1; y++)
    for (int x = x0; x <= x1; x++) {
      float px = x + 0.5f, py = y + 0.5f;
      float w0 = ((v1->x - px) * (v2->y - py) - (v2->x - px) * (v1->y - py)) / area;
      float w1 = ((v2->x - px) * (v0->y - py) - (v0->x - px) * (v2->y - py)) / area;
      float w2 = 1 - w0 - w1;
      if (w0 < 0 || w1 < 0 || w2 < 0) continue;
      float r = w0 * c[0][0] + w1 * c[1][0] + w2 * c[2][0];
      float g = w0 * c[0][1] + w1 * c[1][1] + w2 * c[2][1];
      float b = w0 * c[0][2] + w1 * c[1][2] + w2 * c[2][2];
      float a = w0 * c[0][3] + w1 * c[1][3] + w2 * c[2][3];
      blend(x, y, r, g, b, a);
    }
}
static UiBgMesh mesh;
int main(int argc, char **argv) {
  int scene = atoi(argv[1]);
  UiBgParams p = {.t = (float)atof(argv[2]), .accent = {109, 180, 255}, .hour = (float)atof(argv[3]), .z = 0.5f};
  if (argc > 5) { p.accent[0] = atoi(argv[5]); p.accent[1] = atoi(argv[6]); p.accent[2] = atoi(argv[7]); }
  ui_bg_scene_build(&mesh, (UiBgScene)scene, &p);
  fprintf(stderr, "verts=%u draws=%u overflow=%d\n", mesh.nv, mesh.nd, mesh.overflow);
  for (uint32_t d = 0; d < mesh.nd; d++) {
    const UiBgDraw *dr = &mesh.d[d];
    const UiBgVertex *v = &mesh.v[dr->first];
    if (dr->mode == UI_BG_DRAW_TRIANGLES)
      for (int i = 0; i + 2 < dr->count; i += 3) tri(&v[i], &v[i + 1], &v[i + 2]);
    else
      for (int i = 0; i + 2 < dr->count; i++) tri(&v[i], &v[i + 1], &v[i + 2]);
  }
  FILE *f = fopen(argv[4], "wb");
  fprintf(f, "P6\n%d %d\n255\n", W, H);
  for (int y = 0; y < H; y++)
    for (int x = 0; x < W; x++)
      for (int k = 0; k < 3; k++) fputc((int)fminf(255, fmaxf(0, img[y][x][k] + 0.5f)), f);
  fclose(f);
  return 0;
}
