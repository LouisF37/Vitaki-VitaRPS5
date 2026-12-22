/**
 * @file ui_type_logo.c
 * @brief The console's type, "PS5" or "PS4", written in Poppins 40 (see ui_type_logo.h)
 */

#include "ui/ui_type_logo.h"

#include "ui/ui_text.h"
#include "ui/ui_theme.h"

void ui_type_logo_draw(UiTypeLogo kind, UiRect box, uint32_t color) {
  /* VitaPlay 0.1.28: Poppins' figures stand taller than its capitals (5: 726 units, 4: 716, P:
   * 697), so in one string the 5's flat top sat 1.5 px above the P's. The figure is written alone,
   * a size smaller, and tucked in to keep the same gap as between P and S. */
  const bool ps5 = kind == UI_TYPE_LOGO_PS5;
  const char *figure = ps5 ? "5" : "4";
  const int fig_px = ps5 ? UI_LOGO_FIG5_PX : UI_LOGO_FIG4_PX;
  const int tuck = ps5 ? UI_LOGO_FIG5_TUCK : UI_LOGO_FIG4_TUCK;
  const int w_letters = ui_text_face_width(UI_FACE_T40, "PS");
  const int w = w_letters - tuck + ui_text_face_width_px(UI_FACE_T40, fig_px, figure);
  /* The capitals stand UI_LOGO_CAP_H above the baseline: centring that height in the box centres
   * the ink, whatever the line's ascent and descent. */
  const int baseline = box.y + (box.h + UI_LOGO_CAP_H) / 2;
  const int x = box.x + (box.w - w) / 2;
  ui_text_draw_face(UI_FACE_T40, x, baseline, color, "PS");
  ui_text_draw_face_px(UI_FACE_T40, fig_px, x + w_letters - tuck, baseline, color, figure);
}
