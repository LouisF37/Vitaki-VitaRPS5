/**
 * @file ui_background.c
 * @brief C27 Background: the picture behind every screen (SPEC.md C27)
 *
 * Five scenes, chosen by context.config.background (VitaPlay): Lumiere (the default), Halo,
 * Swell, Crest and Legacy VitaRPS5. The first four are built by ui_bg_scenes.c (pure) into one
 * UiBgMesh; Legacy is Mauricio's Waves, a port of paintRibbons (docs/design/ui-mocks/xmb-wave.js)
 * kept here: a gradient and horizon glow (1 draw), 5 ribbon fills and 5 highlight lines, the dust
 * (1) = 12 draws, plus the Home vignette (3) on Home.
 *
 * The moving vertices are recomputed on the CPU every UI_BG_UPDATE_US (half rate on the
 * Connecting screens) and copied into vita2d's per-frame pool to draw (vita2d_draw_array hands the
 * pointer to the GPU, so the memory must outlive the call); nothing allocates on the heap. With
 * Animations Off (config background_animation) the scene is built once at a fixed time and only
 * rebuilt when the scene, the colour theme or (Swell) the hour changes. Nothing is drawn while a
 * stream runs: the UI loop skips the menus then (ui.c).
 *
 * VitaPlay removed Glyphs and the blur chain (beta 2 already never used it).
 */

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <vita2d.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/rtc.h>
#include <shared.h>

#include "context.h"
#include "ui/ui_background.h"
#include "ui/ui_bg_scenes.h"
#include "ui/ui_component.h"
#include "ui/ui_constants.h"
#include "ui/ui_theme.h"
#include "ui/ui_value_labels.h"

/* ============================================================================
 * Geometry sizes
 * ============================================================================ */

#define VERTS_PER_RECT 6
#define VERTS_PER_FAN_TRIANGLE 3
#define VERTS_PER_STRIP_STOP 2
#define PCT_DIVISOR 100.0f

#define BACKDROP_BAND_COUNT 2
#define BACKDROP_GLOW_VERTS (UI_BG_HORIZON_SEGMENTS * VERTS_PER_FAN_TRIANGLE)
#define BACKDROP_VERTS (BACKDROP_BAND_COUNT * VERTS_PER_RECT + BACKDROP_GLOW_VERTS)

#define RIBBON_STRIP_VERTS (UI_BG_COLS * VERTS_PER_STRIP_STOP)
#define DUST_VERTS (UI_BG_DUST_COUNT * VERTS_PER_RECT)

#define VIG_RIGHT_STOPS 3
#define VIG_LEFT_STOPS 3
#define VIG_VERTICAL_STOPS 4

#define COLOUR_BYTE_MAX 255.0f
#define COLOUR_ROUND 0.5f
#define ALPHA_SHIFT 24
#define TWO_PI 6.2831853f
#define HALF 0.5f

/* ============================================================================
 * State: one static ribbon state, plus the prebuilt geometry
 * ============================================================================ */

typedef struct {
  float x;
  float y;
  float radius;
  float phase;
} DustPoint;

typedef struct {
  float pos;
  uint32_t colour;
} GradientStop;

static vita2d_color_vertex s_backdrop[BACKDROP_VERTS];
static vita2d_color_vertex s_fill[UI_BG_RIBBON_COUNT][RIBBON_STRIP_VERTS];
static vita2d_color_vertex s_line[UI_BG_RIBBON_COUNT][RIBBON_STRIP_VERTS];
static vita2d_color_vertex s_dust_verts[DUST_VERTS];
static DustPoint s_dust[UI_BG_DUST_COUNT];

static vita2d_color_vertex s_vig_right[VIG_RIGHT_STOPS * VERTS_PER_STRIP_STOP];
static vita2d_color_vertex s_vig_left[VIG_LEFT_STOPS * VERTS_PER_STRIP_STOP];
static vita2d_color_vertex s_vig_vertical[VIG_VERTICAL_STOPS * VERTS_PER_STRIP_STOP];

static bool s_ready = false;
static bool s_pool_warned = false;

/* The theme the backdrop, glow and vignette vertices were built with (NULL before the first build).
 * Compared by pointer: ui_theme_current() returns the same pointer until the theme changes. */
static const UiTheme *s_built_theme = NULL;

/** The fill colour of ribbon @p i in the current theme; colours cycle through the three tokens. */
static uint32_t ribbon_colour(int i) {
  const uint32_t colours[UI_BG_RIBBON_COLOURS] = {UI_BG_RIBBON_1, UI_BG_RIBBON_2, UI_BG_RIBBON_3};
  return colours[i % UI_BG_RIBBON_COLOURS];
}

