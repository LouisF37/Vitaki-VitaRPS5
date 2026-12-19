/**
 * @file ui_category_bar.c
 * @brief C01 CategoryBar, drawn as VitaMoon's side menu since VitaPlay beta 2 (SPEC.md C01)
 */

#include "ui/ui_category_bar.h"

#include "ui/ui_animation.h"
#include "ui/ui_gesture.h"
#include "ui/ui_motion.h"
#include "ui/ui_shapes.h"
#include "ui/ui_text.h"

/** Top of row @index: the rows stack from UI_SIDE_Y; the last (Quit) sits apart at the bottom. */
static int row_top(int index) {
  if (index == UI_CAT_COUNT - 1)
    return UI_SIDE_LAST_Y;
  return UI_SIDE_Y + index * (UI_SIDE_ROW_H + UI_SIDE_GAP);
}

/** The rows do not move with the focus: one rect per row, drawn and hit alike. */
static void layout_rects(UiCategoryBar *bar) {
  for (int i = 0; i < UI_CAT_COUNT; i++) {
    bar->visible[i] = (UiRect){UI_SIDE_X, row_top(i), UI_SIDE_W, UI_SIDE_ROW_H};
    bar->hit[i] = bar->visible[i];
  }
}

void ui_category_bar_init(UiCategoryBar *bar, vita2d_texture *const icons[UI_CAT_COUNT],
                          const char *const labels[UI_CAT_COUNT]) {
  for (int i = 0; i < UI_CAT_COUNT; i++) {
    bar->icons[i] = icons[i];
    bar->labels[i] = labels[i];
    bar->from_cx[i] = 0.0f;
    bar->from_scale[i] = 1.0f;
    bar->from_opacity[i] = 1.0f;
    bar->from_label[i] = 1.0f;
  }
  bar->focus = 0;
  bar->slide_start_us = 0;
  bar->swipe_active = false;
  bar->swipe_base = 0;
  layout_rects(bar);
}

void ui_category_bar_set_focus(UiCategoryBar *bar, int index) {
  bar->focus = index < 0 ? 0 : (index >= UI_CAT_COUNT ? UI_CAT_COUNT - 1 : index);
  bar->slide_start_us = 0;
  layout_rects(bar);
}

/** Eased progress (0..1) of the focus fade; 1 when settled. */
static float fade_progress(const UiCategoryBar *bar) {
  if (!bar->slide_start_us)
    return 1.0f;
  return UI_EASE_OUT(ui_motion_progress(ui_anim_elapsed_ms(bar->slide_start_us), 0.0f, UI_D2_MS));
}

void ui_category_bar_draw(const UiCategoryBar *bar) {
  const float p = fade_progress(bar);

  /* The rule between the menu and the content. */
  vita2d_draw_rectangle((float)UI_SIDE_DIVIDER_X, (float)UI_SIDE_Y, 1.0f, (float)UI_SIDE_DIVIDER_H,
                        ui_layer_color(UI_LINE_FAINT));

  for (int i = 0; i < UI_CAT_COUNT; i++) {
    const UiRect r = bar->visible[i];
    const bool on = i == bar->focus;
    if (on) {
      ui_shape9_draw(UI_SHAPE9_SM, r,
                     ui_layer_color(ui_color_scale_alpha(UI_WHITE_PCT(UI_SIDE_FOCUS_PCT), p)));
    }
    const uint32_t colour = on ? UI_TEXT : UI_TEXT_2;
    vita2d_texture *icon = bar->icons[i];
    if (icon) {
      const float scale = (float)UI_SIDE_ICON / (float)vita2d_texture_get_width(icon);
      vita2d_draw_texture_tint_scale(icon, (float)(r.x + UI_SIDE_ICON_X),
                                     (float)(r.y + (r.h - UI_SIDE_ICON) / 2), scale, scale,
                                     ui_layer_color(colour));
    }
    ui_text_draw_face_centered_v(UI_FACE_T16, r.x + UI_SIDE_TEXT_X, r.y, r.h, colour,
                                 bar->labels[i]);
  }
}

/**
 * swipe_target() - Category a horizontal swipe points at: the focus when the swipe began plus
 * whole steps of finger travel (swipe left = next), clamped. The swipe may start anywhere on the
 * screen; it counts only when it locked to the horizontal axis. Returns the current focus when
 * no such swipe is under way.
 */
static int swipe_target(UiCategoryBar *bar, const UiTouch *touch) {
  if (!touch->down || touch->swipe_axis != UI_GESTURE_AXIS_HORIZONTAL) {
    bar->swipe_active = false;
    return bar->focus;
  }
  if (!bar->swipe_active) {
    bar->swipe_active = true;
    bar->swipe_base = bar->focus;
  }
  const int target = bar->swipe_base + ui_gesture_swipe_steps(-touch->dx, UI_CAT_SWIPE_PX);
  return target < 0 ? 0 : (target >= UI_CAT_COUNT ? UI_CAT_COUNT - 1 : target);
}

UiEvent ui_category_bar_input(UiCategoryBar *bar, const UiInput *in) {
  int target = swipe_target(bar, &in->touch);

  if (target == bar->focus) {
    if ((in->pressed & UI_BTN_L) || (in->repeat & UI_BTN_LEFT)) {
      target--;
    } else if ((in->pressed & UI_BTN_R) || (in->repeat & UI_BTN_RIGHT)) {
      target++;
    } else if (ui_touch_tap(in)) {
      for (int i = 0; i < UI_CAT_COUNT; i++) {
        if (ui_rect_contains(bar->hit[i], in->touch.x, in->touch.y)) {
          target = i;
          break;
        }
      }
    }
  }

  if (target < 0 || target >= UI_CAT_COUNT || target == bar->focus)
    return UI_EVENT_NONE;

  bar->focus = target;
  bar->slide_start_us = ui_anim_now_us();
  layout_rects(bar);
  return UI_EVENT_MOVED;
}
