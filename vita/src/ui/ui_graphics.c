/**
 * @file ui_graphics.c
 * @brief Low-level drawing primitives implementation for VitaRPS5
 *
 * This module implements the foundational drawing functions used throughout
 * the UI system. All functions are optimized for PS Vita hardware constraints.
 *
 * Performance notes:
 * - draw_rounded_rectangle uses O(radius) instead of O(radius^2) algorithm
 * - draw_circle includes bounds checking to prevent expensive off-screen draws
 * - All functions use vita2d for hardware-accelerated rendering where possible
 */

// Include context.h BEFORE ui_internal.h to avoid circular dependency issues
// context.h -> ui.h has duplicate definitions with ui_types.h (included by ui_internal.h)
// Including context.h first ensures ui.h types take precedence
#include "context.h"

#include "ui/ui_graphics.h"
#include "ui/ui_internal.h"
#include "ui/ui_text.h"

#include <math.h>
#include <sys/param.h>  // For MIN macro

// ============================================================================
// Primitive Shape Drawing
// ============================================================================

/**
 * Draw a rounded rectangle
 *
 * Efficiently renders a rectangle with rounded corners using:
 * 1. Two center cross rectangles (horizontal and vertical)
 * 2. Row-by-row corner filling using circle equation
 *
 * This approach uses O(radius) draw calls instead of O(radius^2) pixel loops.
 */
void ui_draw_rounded_rect(int x, int y, int width, int height, int radius, uint32_t color) {
  // Fast path: no rounding needed
  if (radius <= 0) {
    vita2d_draw_rectangle(x, y, width, height, color);
    return;
  }

  // Clamp radius to prevent oversized corners
  int max_radius = MIN(width, height) / 2;
  if (radius > max_radius)
    radius = max_radius;

  // Main rectangle body (center cross)
  int body_w = width - 2 * radius;
  int body_h = height - 2 * radius;
  if (body_w > 0)
    vita2d_draw_rectangle(x + radius, y, body_w, height, color);
  if (body_h > 0)
    vita2d_draw_rectangle(x, y + radius, width, body_h, color);

  // Draw curved corners row-by-row (O(radius) draw calls instead of O(radius^2))
  const int radius_sq = radius * radius;
  for (int dy = 0; dy < radius; ++dy) {
    int dist = radius - dy;
    int inside = radius_sq - dist * dist;
    if (inside <= 0)
      continue;
    int dx = (int)ceilf(sqrtf((float)inside));
    if (dx <= 0)
      continue;

    int top_y = y + dy;
    int bottom_y = y + height - dy - 1;
    int left_start = x + radius - dx;
    int right_start = x + width - radius;

    vita2d_draw_rectangle(left_start, top_y, dx, 1, color);
    vita2d_draw_rectangle(right_start, top_y, dx, 1, color);
    vita2d_draw_rectangle(left_start, bottom_y, dx, 1, color);
    vita2d_draw_rectangle(right_start, bottom_y, dx, 1, color);
  }
}

/**
 * Draw a card with drop shadow
 *
 * Renders shadow first (4px offset), then card on top for proper layering.
 */
void ui_draw_card_with_shadow(int x, int y, int width, int height, int radius, uint32_t color) {
  // Render shadow first (offset by UI_SHADOW_OFFSET_PX pixels)
  uint32_t shadow_color = UI_COLOR_SHADOW;
  ui_draw_rounded_rect(x + UI_SHADOW_OFFSET_PX, y + UI_SHADOW_OFFSET_PX, width, height, radius,
                       shadow_color);

  // Render the actual card on top
  ui_draw_rounded_rect(x, y, width, height, radius, color);
}

/** The former disc's colour fixes, kept for every caller. */
static uint32_t circle_colour(uint32_t color) {
  // Fix problematic color values (vita2d rendering issue workaround)
  if (color == 0xFFFFFFFF)
    color = RGBA8(254, 254, 254, 255);
  // Ensure alpha channel is set
  if ((color & 0xFF000000) == 0)
    color |= 0xFF000000;
  return color;
}