/* ============================================================================
 * Helpers
 * ============================================================================ */

/** Returns @p colour with its alpha byte replaced by @p alpha (0..1, clamped). */
static uint32_t with_alpha(uint32_t colour, float alpha) {
  if (alpha < 0.0f)
    alpha = 0.0f;
  if (alpha > 1.0f)
    alpha = 1.0f;
  uint32_t a = (uint32_t)(alpha * COLOUR_BYTE_MAX + COLOUR_ROUND);
  return UI_COLOR_CLEAR(colour) | (a << ALPHA_SHIFT);
}

static vita2d_color_vertex vertex(float x, float y, uint32_t colour) {
  vita2d_color_vertex v = {x, y, UI_BG_Z, colour};
  return v;
}

/**
 * Copies @p count vertices into the per-frame pool and draws them, their alpha scaled by @p k
 * (0..1; 1 leaves them as built). Skips the draw, and says so once, when the pool is out of space.
 */
static void draw_pooled_scaled(SceGxmPrimitiveType mode, const vita2d_color_vertex *src,
                               unsigned int count, float k) {
  size_t bytes = count * sizeof(vita2d_color_vertex);
  vita2d_color_vertex *dst = vita2d_pool_memalign(bytes, sizeof(vita2d_color_vertex));
  if (!dst) {
    if (!s_pool_warned) {
      LOGE("UI/BACKGROUND vita2d pool exhausted, skipping draw (%u bytes)", (unsigned)bytes);
      s_pool_warned = true;
    }
    return;
  }
  memcpy(dst, src, bytes);
  if (k < 1.0f) {
    for (unsigned int i = 0; i < count; i++)
      dst[i].color = ui_color_scale_alpha(dst[i].color, k);
  }
  vita2d_draw_array(mode, dst, count);
}

/** Draws @p count vertices as built; see draw_pooled_scaled(). */
static void draw_pooled(SceGxmPrimitiveType mode, const vita2d_color_vertex *src,
                        unsigned int count) {
  draw_pooled_scaled(mode, src, count, 1.0f);
}

/** Writes two triangles covering the full width between y0 and y1, shaded from c0 to c1. */
static void put_band(vita2d_color_vertex *out, float y0, uint32_t c0, float y1, uint32_t c1) {
  const float w = (float)VITA_WIDTH;
  out[0] = vertex(0.0f, y0, c0);
  out[1] = vertex(w, y0, c0);
  out[2] = vertex(0.0f, y1, c1);
  out[3] = vertex(w, y0, c0);
  out[4] = vertex(w, y1, c1);
  out[5] = vertex(0.0f, y1, c1);
}

/**
 * Writes a triangle strip that fades across the screen through @p stops.
 * @horizontal: true when the stops are x positions (a vertical edge each), false for y positions.
 */
static void put_strip(vita2d_color_vertex *out, const GradientStop *stops, int count,
                      bool horizontal) {
  for (int i = 0; i < count; i++) {
    if (horizontal) {
      out[i * 2] = vertex(stops[i].pos, 0.0f, stops[i].colour);
      out[i * 2 + 1] = vertex(stops[i].pos, (float)VITA_HEIGHT, stops[i].colour);
    } else {
      out[i * 2] = vertex(0.0f, stops[i].pos, stops[i].colour);
      out[i * 2 + 1] = vertex((float)VITA_WIDTH, stops[i].pos, stops[i].colour);
    }
  }
}

/** Converts a percentage of the screen width to pixels. */
static float pct_of_width(int pct) {
  return (float)VITA_WIDTH * (float)pct / PCT_DIVISOR;
}

/** Converts a percentage of the screen height to pixels. */
static float pct_of_height(int pct) {
  return (float)VITA_HEIGHT * (float)pct / PCT_DIVISOR;
}

/* ============================================================================
 * Static geometry (built once)
 * ============================================================================ */

