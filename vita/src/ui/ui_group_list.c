/**
 * @file ui_group_list.c
 * @brief C07 GroupList (SPEC.md C07), drawn as VitaMoon's settings categories since VitaPlay beta
 * 2: an icon and the name in Inter 16, a rounded highlight on the current group, brighter while the
 * list has focus.
 */

#include "ui/ui_group_list.h"

#include <vita2d.h>

#include "ui/ui_shapes.h"
#include "ui/ui_text.h"

void ui_group_list_init(UiGroupList *list, const char *const *names, int count) {
  list->names = names;
  list->count = count > UI_GROUP_MAX ? UI_GROUP_MAX : count;
  list->current = 0;
  list->focused = false;
  for (int i = 0; i < list->count; i++) {
    list->visible[i] = (UiRect){UI_PAGE_GROUP_X, UI_PAGE_BODY_Y + i * UI_GROUP_ROW_H,
                                UI_PAGE_GROUP_W, UI_GROUP_ROW_H};
    list->hit[i] = ui_rect_hit_from_visible(list->visible[i], UI_TAP_MIN, UI_TAP_MIN);
    list->focus_label_w[i] = ui_text_face_width(UI_FACE_T28, names[i]);
    list->icons[i] = NULL;
  }
}

void ui_group_list_set_icons(UiGroupList *list, vita2d_texture *const *icons, int count) {
  for (int i = 0; i < list->count; i++)
    list->icons[i] = i < count ? icons[i] : NULL;
}

void ui_group_list_set_current(UiGroupList *list, int index) {
  if (index >= list->count)
    index = list->count - 1;
  list->current = index < 0 ? 0 : index;
}

void ui_group_list_draw(const UiGroupList *list) {
  for (int i = 0; i < list->count; i++) {
    const UiRect row = list->visible[i];
    const bool current = i == list->current;
    const UiRect pill = {row.x, row.y + UI_GROUP_PILL_INSET, row.w,
                         row.h - 2 * UI_GROUP_PILL_INSET};
    if (current) {
      ui_shape9_draw(
          UI_SHAPE9_SM, pill,
          ui_layer_color(UI_WHITE_PCT(list->focused ? UI_GROUP_FOCUS_PCT : UI_GROUP_CURRENT_PCT)));
      if (list->focused) /* VitaPlay: the white focus ring where the focus is */
        ui_shape9_draw(UI_SHAPE9_FOCUS, pill, UI_WHITE_PCT(100));
    }
    const uint32_t colour = current ? UI_TEXT : UI_TEXT_2;
    int text_x = row.x + UI_GROUP_PAD;
    if (list->icons[i]) {
      const float scale = (float)UI_GROUP_ICON / (float)vita2d_texture_get_width(list->icons[i]);
      vita2d_draw_texture_tint_scale(list->icons[i], (float)text_x,
                                     (float)(row.y + (row.h - UI_GROUP_ICON) / 2), scale, scale,
                                     ui_layer_color(colour));
      text_x += UI_GROUP_ICON + UI_GROUP_ICON_GAP;
    }
    ui_text_draw_face_centered_v(UI_FACE_T16, text_x, row.y, row.h, colour, list->names[i]);
  }
}

UiEvent ui_group_list_input(UiGroupList *list, const UiInput *in) {
  if (list->count == 0)
    return UI_EVENT_NONE;

  int target = list->current;
  if (in->pressed & UI_BTN_L)
    target = (list->current + list->count - 1) % list->count;
  else if (in->pressed & UI_BTN_R)
    target = (list->current + 1) % list->count;
  else if ((in->repeat & UI_BTN_UP) && list->current > 0)
    target = list->current - 1;
  else if ((in->repeat & UI_BTN_DOWN) && list->current < list->count - 1)
    target = list->current + 1;
  else if (in->pressed & (UI_BTN_CONFIRM | UI_BTN_RIGHT))
    return UI_EVENT_ACTIVATED;
  else if (in->pressed & UI_BTN_CANCEL)
    return UI_EVENT_CANCELLED;
  else if (ui_touch_tap(in)) {
    for (int i = 0; i < list->count; i++) {
      if (ui_rect_contains(list->hit[i], in->touch.x, in->touch.y)) {
        list->current = i;
        return UI_EVENT_MOVED;
      }
    }
    return UI_EVENT_NONE;
  }

  if (target == list->current)
    return UI_EVENT_NONE;
  list->current = target;
  return UI_EVENT_MOVED;
}