static bool circle_off_screen(float cx, float cy, float radius) {
  return cx < -UI_OFFSCREEN_MARGIN || cx > VITA_WIDTH + UI_OFFSCREEN_MARGIN ||
         cy < -UI_OFFSCREEN_MARGIN || cy > VITA_HEIGHT + UI_OFFSCREEN_MARGIN || radius <= 0.0f ||
         radius > 1000.0f;
}

/**
 * Draw a filled circle
 *
 * VitaPlay 0.1.27: one GPU polygon instead of one 1x1 rectangle per pixel, so the 4x MSAA the UI
 * starts with smooths its edge (VitaMoon's theme_circle). The disc covers the same pixels as the
 * former raster: centre (cx + 0.5, cy + 0.5), radius + 0.5.
 */
void ui_draw_circle(int cx, int cy, int radius, uint32_t color) {
  if (radius <= 0)
    return;
  ui_draw_circle_f((float)cx + 0.5f, (float)cy + 0.5f, (float)radius + 0.5f, color);
}

void ui_draw_circle_f(float cx, float cy, float radius, uint32_t color) {
  if (circle_off_screen(cx, cy, radius))
    return;
  vita2d_draw_fill_circle(cx, cy, radius, circle_colour(color));
}

/**
 * Draw a circle outline
 *
 * VitaPlay 0.1.27: a ring UI_CIRCLE_RING_W px wide, one triangle strip from the frame's vertex
 * pool (VitaMoon's theme_ring), smoothed by MSAA. If the pool is full, the former 1 px segments.
 */
void ui_draw_circle_outline(int cx, int cy, int radius, uint32_t color) {
  const float fx = (float)cx + 0.5f, fy = (float)cy + 0.5f, r = (float)radius;
  if (circle_off_screen(fx, fy, r))
    return;
  const int segments = UI_CIRCLE_OUTLINE_SEGMENTS;
  const int count = 2 * (segments + 1);
  vita2d_color_vertex *v = vita2d_pool_memalign((unsigned int)(count * sizeof(vita2d_color_vertex)),
                                                sizeof(vita2d_color_vertex));
  if (v) {
    const uint32_t c = circle_colour(color);
    const float r0 = r - UI_CIRCLE_RING_W / 2.0f, r1 = r + UI_CIRCLE_RING_W / 2.0f;
    for (int i = 0; i <= segments; i++) {
      const float a = (2.0f * (float)M_PI) * (float)i / (float)segments;
      const float co = cosf(a), si = sinf(a);
      v[2 * i] = (vita2d_color_vertex){fx + r1 * co, fy + r1 * si, 0.5f, c};
      v[2 * i + 1] = (vita2d_color_vertex){fx + r0 * co, fy + r0 * si, 0.5f, c};
    }
    vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, v, (size_t)count);
    return;
  }
  float step = (2.0f * M_PI) / (float)segments;
  for (int i = 0; i < segments; i++) {
    float angle1 = i * step;
    float angle2 = (i + 1) * step;
    vita2d_draw_line(cx + cosf(angle1) * radius, cy + sinf(angle1) * radius,
                     cx + cosf(angle2) * radius, cy + sinf(angle2) * radius, color);
  }
}

/**
 * Draw a rectangle outline
 *
 * Draws a 1-pixel outline by rendering four 1-pixel lines for each edge.
 */
void ui_draw_rectangle_outline(int x, int y, int width, int height, uint32_t color) {
  // Top edge
  vita2d_draw_rectangle(x, y, width, 1, color);
  // Bottom edge
  vita2d_draw_rectangle(x, y + height - 1, width, 1, color);
  // Left edge
  vita2d_draw_rectangle(x, y, 1, height, color);
  // Right edge
  vita2d_draw_rectangle(x + width - 1, y, 1, height, color);
}