/** Gradient bands plus the horizon glow, as one triangle list (the glow blends over the bands). */
static void build_backdrop(void) {
  const float mid_y = pct_of_height(UI_BG_MID_STOP_PCT);
  put_band(&s_backdrop[0], 0.0f, UI_BG_TOP, mid_y, UI_BG_MID);
  put_band(&s_backdrop[VERTS_PER_RECT], mid_y, UI_BG_MID, (float)VITA_HEIGHT, UI_BG_BOTTOM);

  vita2d_color_vertex *fan = &s_backdrop[BACKDROP_BAND_COUNT * VERTS_PER_RECT];
  const uint32_t edge = UI_COLOR_CLEAR(UI_BG_HORIZON);
  for (int i = 0; i < UI_BG_HORIZON_SEGMENTS; i++) {
    float a0 = TWO_PI * (float)i / (float)UI_BG_HORIZON_SEGMENTS;
    float a1 = TWO_PI * (float)(i + 1) / (float)UI_BG_HORIZON_SEGMENTS;
    fan[i * 3] = vertex(UI_BG_HORIZON_X, UI_BG_HORIZON_Y, UI_BG_HORIZON);
    fan[i * 3 + 1] = vertex(UI_BG_HORIZON_X + cosf(a0) * UI_BG_HORIZON_R,
                            UI_BG_HORIZON_Y + sinf(a0) * UI_BG_HORIZON_R, edge);
    fan[i * 3 + 2] = vertex(UI_BG_HORIZON_X + cosf(a1) * UI_BG_HORIZON_R,
                            UI_BG_HORIZON_Y + sinf(a1) * UI_BG_HORIZON_R, edge);
  }
}

/** Places the dust points once, with the mock's linear generator. */
static void build_dust(void) {
  for (int i = 0; i < UI_BG_DUST_COUNT; i++) {
    float rx =
        (float)((i * UI_BG_DUST_X_MUL + UI_BG_DUST_X_ADD) % UI_BG_DUST_MOD) / (float)UI_BG_DUST_MOD;
    float ry =
        (float)((i * UI_BG_DUST_Y_MUL + UI_BG_DUST_Y_ADD) % UI_BG_DUST_MOD) / (float)UI_BG_DUST_MOD;
    s_dust[i].x = rx * (float)VITA_WIDTH;
    s_dust[i].y = ry * (float)VITA_HEIGHT;
    s_dust[i].radius =
        UI_BG_DUST_SIZE_BASE +
        (float)((i * UI_BG_DUST_SIZE_MUL) % UI_BG_DUST_SIZE_STEPS) / UI_BG_DUST_SIZE_DIV;
    s_dust[i].phase = (float)i * UI_BG_DUST_PHASE_STEP;
  }
}

/** The three Home vignette layers, nearest layer last (CSS lists the top layer first). */
static void build_vignette(void) {
  const GradientStop vertical[VIG_VERTICAL_STOPS] = {
      {0.0f, UI_VIG_TOP},
      {pct_of_height(UI_VIG_TOP_END_PCT), UI_COLOR_CLEAR(UI_VIG_TOP)},
      {pct_of_height(UI_VIG_BOTTOM_START_PCT), UI_COLOR_CLEAR(UI_VIG_BOTTOM)},
      {(float)VITA_HEIGHT, UI_VIG_BOTTOM},
  };
  put_strip(s_vig_vertical, vertical, VIG_VERTICAL_STOPS, false);

  const GradientStop left[VIG_LEFT_STOPS] = {
      {0.0f, UI_VIG_STRONG},
      {pct_of_width(UI_VIG_LEFT_MID_PCT), UI_VIG_3},
      {pct_of_width(UI_VIG_LEFT_END_PCT), UI_COLOR_CLEAR(UI_VIG_3)},
  };
  put_strip(s_vig_left, left, VIG_LEFT_STOPS, true);

  const GradientStop right[VIG_RIGHT_STOPS] = {
      {pct_of_width(100 - UI_VIG_RIGHT_END_PCT), UI_COLOR_CLEAR(UI_VIG_2)},
      {pct_of_width(100 - UI_VIG_RIGHT_MID_PCT), UI_VIG_2},
      {(float)VITA_WIDTH, UI_VIG_1},
  };
  put_strip(s_vig_right, right, VIG_RIGHT_STOPS, true);
}

/* ============================================================================
 * Per-update geometry (30 Hz)
 * ============================================================================ */

/** Horizontal fade of a ribbon fill at screen x: 0 at the edges, 1 between the two stops. */
static float fade_at(float x) {
  float u = x / (float)VITA_WIDTH;
  const float in = (float)UI_BG_FADE_IN_PCT / PCT_DIVISOR;
  const float out = (float)UI_BG_FADE_OUT_PCT / PCT_DIVISOR;
  if (u <= 0.0f || u >= 1.0f)
    return 0.0f;
  if (u < in)
    return u / in;
  if (u < out)
    return 1.0f - (u - in) / (out - in) * (1.0f - UI_BG_FADE_OUT_GAIN);
  return UI_BG_FADE_OUT_GAIN * (1.0f - u) / (1.0f - out);
}

