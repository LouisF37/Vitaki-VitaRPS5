// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for the VitaPlay background scenes, vita/include/ui/ui_bg_scenes.h. Run with
// ./tools/native_tests.sh. tools/bg_preview.c renders a scene to a picture for a visual check.

#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdio.h>

#include "ui/ui_bg_scenes.h"

static UiBgMesh mesh;

/* catches: a scene that overflows the mesh (draws silently left out on the Vita), draws whose
 * ranges leave the vertex array, non-finite positions, or a strip/list with a wrong count, at
 * any time of the animation and of the day, in every theme accent. */
static void test_every_scene_fits_and_is_sane(void) {
  const uint8_t accents[3][3] = {{109, 180, 255}, {255, 142, 107}, {172, 177, 190}};
  for (int s = 0; s < UI_BG_SCENE_COUNT; s++) {
    for (int a = 0; a < 3; a++) {
      for (float t = 0.0f; t < 120.0f; t += 7.3f) {
        UiBgParams p = {.t = t, .accent = {accents[a][0], accents[a][1], accents[a][2]},
                        .hour = fmodf(t, 24.0f), .z = 0.5f};
        ui_bg_scene_build(&mesh, (UiBgScene)s, &p);
        assert(!mesh.overflow);
        assert(mesh.nd > 0 && mesh.nd <= UI_BG_MESH_MAX_DRAWS);
        for (uint32_t d = 0; d < mesh.nd; d++) {
          const UiBgDraw *dr = &mesh.d[d];
          assert((uint32_t)dr->first + dr->count <= mesh.nv);
          if (dr->mode == UI_BG_DRAW_TRIANGLES)
            assert(dr->count % 3 == 0);
          else
            assert(dr->count >= 3);
        }
        for (uint32_t i = 0; i < mesh.nv; i++) {
          assert(isfinite(mesh.v[i].x) && isfinite(mesh.v[i].y));
          assert(mesh.v[i].x > -400.0f && mesh.v[i].x < 1400.0f);
          assert(mesh.v[i].y > -400.0f && mesh.v[i].y < 1000.0f);
          assert(mesh.v[i].z == 0.5f);
        }
      }
    }
  }
}

/* catches: the first draw of a scene not covering the whole screen, which would let the previous
 * frame or the clear colour show through. Its first vertices must reach every corner. */
static void test_first_draw_covers_the_screen(void) {
  for (int s = 0; s < UI_BG_SCENE_COUNT; s++) {
    UiBgParams p = {.t = 3.0f, .accent = {109, 180, 255}, .hour = 21.0f, .z = 0.5f};
    ui_bg_scene_build(&mesh, (UiBgScene)s, &p);
    float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f;
    for (uint32_t i = mesh.d[0].first; i < (uint32_t)mesh.d[0].first + mesh.d[0].count; i++) {
      minx = fminf(minx, mesh.v[i].x);
      maxx = fmaxf(maxx, mesh.v[i].x);
      miny = fminf(miny, mesh.v[i].y);
      maxy = fmaxf(maxy, mesh.v[i].y);
      assert((mesh.v[i].color >> 24) == 0xFF); /* opaque */
    }
    assert(minx <= 0.0f && maxx >= 960.0f && miny <= 0.0f && maxy >= 544.0f);
  }
}

/* catches: Animations Off not holding a scene still (the same time must give the same picture). */
static void test_same_time_same_picture(void) {
  static UiBgMesh other;
  for (int s = 0; s < UI_BG_SCENE_COUNT; s++) {
    UiBgParams p = {.t = 3.0f, .accent = {109, 180, 255}, .hour = 9.5f, .z = 0.5f};
    ui_bg_scene_build(&mesh, (UiBgScene)s, &p);
    ui_bg_scene_build(&other, (UiBgScene)s, &p);
    assert(mesh.nv == other.nv && mesh.nd == other.nd);
    for (uint32_t i = 0; i < mesh.nv; i++)
      assert(mesh.v[i].x == other.v[i].x && mesh.v[i].y == other.v[i].y &&
             mesh.v[i].color == other.v[i].color);
  }
}

/* catches: Swell's day light not peaking at 13:00 or not dark at night. */
static void test_day_light(void) {
  assert(fabsf(ui_bg_day_light(13.0f) - 1.0f) < 1e-4f);
  assert(ui_bg_day_light(1.0f) == 0.0f);
  assert(ui_bg_day_light(22.0f) == 0.0f);
  assert(fabsf(ui_bg_day_light(9.0f) - 0.5f) < 1e-3f); /* cos(-pi/3) */
}

int main(void) {
  test_every_scene_fits_and_is_sane();
  test_first_draw_covers_the_screen();
  test_same_time_same_picture();
  test_day_light();
  printf("ui_bg_scenes_tests: all passed\n");
  return 0;
}
