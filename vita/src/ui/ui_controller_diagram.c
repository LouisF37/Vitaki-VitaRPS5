/**
 * @file ui_controller_diagram.c
 * @brief The front and rear art of the PS Vita on the Controller page
 *
 * Both pictures are white on transparent (vita/res/assets), read by the start-up preload. The
 * Controller page draws everything else: callouts, the zone grid, footers and buttons.
 *
 * VitaPlay 0.1.31: the 700 lines that drew a Vita out of lines and circles when a picture was
 * missing are gone (the pictures are in the app), and so is the clean-up of their edges at each
 * launch, done once in the files.
 */

#include "ui/ui_controller_diagram.h"

#include <math.h>
#include <string.h>

#include "ui/ui_constants.h"
#include "ui/ui_internal.h"

void ui_diagram_render(DiagramState *state, int x, int y, int w, int h) {
  vita2d_texture *art = state->mode == CTRL_VIEW_BACK ? state->texture_back : state->texture_front;
  if (!art)
    return;
  const float tex_w = (float)vita2d_texture_get_width(art);
  const float tex_h = (float)vita2d_texture_get_height(art);
  const float scale = fminf((float)w / tex_w, (float)h / tex_h);
  vita2d_draw_texture_scale(art, (float)x + ((float)w - tex_w * scale) / 2.0f,
                            (float)y + ((float)h - tex_h * scale) / 2.0f, scale, scale);
}

void ui_diagram_init(DiagramState *state) {
  memset(state, 0, sizeof(DiagramState));
  state->mode = CTRL_VIEW_FRONT;
  state->texture_front = ui_load_png_linear(TEXTURE_PATH "controller_front.png");
  state->texture_back = ui_load_png_linear(TEXTURE_PATH "controller_back_clean.png");
}
