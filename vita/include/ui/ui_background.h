/**
 * @file ui_background.h
 * @brief C27 Background: the picture behind every screen (SPEC.md C27)
 *
 * Five scenes, chosen by context.config.background (read every frame): Light (default), Halo,
 * Swell, Crest (ui_bg_scenes.c) and Legacy VitaRPS5 (Mauricio's waves). All are coloured vertices,
 * recomputed on the CPU every UI_BG_UPDATE_US into static arrays and copied into vita2d's per-frame
 * pool to draw; with Animations Off (config background_animation) a scene is built once and held
 * still. Draw calls: Light 5, Halo 3, Swell 14, Crest 5, Legacy 12 (+3 for its Home vignette).
 * Nothing is drawn during a stream (the UI loop skips the menus).
 */
#pragma once

#include <stdbool.h>

/**
 * ui_background_init() - Build the static geometry (Legacy's gradient, glow, dust and vignette).
 * Call once from init_ui(). Safe to call before the first frame is drawn.
 */
void ui_background_init(void);

/**
 * ui_background_prepare() - Start the menu frame's vertex pool (vita2d_pool_reset()).
 * @slow: unused, kept for the callers.
 *
 * Call once per menu frame before opening the scene with vita2d_start_drawing_advanced(NULL, 0),
 * which, unlike vita2d_start_drawing(), does not reset the pool itself.
 */
void ui_background_prepare(bool slow);

/**
 * ui_background_draw() - Draw the selected scene over the whole screen.
 * @slow: true on the Connecting and Reconnecting screens; the vertices then update at half rate.
 *
 * Call first in the frame, after the screen is cleared. Recomputes the scene's vertices when due
 * (never with Animations Off unless the scene, theme or Swell's hour changed), then issues the
 * draws. Performs no heap allocation.
 */
void ui_background_draw(bool slow);

/**
 * ui_background_draw_home_vignette() - Draw Legacy's Home vignette over the scene (nothing for the
 * other scenes, which are dark enough at the edges already).
 *
 * Three gradient layers (right edge, left edge, top and bottom). Their alpha is scaled by
 * ui_layer_factor(), so they fade with the rest of Home.
 */
void ui_background_draw_home_vignette(void);

#include "ui/ui_bg_scenes.h"
/**
 * ui_bg_mesh_draw() - Draw a mesh built with ui_bg_scenes.h (an animation's strokes and bars),
 * copying its vertices into vita2d's per-frame pool, their alpha times @alpha and the layer
 * opacity. No heap allocation.
 */
void ui_bg_mesh_draw(const UiBgMesh *mesh, float alpha);