/** Recomputes one ribbon's fill strip and highlight strip for time @p t (ms). */
static void update_ribbon(int i, float t) {
  const float k = (float)i / (float)(UI_BG_RIBBON_COUNT - 1);
  const float amp = UI_BG_AMP_BASE + k * UI_BG_AMP_PER_K;
  const float speed = UI_BG_SPEED_BASE + k * UI_BG_SPEED_PER_K;
  const float base = UI_BG_Y_BASE + (float)i * UI_BG_Y_PER_RIBBON + k * UI_BG_Y_PER_K;
  const float alpha = UI_BG_ALPHA_BASE + k * UI_BG_ALPHA_PER_K;
  const float line_w = UI_BG_LINE_W_BASE + k * UI_BG_LINE_W_PER_K;
  const uint32_t line_colour =
      with_alpha(UI_TEXT, UI_BG_LINE_ALPHA_BASE + k * UI_BG_LINE_ALPHA_PER_K);
  const uint32_t colour = ribbon_colour(i);
  const float fi = (float)i;

  for (int c = 0; c < UI_BG_COLS; c++) {
    float x = (float)(UI_BG_COL_X0 + c * UI_BG_COL_STEP);
    float yc =
        base +
        sinf(x * UI_BG_WAVE1_FREQ + t * speed * UI_BG_WAVE1_TIME_MUL + fi * UI_BG_WAVE1_PHASE) *
            amp +
        sinf(x * UI_BG_WAVE2_FREQ - t * speed + fi) * amp * UI_BG_WAVE2_AMP;
    float th = UI_BG_THICK_BASE + k * UI_BG_THICK_PER_K +
               sinf(x * UI_BG_THICK_FREQ + fi + t * UI_BG_THICK_TIME) *
                   (UI_BG_THICK_MOD_BASE + k * UI_BG_THICK_MOD_PER_K);
    float mid = yc + sinf(x * UI_BG_LINE_FREQ + t * UI_BG_LINE_TIME + fi) * th * UI_BG_LINE_WOBBLE;
    uint32_t edge = with_alpha(colour, alpha * fade_at(x) * UI_BG_BLEND_GAIN);

    s_fill[i][c * 2] = vertex(x, yc - th * HALF, edge);
    s_fill[i][c * 2 + 1] = vertex(x, yc + th * HALF, edge);
    s_line[i][c * 2] = vertex(x, mid - line_w * HALF, line_colour);
    s_line[i][c * 2 + 1] = vertex(x, mid + line_w * HALF, line_colour);
  }
}

/** Recomputes the twinkling, drifting dust quads for time @p t (ms). */
static void update_dust(float t) {
  for (int i = 0; i < UI_BG_DUST_COUNT; i++) {
    const DustPoint *d = &s_dust[i];
    float twinkle = UI_BG_DUST_TWINKLE_BASE +
                    UI_BG_DUST_TWINKLE_AMP * sinf(t * UI_BG_DUST_TWINKLE_TIME + d->phase);
    uint32_t colour = with_alpha(UI_TEXT, twinkle * UI_BG_DUST_ALPHA);
    float x = fmodf(d->x + t * UI_BG_DUST_DRIFT * d->radius, (float)VITA_WIDTH);
    float y = d->y + sinf(t * UI_BG_DUST_BOB_TIME + d->phase) * UI_BG_DUST_BOB_AMP;
    float r = d->radius;
    vita2d_color_vertex *q = &s_dust_verts[i * VERTS_PER_RECT];
    q[0] = vertex(x - r, y - r, colour);
    q[1] = vertex(x + r, y - r, colour);
    q[2] = vertex(x - r, y + r, colour);
    q[3] = vertex(x + r, y - r, colour);
    q[4] = vertex(x + r, y + r, colour);
    q[5] = vertex(x - r, y + r, colour);
  }
}

/* ============================================================================
 * Scenes and timing
 * ============================================================================ */

_Static_assert(sizeof(UiBgVertex) == sizeof(vita2d_color_vertex),
               "UiBgVertex must match vita2d_color_vertex");

/* Animations Off: every scene is shown as it is at this time (a pleasant moment of each). */
#define STILL_TIME_S 3.0f
/* Swell reads the hour this often (its sky changes slowly). */
#define HOUR_REFRESH_US (60ULL * 1000000ULL)

