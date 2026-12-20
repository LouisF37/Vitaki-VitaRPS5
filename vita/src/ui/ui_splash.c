/**
 * @file ui_splash.c
 * @brief VitaPlay start-up splash (design of 20/12/2026; what shows when is ui_splash_anim.c)
 *
 * Over the app's own background: the VitaPlay mark is traced in white with an accent glow, filled,
 * its accent ribbon sweeps in from the left, "VitaPlay" rises in under it and a light bar runs
 * while the app loads. When loading is done the mark flies to the top bar while Home fades in
 * (the timeline's "dissolve", UI_SPLASH_DISSOLVE_MS). A press once loading is done skips the
 * wait. The mark is the top bar's two masks; the word is the right part of the splash logo image,
 * so nothing here needs the text atlas, which is still warming up. VitaRPS5's particle splash is
 * gone.
 */

#include "ui/ui_splash.h"

#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include <psp2/ctrl.h>
#include <psp2/gxm.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/touch.h>
#include <vita2d.h>

#include "context.h"
#include "ui/ui_constants.h"
#include "ui/ui_internal.h"
#include "ui/ui_bg_scenes.h"
#include "ui/ui_splash_anim.h"
#include "ui/ui_splash_timeline.h"
#include "ui/ui_theme.h"

#define VERTS_PER_QUAD 6
#define US_PER_MS 1000.0f
#define ALPHA_MAX 255.0f
#define ALPHA_ROUND 0.5f
#define COLOR_FULL 255

typedef struct {
  vita2d_texture *logo;
  vita2d_texture *mark_top;
  vita2d_texture *mark_bottom;
  bool active;
  bool loading_done;
  bool pool_warned;
  uint64_t start_us;    /**< Real time of ui_splash_start(). */
  uint64_t loaded_us;   /**< Real time of ui_splash_loading_done() (L), 0 before. */
  uint64_t dissolve_us; /**< Real time D at which the dissolve starts, 0 until loading is done. */
  uint64_t ui_full_us;  /**< First frame at which Home took input (D + 0.70 s reached), 0 before. */
  uint64_t end_us;
  uint32_t frames;
  unsigned int prev_buttons;
  bool prev_touching;
} Splash;

static Splash s_splash;

static const UiSplashTiming s_timing = {
    .logo_in_ms = UI_SPLASH_LOGO_IN_MS,
    .logo_scale0 = UI_SPLASH_LOGO_SCALE_START,
    .min_hold_ms = UI_SPLASH_MIN_HOLD_MS,
    .dissolve_ms = UI_SPLASH_DISSOLVE_MS,
    .ui_start_ms = UI_SPLASH_UI_START_MS,
    .ui_fade_ms = UI_SPLASH_UI_FADE_MS,
};

/** Milliseconds from @from_us to @to_us (0 if @to_us is earlier). */
static float ms_between(uint64_t from_us, uint64_t to_us) {
  return to_us > from_us ? (float)(to_us - from_us) / US_PER_MS : 0.0f;
}

/** True once D is known and @now_us has reached it. */
static bool dissolve_started(uint64_t now_us) {
  return s_splash.dissolve_us != 0 && now_us >= s_splash.dissolve_us;
}

/** @alpha (0..1, clamped) as an alpha byte. */
static unsigned int alpha_byte(float alpha) {
  if (alpha < 0.0f)
    alpha = 0.0f;
  if (alpha > 1.0f)
    alpha = 1.0f;
  return (unsigned int)(alpha * ALPHA_MAX + ALPHA_ROUND);
}

/** White with @alpha (0..1) as its alpha. */
static uint32_t rgba_white(float alpha) {
  return RGBA8(COLOR_FULL, COLOR_FULL, COLOR_FULL, alpha_byte(alpha));
}

static uint64_t s_sample_us; /* no sampling any more; kept for the start-up log line */
static UiBgMesh s_mesh;

void ui_splash_start(vita2d_texture *logo, const UiAssetPixels *pixels) {
  const uint64_t now = sceKernelGetProcessTimeWide();
  (void)pixels;
  vita2d_texture *top = s_splash.mark_top, *bottom = s_splash.mark_bottom;
  s_splash = (Splash){0};
  s_splash.logo = logo;
  s_splash.mark_top = top ? top : ui_load_png_linear("app0:/assets/mark_top.png");
  s_splash.mark_bottom = bottom ? bottom : ui_load_png_linear("app0:/assets/mark_bottom.png");
  s_splash.active = true;
  s_splash.start_us = now;

  /* Buttons or fingers already down at launch do not count as a skip. */
  SceCtrlData ctrl;
  if (sceCtrlPeekBufferPositive(0, &ctrl, 1) > 0)
    s_splash.prev_buttons = ctrl.buttons;
  SceTouchData touch;
  if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1) > 0)
    s_splash.prev_touching = touch.reportNum > 0;
  s_sample_us = 0;
}

uint64_t ui_splash_sample_us(void) {
  return s_sample_us;
}

bool ui_splash_active(void) {
  return s_splash.active;
}

