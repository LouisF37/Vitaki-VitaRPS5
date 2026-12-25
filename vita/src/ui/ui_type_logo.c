/**
 * @file ui_type_logo.c
 * @brief The console's type, "PS5" or "PS4" (see ui_type_logo.h)
 */

#include "ui/ui_type_logo.h"

#include <stddef.h>

#include <vita2d.h>

#include "ui/ui_internal.h"
#include "ui/ui_theme.h"

static vita2d_texture *s_logo[UI_TYPE_LOGO_COUNT];

void ui_type_logo_init(void) {
  s_logo[UI_TYPE_LOGO_PS5] = ui_load_png_linear("app0:/assets/logo_ps5.png");
  s_logo[UI_TYPE_LOGO_PS4] = ui_load_png_linear("app0:/assets/logo_ps4.png");
}

void ui_type_logo_draw(UiTypeLogo kind, UiRect box, uint32_t color) {
  vita2d_texture *logo = s_logo[kind];
  if (!logo)
    return;
  /* Whole pixels, one for one: the picture is drawn as it was made. */
  const int x = box.x + (box.w - (int)vita2d_texture_get_width(logo)) / 2;
  const int y = box.y + (box.h - (int)vita2d_texture_get_height(logo)) / 2;
  vita2d_draw_texture_tint(logo, (float)x, (float)y, ui_layer_color(color));
}