static UiBgMesh s_mesh;
static bool s_geometry_valid = false;
static uint64_t s_last_update_us = 0;
/* What the current geometry was built for; a change rebuilds it at once. */
static int s_built_background = -1;
static float s_built_hour = -1.0f;
static float s_hour = 21.0f;
static uint64_t s_hour_read_us = 0;

static bool legacy_selected(void) {
  return context.config.background == VITA_BACKGROUND_LEGACY;
}

static UiBgScene scene_of(VitaChiakiBackground b) {
  switch (b) {
    case VITA_BACKGROUND_HALO:
      return UI_BG_SCENE_HALO;
    case VITA_BACKGROUND_SWELL:
      return UI_BG_SCENE_SWELL;
    case VITA_BACKGROUND_CREST:
      return UI_BG_SCENE_CREST;
    case VITA_BACKGROUND_LUMIERE:
    default:
      return UI_BG_SCENE_LUMIERE;
  }
}

/* The local hour 0..24, read from the clock at most once a minute. */
static float local_hour(uint64_t now_us) {
  if (s_hour_read_us != 0 && now_us - s_hour_read_us < HOUR_REFRESH_US)
    return s_hour;
  SceDateTime t;
  if (sceRtcGetCurrentClockLocalTime(&t) >= 0)
    s_hour = (float)t.hour + (float)t.minute / 60.0f;
  s_hour_read_us = now_us;
  return s_hour;
}

/** Recomputes the selected scene's vertices for the process time @p now_us. */
static void update_geometry(uint64_t now_us) {
  const bool animate = context.config.background_animation;
  if (legacy_selected()) {
    const float t = animate ? (float)((double)now_us * UI_BG_MS_PER_US) : STILL_TIME_S * 1000.0f;
    for (int i = 0; i < UI_BG_RIBBON_COUNT; i++)
      update_ribbon(i, t);
    update_dust(t);
  } else {
    const UiRgb accent = ui_theme_current()->accent;
    UiBgParams params = {
        .t = animate ? (float)((double)now_us / 1000000.0) : STILL_TIME_S,
        .accent = {accent.r, accent.g, accent.b},
        .hour = local_hour(now_us),
        .z = UI_BG_Z,
    };
    ui_bg_scene_build(&s_mesh, scene_of(context.config.background), &params);
    s_built_hour = params.hour;
    if (s_mesh.overflow && !s_pool_warned) {
      LOGE("UI/BACKGROUND scene %d does not fit the mesh; some draws are left out",
           (int)context.config.background);
      s_pool_warned = true;
    }
  }
  s_geometry_valid = true;
}

/** Recomputes the vertices when due. Animations Off: only when stale (scene, theme or hour). */
static bool refresh_geometry(bool slow, uint64_t now_us) {
  if (!context.config.background_animation) {
    const bool hour_moved = context.config.background == VITA_BACKGROUND_SWELL &&
                            fabsf(local_hour(now_us) - s_built_hour) >= 0.25f;
    if (s_geometry_valid && !hour_moved)
      return false;
  } else {
    const uint64_t interval_us =
        (slow ? UI_BG_UPDATE_SLOW_US : UI_BG_UPDATE_US) - UI_BG_UPDATE_SLACK_US;
    if (s_geometry_valid && now_us - s_last_update_us < interval_us)
      return false;
  }
  update_geometry(now_us);
  s_last_update_us = now_us;
  return true;
}

static void draw_legacy(void) {
  draw_pooled(SCE_GXM_PRIMITIVE_TRIANGLES, s_backdrop, BACKDROP_VERTS);
  for (int i = 0; i < UI_BG_RIBBON_COUNT; i++) {
    draw_pooled(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, s_fill[i], RIBBON_STRIP_VERTS);
    draw_pooled(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, s_line[i], RIBBON_STRIP_VERTS);
  }
  draw_pooled(SCE_GXM_PRIMITIVE_TRIANGLES, s_dust_verts, DUST_VERTS);
}

/* UI/BG (VitaPlay): what the background costs the UI thread, logged every BG_COST_WINDOW_US while
 * the menus are drawn and the full log is on: frames, vertex rebuilds, the CPU time of a rebuild
 * and of issuing the draws (the GPU time is not visible from here; UI/DRAWS' worst frame interval
 * in testing builds shows its effect). Three clock reads a frame. */
#define BG_COST_WINDOW_US (10ULL * 1000000ULL)
static struct {
  uint64_t window_start_us;
  uint32_t frames, builds;
  uint64_t build_us, submit_us;
  uint32_t build_max_us, submit_max_us;
} s_cost;