void ui_splash_poll_skip(void) {
  if (!s_splash.active)
    return;

  bool pressed = false;
  SceCtrlData ctrl;
  if (sceCtrlPeekBufferPositive(0, &ctrl, 1) > 0) {
    pressed = (ctrl.buttons & ~s_splash.prev_buttons) != 0;
    s_splash.prev_buttons = ctrl.buttons;
  }
  SceTouchData touch;
  if (sceTouchPeek(SCE_TOUCH_PORT_FRONT, &touch, 1) > 0) {
    const bool touching = touch.reportNum > 0;
    pressed = pressed || (touching && !s_splash.prev_touching);
    s_splash.prev_touching = touching;
  }

  /* A press while loading is not done, or once the dissolve runs, does nothing. */
  const uint64_t now = sceKernelGetProcessTimeWide();
  if (pressed && s_splash.loading_done && !dissolve_started(now)) {
    const float d_ms = ms_between(s_splash.start_us, s_splash.dissolve_us);
    const float new_d_ms =
        ui_splash_skip_dissolve_start_ms(&s_timing, ms_between(s_splash.start_us, now), d_ms);
    s_splash.dissolve_us = s_splash.start_us + (uint64_t)(new_d_ms * US_PER_MS);
  }
}

/* The word "VitaPlay" in the splash logo image (its right part, in image pixels). */
#define LOGO_WORD_X 236
#define LOGO_WORD_Y 88
#define LOGO_WORD_W 440
#define LOGO_WORD_H 130
/* The mark masks' silhouette inside their 100-unit box (mark_top + mark_bottom), and the outline
 * path's own box (ui_splash_anim.c), to lay the outline over the masks. */
#define MASK_X0 17.2f
#define MASK_Y0 18.8f
#define MASK_W 64.0f
#define MASK_H 62.4f
#define PATH_X0 22.0f
#define PATH_Y0 12.0f
#define PATH_W 67.0f
#define PATH_H 76.0f

static float lerpf(float a, float b, float k) {
  return a + (b - a) * k;
}

static void draw_mesh(void) {
  for (uint32_t i = 0; i < s_mesh.nd; i++) {
    const UiBgDraw *d = &s_mesh.d[i];
    const unsigned int bytes = d->count * sizeof(vita2d_color_vertex);
    vita2d_color_vertex *v = vita2d_pool_memalign(bytes, sizeof(vita2d_color_vertex));
    if (!v) {
      if (!s_splash.pool_warned) {
        LOGE("UI/SPLASH vita2d pool exhausted, skipping a draw");
        s_splash.pool_warned = true;
      }
      return;
    }
    memcpy(v, &s_mesh.v[d->first], bytes);
    vita2d_draw_array(d->mode == UI_BG_DRAW_STRIP ? SCE_GXM_PRIMITIVE_TRIANGLE_STRIP
                                                  : SCE_GXM_PRIMITIVE_TRIANGLES,
                      v, d->count);
  }
}

/** Draw the splash at @now_us over what is already in the scene. */
static void draw_layer(uint64_t now_us) {
  s_splash.frames++;
  const float t = ms_between(s_splash.start_us, now_us);
  const float fly_t = dissolve_started(now_us) ? ms_between(s_splash.dissolve_us, now_us) : -1.0f;
  const SplashFrame f = splash_anim_at(t, fly_t);

  /* The mark: from 110 px at the centre to the top bar's mark. */
  const float size = lerpf((float)UI_SPLASH_MARK_SIZE, (float)UI_TOPBAR_MARK, f.fly);
  const float end_x = (float)UI_MARGIN_X + UI_TOPBAR_MARK / 2.0f;
  const float end_y = (float)(UI_TOP_Y + UI_TOPBAR_H / 2);
  const float cx = lerpf(VITA_WIDTH / 2.0f, end_x, f.fly);
  const float cy = lerpf((float)UI_SPLASH_MARK_CY, end_y, f.fly);
  const float x0 = cx - size / 2.0f, y0 = cy - size / 2.0f;
  const UiRgb acc = ui_theme_current()->accent;
  const uint8_t accent[3] = {acc.r, acc.g, acc.b};
  static const uint8_t WHITE[3] = {255, 255, 255};

  ui_bg_mesh_reset(&s_mesh, UI_SPLASH_Z);
  if (f.outline > 0.0f && f.trace > 0.0f) {
    float px[SPLASH_MARK_POINTS], py[SPLASH_MARK_POINTS];
    splash_mark_outline(px, py);
    const int n = 1 + (int)(f.trace * (SPLASH_MARK_POINTS - 1));
    for (int i = 0; i < n; i++) {
      px[i] = x0 + (MASK_X0 + (px[i] - PATH_X0) * MASK_W / PATH_W) * size / 100.0f;
      py[i] = y0 + (MASK_Y0 + (py[i] - PATH_Y0) * MASK_H / PATH_H) * size / 100.0f;
    }
    /* an accent glow under a white line, as the light strip of the console */
    ui_bg_stroke(&s_mesh, px, py, n, accent, 0.0f, 2.2f, 10.0f, 0.5f * f.outline);
    ui_bg_stroke(&s_mesh, px, py, n, WHITE, f.outline, 2.2f, 0.0f, 0.0f);
  }
  if (f.bar > 0.0f)
    ui_bg_light_bar(&s_mesh, (VITA_WIDTH - UI_SPLASH_BAR_W) / 2.0f, (float)UI_SPLASH_BAR_Y,
                    (float)UI_SPLASH_BAR_W, 2.0f, f.bar_phase, accent, f.bar);
  draw_mesh();

  if (s_splash.mark_top && s_splash.mark_bottom && f.fill > 0.0f) {
    const float sc = size / (float)vita2d_texture_get_width(s_splash.mark_top);
    vita2d_draw_texture_tint_scale(s_splash.mark_top, x0, y0, sc, sc, rgba_white(f.fill));
    if (f.wave > 0.0f) {
      const float w = (float)vita2d_texture_get_width(s_splash.mark_bottom) * f.wave;
      vita2d_draw_texture_tint_part_scale(s_splash.mark_bottom, x0, y0, 0.0f, 0.0f, w,
                                          (float)vita2d_texture_get_height(s_splash.mark_bottom),
                                          sc, sc, RGBA8(acc.r, acc.g, acc.b, alpha_byte(f.fill)));
    }
  }
  if (s_splash.logo && f.word > 0.0f) {
    const float sc = (float)UI_SPLASH_WORD_H / (float)LOGO_WORD_H;
    const float w = LOGO_WORD_W * sc;
    vita2d_draw_texture_tint_part_scale(
        s_splash.logo, (VITA_WIDTH - w) / 2.0f, (float)UI_SPLASH_WORD_Y + f.word_rise, LOGO_WORD_X,
        LOGO_WORD_Y, LOGO_WORD_W, LOGO_WORD_H, sc, sc, rgba_white(f.word));
  }
}

