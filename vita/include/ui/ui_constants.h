/**
 * @file ui_constants.h
 * @brief Shared UI constants: screen size, paths, switches. Layout, colour and type tokens live in
 * ui_theme.h.
 *
 * Color format: ABGR (vita2d native format)
 * Use RGBA8(r,g,b,a) macro for conversion from standard RGBA
 */

#pragma once

// ============================================================================
// Screen Dimensions
// ============================================================================
#define VITA_WIDTH 960
#define VITA_HEIGHT 544

// Touch panel dimensions (native resolution)
#define VITA_TOUCH_PANEL_WIDTH 1920
#define VITA_TOUCH_PANEL_HEIGHT 1088

// ============================================================================
// Card Cache
// ============================================================================
#define CARD_CACHE_UPDATE_INTERVAL_US (10 * 1000000)  // 10 seconds

// ============================================================================
// Texture Paths
// ============================================================================
#define TEXTURE_PATH "app0:/assets/"

// ============================================================================
// Debug Menu
// ============================================================================
#ifndef VITARPS5_DEBUG_MENU
#define VITARPS5_DEBUG_MENU 0
#endif

// ============================================================================
// Graphics Primitives (ui_graphics.c)
// ============================================================================
#define UI_CIRCLE_OUTLINE_SEGMENTS \
  16  // Segments for circle outlines (reduced from 48 for PS Vita GPU performance)
#define UI_OFFSCREEN_MARGIN 100  // Margin for offscreen culling
/* VitaPlay 0.1.27: width of a circle outline drawn as a ring (ui_draw_circle_outline). */
#define UI_CIRCLE_RING_W 1.5f

// ============================================================================
// Controller presets
// ============================================================================
#define CTRL_PRESET_COUNT 3  // Number of controller presets (Custom 1, 2, 3)
