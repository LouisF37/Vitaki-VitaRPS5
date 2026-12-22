/**
 * @file ui_type_logo.c
 * @brief The console's type, "PS5" or "PS4", written in Poppins 40 (see ui_type_logo.h)
 */

#include "ui/ui_type_logo.h"

#include "ui/ui_text.h"
#include "ui/ui_theme.h"

void ui_type_logo_draw(UiTypeLogo kind, UiRect box, uint32_t color) {
  const char *name = kind == UI_TYPE_LOGO_PS5 ? "PS5" : "PS4";
  const int w = ui_text_face_width(UI_FACE_T40, name);
  /* The capitals and figures stand UI_LOGO_CAP_H above the baseline: centring that height in the
   * box centres the ink, whatever the line's ascent and descent. */
  const int baseline = box.y + (box.h + UI_LOGO_CAP_H) / 2;
  ui_text_draw_face(UI_FACE_T40, box.x + (box.w - w) / 2, baseline, color, name);
}
