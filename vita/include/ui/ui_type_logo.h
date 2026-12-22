/**
 * @file ui_type_logo.h
 * @brief The console's type, "PS5" or "PS4", in the tile of Home's large card and of Connecting
 *
 * VitaPlay 0.1.27: written in Poppins 40 (UI_FACE_T40) instead of cropped from VitaRPS5's
 * PS5_logo.png and ps4.png, whose "5" sat 2 px higher and further apart than "PS" (Louis's photo
 * of 0.1.26). Centred on the letters' ink: the advance width and the capital height.
 */

#pragma once

#include <stdint.h>

#include "ui/ui_component.h"

/** Which console type to write. */
typedef enum ui_type_logo_t {
  UI_TYPE_LOGO_PS5 = 0,
  UI_TYPE_LOGO_PS4,
} UiTypeLogo;

/**
 * ui_type_logo_draw() - Write @kind's name centred in @box.
 * @kind:  PS5 or PS4.
 * @box:   the tile to centre in.
 * @color: the text colour (the current layer alpha applies).
 */
void ui_type_logo_draw(UiTypeLogo kind, UiRect box, uint32_t color);
