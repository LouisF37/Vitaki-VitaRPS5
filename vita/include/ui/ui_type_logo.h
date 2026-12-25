/**
 * @file ui_type_logo.h
 * @brief The console's type, "PS5" or "PS4", in the tile of Home's large card and of Connecting
 *
 * VitaPlay 0.1.30: a picture for each, drawn by tools/dev/console_logo.py from Poppins, whose
 * letters and figure stand at the same height and as far from one another. Written with the font
 * (0.1.27, 0.1.28), the 5 always sat higher than the P or closer to the S.
 */

#pragma once

#include <stdint.h>

#include "ui/ui_component.h"

/** Which console type to write. */
typedef enum ui_type_logo_t {
  UI_TYPE_LOGO_PS5 = 0,
  UI_TYPE_LOGO_PS4,
  UI_TYPE_LOGO_COUNT
} UiTypeLogo;

/** ui_type_logo_init() - Load both pictures. Once, at start-up. */
void ui_type_logo_init(void);

/**
 * ui_type_logo_draw() - Draw @kind's name centred in @box.
 * @kind:  PS5 or PS4.
 * @box:   the tile to centre in.
 * @color: the text colour (the current layer alpha applies).
 */
void ui_type_logo_draw(UiTypeLogo kind, UiRect box, uint32_t color);
