/**
 * @file ui_graphics.h
 * @brief Low-level drawing primitives for VitaRPS5 UI
 *
 * This module provides the foundational drawing functions used throughout
 * the UI system. All functions use vita2d for rendering and follow the
 * ABGR color format convention.
 *
 * Functions are optimized for PS Vita constraints (960x544, limited CPU/GPU).
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// ============================================================================
// Primitive Shape Drawing
// ============================================================================

/**
 * Draw a rounded rectangle
 *
 * Efficiently draws a rectangle with rounded corners using O(radius) draw
 * calls instead of O(radius^2). Uses a cross-shaped body with row-by-row
 * corner filling for optimal performance.
 *
 * @param x Left edge X coordinate
 * @param y Top edge Y coordinate
 * @param width Rectangle width in pixels
 * @param height Rectangle height in pixels
 * @param radius Corner radius in pixels (clamped to min(width, height)/2)
 * @param color ABGR color value
 *
 * @note If radius <= 0, falls back to standard rectangle
 * @note Radius is automatically clamped if too large for dimensions
 */
void ui_draw_rounded_rect(int x, int y, int width, int height, int radius, uint32_t color);

/**
 * Draw a filled circle
 *
 * VitaPlay 0.1.27: one GPU polygon (vita2d_draw_fill_circle), its edge smoothed by the 4x MSAA
 * the UI starts with, as VitaMoon does. Covers the same pixels as the former pixel-by-pixel disc:
 * centre (cx + 0.5, cy + 0.5), radius + 0.5.
 *
 * @param cx Center X coordinate
 * @param cy Center Y coordinate
 * @param radius Circle radius in pixels
 * @param color ABGR color value
 *
 * @note Skips circles far off screen or with a radius outside [1,1000]
 * @note Fixes problematic color values (0xFFFFFFFF -> 0xFFFEFEFE)
 * @note Ensures alpha channel is set if missing
 */
void ui_draw_circle(int cx, int cy, int radius, uint32_t color);

/**
 * ui_draw_circle_f() - A filled circle at an exact centre and radius (one GPU polygon, smoothed by
 * MSAA). For shapes that must sit exactly in another, such as a switch's knob in its track.
 */
void ui_draw_circle_f(float cx, float cy, float radius, uint32_t color);

/**
 * Draw a circle outline
 *
 * VitaPlay 0.1.27: a ring of UI_CIRCLE_RING_W px drawn as one triangle strip (as VitaMoon's
 * theme_ring), smoothed by MSAA; falls back to line segments if the frame's vertex pool is full.
 *
 * @param cx Center X coordinate
 * @param cy Center Y coordinate
 * @param radius Circle radius in pixels
 * @param color ABGR color value
 */
void ui_draw_circle_outline(int cx, int cy, int radius, uint32_t color);

#ifdef __cplusplus
}
#endif