static void cost_note(uint64_t t0, uint64_t t1, uint64_t t2, bool built) {
  const uint32_t build = (uint32_t)(t1 - t0), submit = (uint32_t)(t2 - t1);
  s_cost.frames++;
  if (built) {
    s_cost.builds++;
    s_cost.build_us += build;
    if (build > s_cost.build_max_us)
      s_cost.build_max_us = build;
  }
  s_cost.submit_us += submit;
  if (submit > s_cost.submit_max_us)
    s_cost.submit_max_us = submit;
  if (s_cost.window_start_us == 0)
    s_cost.window_start_us = t2;
  if (t2 - s_cost.window_start_us < BG_COST_WINDOW_US)
    return;
  if (metrics_log_on())
    LOGD(
        "UI/BG scene=%s anim=%d frames=%u builds=%u build_avg_us=%u build_max_us=%u "
        "submit_avg_us=%u submit_max_us=%u verts=%u draws=%u",
        ui_label_background(context.config.background), context.config.background_animation ? 1 : 0,
        s_cost.frames, s_cost.builds,
        s_cost.builds ? (unsigned)(s_cost.build_us / s_cost.builds) : 0u,
        (unsigned)s_cost.build_max_us,
        s_cost.frames ? (unsigned)(s_cost.submit_us / s_cost.frames) : 0u,
        (unsigned)s_cost.submit_max_us, legacy_selected() ? 0u : (unsigned)s_mesh.nv,
        legacy_selected() ? 12u : (unsigned)s_mesh.nd);
  memset(&s_cost, 0, sizeof(s_cost));
  s_cost.window_start_us = t2;
}

static void mesh_draw_k(const UiBgMesh *mesh, float alpha) {
  for (uint32_t i = 0; i < mesh->nd; i++) {
    const UiBgDraw *d = &mesh->d[i];
    draw_pooled_scaled(d->mode == UI_BG_DRAW_STRIP ? SCE_GXM_PRIMITIVE_TRIANGLE_STRIP
                                                   : SCE_GXM_PRIMITIVE_TRIANGLES,
                       (const vita2d_color_vertex *)&mesh->v[d->first], d->count, alpha);
  }
}

void ui_bg_mesh_draw(const UiBgMesh *mesh, float alpha) {
  mesh_draw_k(mesh, alpha * ui_layer_factor());
}

static void draw_mesh(void) {
  mesh_draw_k(&s_mesh, 1.0f);
}

/**
 * Brings the built vertices in line with the theme and the selected background: a new theme
 * rebuilds Legacy's coloured static parts, and either change makes the geometry stale. Two
 * compares when nothing changed.
 */
static void sync_theme(void) {
  const UiTheme *theme = ui_theme_current();
  const int background = (int)context.config.background;
  if (theme == s_built_theme && background == s_built_background)
    return;
  if (theme != s_built_theme) {
    build_backdrop();
    build_vignette();
    s_built_theme = theme;
  }
  s_built_background = background;
  s_geometry_valid = false;
}

/* ============================================================================
 * Public API
 * ============================================================================ */

void ui_background_init(void) {
  if (s_ready)
    return;
  build_dust();
  sync_theme();
  s_ready = true;
}

void ui_background_prepare(bool slow) {
  (void)slow;
  vita2d_pool_reset();
}

void ui_background_draw(bool slow) {
  if (!s_ready)
    return;
  sync_theme();
  const uint64_t t0 = sceKernelGetProcessTimeWide();
  const bool built = refresh_geometry(slow, t0);
  const uint64_t t1 = sceKernelGetProcessTimeWide();
  if (legacy_selected())
    draw_legacy();
  else
    draw_mesh();
  cost_note(t0, t1, sceKernelGetProcessTimeWide(), built);
}

void ui_background_draw_home_vignette(void) {
  if (!s_ready || !legacy_selected())
    return;
  sync_theme();
  const float k = ui_layer_factor();
  draw_pooled_scaled(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, s_vig_vertical,
                     VIG_VERTICAL_STOPS * VERTS_PER_STRIP_STOP, k);
  draw_pooled_scaled(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, s_vig_left,
                     VIG_LEFT_STOPS * VERTS_PER_STRIP_STOP, k);
  draw_pooled_scaled(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, s_vig_right,
                     VIG_RIGHT_STOPS * VERTS_PER_STRIP_STOP, k);
}
