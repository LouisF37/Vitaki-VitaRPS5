/**
 * @file ui_options_column.c
 * @brief C05 OptionsColumn (SPEC.md C05)
 */

#include "ui/ui_options_column.h"

#include <string.h>

#include <vita2d.h>

#include "ui/ui_animation.h"
#include "ui/ui_chrome_layout.h"
#include "ui/ui_constants.h"
#include "ui/ui_kit.h"
#include "ui/ui_motion.h"
#include "ui/ui_shapes.h"
#include "ui/ui_text.h"
#include "ui/ui_theme.h"

static const char SUBTITLE[] = "Options";

static int measure_t20(const char *s, void *ctx) {
  (void)ctx;
  return ui_text_face_width(UI_FACE_T20, s);
}

/** How far in the column is, 0 (off screen) to 1 (settled). */
static float slide_progress(const UiOptionsColumn *col) {
  const float target = col->open ? 1.0f : 0.0f;
  if (col->slide_start_us == 0)
    return target;
  const float t =
      ui_motion_progress(ui_anim_elapsed_ms(col->slide_start_us), 0.0f, (float)UI_OPTS_SLIDE_MS);
  return col->slide_from + (target - col->slide_from) * UI_EASE_OUT(t);
}

/* 0.1.27: the sheet ends one padding under its last row, instead of running empty to the bottom
 * (0.1.26 drew three rows of Options over a tall black sheet). */
static int sheet_height(int rows) {
  const int h = (UI_SHEET_ROW_Y - UI_SHEET_Y) + rows * UI_HM_LIST_PITCH -
                (UI_HM_LIST_PITCH - UI_HM_LIST_ROW_H) + UI_SHEET_PAD;
  return rows <= 0 || h > UI_SHEET_H ? UI_SHEET_H : h;
}

void ui_options_column_init(UiOptionsColumn *col) {
  memset(col, 0, sizeof(*col));
  for (int i = 0; i < UI_OPTS_MAX_ROWS; i++) {
    const int y = UI_SHEET_ROW_Y + i * UI_HM_LIST_PITCH;
    col->row_visible[i] =
        (UiRect){UI_SHEET_X + UI_SHEET_PAD, y, UI_SHEET_W - 2 * UI_SHEET_PAD, UI_HM_LIST_ROW_H};
    col->row_hit[i] = col->row_visible[i];
  }
  col->column_hit = (UiRect){UI_SHEET_X, UI_SHEET_Y, UI_SHEET_W, UI_SHEET_H};
}

void ui_options_column_open(UiOptionsColumn *col) {
  col->slide_from = slide_progress(col);
  col->slide_start_us = ui_anim_now_us();
  col->open = true;
  col->focus = 0;
}

static void ui_options_column_close(UiOptionsColumn *col) {
  if (!col->open)
    return;
  col->slide_from = slide_progress(col);
  col->slide_start_us = ui_anim_now_us();
  col->open = false;
}

void ui_options_column_close_now(UiOptionsColumn *col) {
  col->open = false;
  col->slide_start_us = 0;
}

void ui_options_column_set_rows(UiOptionsColumn *col, const char *name, const UiOptionsRow *rows,
                                int count) {
  if (strncmp(col->name_src, name, sizeof(col->name_src) - 1) != 0) {
    strncpy(col->name_src, name, sizeof(col->name_src) - 1);
    col->name_src[sizeof(col->name_src) - 1] = '\0';
    ui_ellipsize_to_fit(col->name_src, UI_SHEET_W - 2 * UI_SHEET_PAD, measure_t20, NULL, col->name,
                        sizeof(col->name));
  }
  col->count = count < UI_OPTS_MAX_ROWS ? count : UI_OPTS_MAX_ROWS;
  memcpy(col->rows, rows, (size_t)col->count * sizeof(rows[0]));
  if (col->focus >= col->count)
    col->focus = col->count > 0 ? col->count - 1 : 0;
  col->column_hit = (UiRect){UI_SHEET_X, UI_SHEET_Y, UI_SHEET_W, sheet_height(col->count)};
}

float ui_options_column_behind_alpha(const UiOptionsColumn *col) {
  const float dim = (float)UI_OPTS_BEHIND_PCT / 100.0f;
  return 1.0f - (1.0f - dim) * slide_progress(col);
}

/* Beta 3: the same sheet as Quick settings (mock-up 2): an opaque card at the right, the
 * console's name and "Options", then one row per option. It slides in from the right edge. */
void ui_options_column_draw(const UiOptionsColumn *col) {
  const float p = slide_progress(col);
  if (p <= 0.0f)
    return;
  const int dx = (int)((1.0f - p) * (float)(VITA_WIDTH - UI_SHEET_X) + 0.5f);
  const UiRect sheet = {UI_SHEET_X + dx, UI_SHEET_Y, UI_SHEET_W, sheet_height(col->count)};
  ui_shape9_draw(UI_SHAPE9_LG, sheet, UI_ST_PICK_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, sheet, UI_WHITE_PCT(12));
  const int x = UI_SHEET_X + UI_SHEET_PAD + dx;
  ui_text_draw_face_centered_v(UI_FACE_T20, x, UI_SHEET_Y + 12, 28, UI_TEXT, col->name);
  ui_text_draw_face_centered_v(UI_FACE_T14, x, UI_SHEET_Y + 40, 20, UI_TEXT_3, SUBTITLE);
  for (int i = 0; i < col->count; i++) {
    UiRect r = col->row_visible[i];
    r.x += dx;
    if (col->rows[i].danger) {
      ui_kit_card(r, i == col->focus);
      ui_text_draw_face_centered_v(UI_FACE_T16, r.x + UI_HM_ROW_PAD, r.y, r.h, UI_ERR,
                                   col->rows[i].label);
      continue;
    }
    ui_kit_row(r, col->rows[i].label, col->rows[i].value, UI_KIT_ROW_ACTION, false, i == col->focus,
               col->rows[i].disabled);
  }
}

/** Activate the focused row unless it is disabled. */
static UiEvent activate_focused(UiOptionsColumn *col) {
  if (col->rows[col->focus].disabled)
    return UI_EVENT_NONE;
  col->activated = col->rows[col->focus].id;
  return UI_EVENT_ACTIVATED;
}

UiEvent ui_options_column_input(UiOptionsColumn *col, const UiInput *in) {
  if (!col->open)
    return UI_EVENT_NONE;

  if (in->pressed & (UI_BTN_OPTIONS | UI_BTN_CANCEL | UI_BTN_CLEAR)) {
    ui_options_column_close(col);
    return UI_EVENT_CANCELLED;
  }
  if ((in->repeat & UI_BTN_UP) && col->focus > 0) {
    col->focus--;
    return UI_EVENT_MOVED;
  }
  if ((in->repeat & UI_BTN_DOWN) && col->focus < col->count - 1) {
    col->focus++;
    return UI_EVENT_MOVED;
  }
  if (col->count > 0 && (in->pressed & UI_BTN_CONFIRM))
    return activate_focused(col);

  if (ui_touch_tap(in)) {
    for (int i = 0; i < col->count; i++) {
      if (!ui_rect_contains(col->row_hit[i], in->touch.x, in->touch.y))
        continue;
      col->focus = i;
      return col->rows[i].disabled ? UI_EVENT_MOVED : activate_focused(col);
    }
    if (!ui_rect_contains(col->column_hit, in->touch.x, in->touch.y)) {
      ui_options_column_close(col);
      return UI_EVENT_CANCELLED;
    }
  }
  return UI_EVENT_NONE;
}
