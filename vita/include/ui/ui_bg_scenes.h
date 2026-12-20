/**
 * @file ui_bg_scenes.h
 * @brief VitaPlay backgrounds Lumiere, Halo, Swell and Crest as coloured vertices (pure)
 *
 * No SDK dependency: the scenes are built into a UiBgMesh, whose vertex layout is the same as
 * vita2d_color_vertex (ui_background.c checks it), so the Vita copies the vertices into vita2d's
 * pool and draws them as they are. Tested natively (test/ui_bg_scenes_tests.c), and
 * tools/bg_preview.c rasterises a mesh to a picture on a PC to compare it with the mock-ups.
 * The mock-ups are design-v2 waves.js (Swell, Crest) and the Home mock (Lumiere, Halo); see
 * docs/design/ui-mocks/SPEC.md C27.
 *
 * Coordinates are screen pixels (960 x 544, y down). Colours are packed as vita2d's RGBA8 (ABGR
 * in memory). A scene is a function of its time @t in seconds: the Vita passes the process time,
 * or a fixed time when Animations is Off.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

/** Same layout as vita2d_color_vertex. */
typedef struct {
  float x, y, z;
  uint32_t color;
} UiBgVertex;

typedef enum {
  UI_BG_DRAW_TRIANGLES,
  UI_BG_DRAW_STRIP,
} UiBgDrawMode;

typedef struct {
  UiBgDrawMode mode;
  uint16_t first;
  uint16_t count;
} UiBgDraw;

#define UI_BG_MESH_MAX_VERTS 4096
#define UI_BG_MESH_MAX_DRAWS 32

typedef struct {
  UiBgVertex v[UI_BG_MESH_MAX_VERTS];
  uint32_t nv;
  UiBgDraw d[UI_BG_MESH_MAX_DRAWS];
  uint32_t nd;
  bool overflow; /* a draw did not fit; it was left out */
} UiBgMesh;

/** The scenes this module builds (Legacy, Mauricio's waves, stays in ui_background.c). */
typedef enum {
  UI_BG_SCENE_LUMIERE,
  UI_BG_SCENE_HALO,
  UI_BG_SCENE_SWELL, /* "Houle": PS3-style layered swell, lighter by day */
  UI_BG_SCENE_CREST, /* "Crete": one crest line with a light that travels along it */
  UI_BG_SCENE_COUNT
} UiBgScene;

/** Scene inputs. */
typedef struct {
  float t;           /* seconds */
  uint8_t accent[3]; /* the colour theme's accent, RGB */
  float hour;        /* local time of day 0..24 (Swell only) */
  float z;           /* depth written into every vertex */
} UiBgParams;

/** ui_bg_rgba() - Pack 8-bit channels as vita2d's RGBA8. */
static inline uint32_t ui_bg_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  return ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
}

/** ui_bg_scene_build() - Empty @mesh and build @scene into it. */
void ui_bg_scene_build(UiBgMesh *mesh, UiBgScene scene, const UiBgParams *params);

/** ui_bg_day_light() - 0 at night to 1 at 13:00 (Swell's brightness), from the hour 0..24. */
float ui_bg_day_light(float hour);