void ui_splash_draw(void) {
  if (s_splash.active)
    draw_layer(sceKernelGetProcessTimeWide());
}

void ui_splash_loading_done(void) {
  const uint64_t now = sceKernelGetProcessTimeWide();
  s_splash.loading_done = true;
  s_splash.loaded_us = now;
  const float d_ms = ui_splash_dissolve_start_ms(&s_timing, ms_between(s_splash.start_us, now));
  s_splash.dissolve_us = s_splash.start_us + (uint64_t)(d_ms * US_PER_MS);
}

bool ui_splash_ready_to_exit(void) {
  return s_splash.active && s_splash.loading_done &&
         dissolve_started(sceKernelGetProcessTimeWide());
}

float ui_splash_home_opacity(void) {
  if (!s_splash.active)
    return 1.0f;
  const uint64_t now = sceKernelGetProcessTimeWide();
  return dissolve_started(now)
             ? ui_splash_timeline_home_opacity(&s_timing, ms_between(s_splash.dissolve_us, now))
             : 0.0f;
}

bool ui_splash_home_input_enabled(void) {
  if (!s_splash.active)
    return true;
  const uint64_t now = sceKernelGetProcessTimeWide();
  return dissolve_started(now) &&
         ui_splash_timeline_home_input_enabled(&s_timing, ms_between(s_splash.dissolve_us, now));
}

/** Log the PIPE/SPLASH_DISSOLVE line: the timeline as it actually ran, relative to the start. */
static void log_dissolve(void) {
  LOGD("PIPE/SPLASH_DISSOLVE loaded_ms=%llu dissolve_start_ms=%llu ui_full_ms=%llu end_ms=%llu",
       (unsigned long long)((s_splash.loaded_us - s_splash.start_us) / 1000),
       (unsigned long long)((s_splash.dissolve_us - s_splash.start_us) / 1000),
       (unsigned long long)((s_splash.ui_full_us - s_splash.start_us) / 1000),
       (unsigned long long)((s_splash.end_us - s_splash.start_us) / 1000));
}

bool ui_splash_draw_exit(void) {
  if (!s_splash.active)
    return true;
  const uint64_t now = sceKernelGetProcessTimeWide();
  if (!dissolve_started(now)) {
    draw_layer(now);
    return false;
  }

  const float since_d_ms = ms_between(s_splash.dissolve_us, now);
  if (s_splash.ui_full_us == 0 && ui_splash_timeline_home_input_enabled(&s_timing, since_d_ms))
    s_splash.ui_full_us = now;
  if (ui_splash_dissolve_done(&s_timing, since_d_ms)) {
    s_splash.active = false;
    s_splash.end_us = now;
    log_dissolve();
    return true;
  }
  draw_layer(now);
  return false;
}

uint64_t ui_splash_start_us(void) {
  return s_splash.start_us;
}

uint32_t ui_splash_frames_drawn(void) {
  return s_splash.frames;
}

uint64_t ui_splash_elapsed_us(void) {
  const uint64_t end = s_splash.active ? sceKernelGetProcessTimeWide() : s_splash.end_us;
  return end - s_splash.start_us;
}
