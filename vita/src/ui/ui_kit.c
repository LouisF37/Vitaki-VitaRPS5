/**
 * @file ui_kit.c
 * @brief VitaPlay beta 3: the drawing pieces the redesigned screens share (see ui_kit.h)
 */

#include "ui/ui_kit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <vita2d.h>

#include "ui/ui_chrome_layout.h"
#include "ui/ui_constants.h"
#include "ui/ui_graphics.h"
#include "ui/ui_internal.h"
#include "ui/ui_motion.h"
#include "ui/ui_shapes.h"
#include "ui/ui_text.h"
#include "ui/ui_theme.h"

#define RING_OUT (UI_FOCUS_RING_GAP + UI_FOCUS_RING_W)
static const char CHEVRON[] = "\xE2\x80\xBA"; /* › */

/**
 * glide() - Where the ring is on its way to @to (VitaPlay 0.1.31). It glides for UI_RING_GLIDE_MS
 * between elements of one list or one row, near each other; anywhere else, and after a picture
 * without a ring, it is at once in its place. What a press does never waits for it.
 */
static UiRect glide(UiRect to) {
  static UiRect s_from, s_to;
  static uint64_t s_start_us = 0, s_drawn_us = 0;
  const uint64_t now = ui_anim_now_us();
  if (now == s_drawn_us)
    return to; /* a second ring in the same picture */
  const float t = ui_motion_progress((float)(now - s_start_us) / 1000.0f, 0, UI_RING_GLIDE_MS);
  const float k = UI_EASE_OUT(t);
  const UiRect at = {s_from.x + (int)((float)(s_to.x - s_from.x) * k),
                     s_from.y + (int)((float)(s_to.y - s_from.y) * k), s_to.w, s_to.h};
  const bool followed = now - s_drawn_us < 50000;
  s_drawn_us = now;
  if (to.x == s_to.x && to.y == s_to.y && to.w == s_to.w && to.h == s_to.h)
    return t < 1.0f ? at : to;
  const bool near = to.w == s_to.w && to.h == s_to.h && (to.x == at.x || to.y == at.y) &&
                    abs(to.x - at.x) + abs(to.y - at.y) <= UI_RING_GLIDE_MAX_PX;
  s_to = to;
  if (!followed || !near) {
    s_start_us = 0;
    s_from = to;
    return to;
  }
  s_from = at;
  s_start_us = now;
  return at;
}

void ui_kit_ring(UiRect r) {
  r = glide(r);
  ui_shape9_draw(UI_SHAPE9_FOCUS,
                 (UiRect){r.x - RING_OUT, r.y - RING_OUT, r.w + 2 * RING_OUT, r.h + 2 * RING_OUT},
                 UI_HM_FOCUS_RING);
}

void ui_kit_card(UiRect r, bool focused) {
  ui_shape9_draw(UI_SHAPE9_LG, r, focused ? UI_HM_CARD_FOCUS_FILL : UI_HM_CARD_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, r, UI_HM_CARD_BORDER);
  if (focused)
    ui_kit_ring(r);
}

void ui_kit_side_card(UiRect r) {
  ui_shape9_draw(UI_SHAPE9_LG, r, UI_HM_SIDE_FILL);
  ui_shape9_draw(UI_SHAPE9_LG_BORDER, r, UI_HM_CARD_BORDER);
}

/* Dashes along one straight edge: 6 px on, 4 off, centred on the edge's length. */
static void dashes(int x, int y, int len, bool horizontal, uint32_t colour) {
  const int on = 6, period = 10;
  const int count = (len + (period - on)) / period;
  const int start = (len - (count * period - (period - on))) / 2;
  for (int i = 0; i < count; i++) {
    const int p = start + i * period;
    if (horizontal)
      vita2d_draw_rectangle((float)(x + p), (float)y, (float)on, 1.0f, colour);
    else
      vita2d_draw_rectangle((float)x, (float)(y + p), 1.0f, (float)on, colour);
  }
}

void ui_kit_dashed_card(UiRect r, bool focused) {
  const uint32_t c = ui_layer_color(UI_HM_DASH);
  const int cap = UI_R_LG;
  if (focused)
    ui_shape9_draw(UI_SHAPE9_LG, r, UI_HM_CARD_FOCUS_FILL);
  /* The corners come from the border shape drawn into a box of two caps at each corner. */
  const UiRect corners[4] = {{r.x, r.y, 2 * cap, 2 * cap},
                             {r.x + r.w - 2 * cap, r.y, 2 * cap, 2 * cap},
                             {r.x, r.y + r.h - 2 * cap, 2 * cap, 2 * cap},
                             {r.x + r.w - 2 * cap, r.y + r.h - 2 * cap, 2 * cap, 2 * cap}};
  vita2d_enable_clipping();
  for (int i = 0; i < 4; i++) {
    const int cx = (i % 2 == 0) ? r.x : r.x + r.w - cap;
    const int cy = (i < 2) ? r.y : r.y + r.h - cap;
    vita2d_set_clip_rectangle(cx, cy, cx + cap, cy + cap);
    ui_shape9_draw(UI_SHAPE9_LG_BORDER, corners[i], UI_HM_DASH);
  }
  vita2d_set_clip_rectangle(0, 0, VITA_WIDTH, VITA_HEIGHT);
  vita2d_disable_clipping();
  dashes(r.x + cap, r.y, r.w - 2 * cap, true, c);
  dashes(r.x + cap, r.y + r.h - 1, r.w - 2 * cap, true, c);
  dashes(r.x, r.y + cap, r.h - 2 * cap, false, c);
  dashes(r.x + r.w - 1, r.y + cap, r.h - 2 * cap, false, c);
  if (focused)
    ui_kit_ring(r);
}

void ui_kit_button(UiRect r, const char *label, bool primary, bool focused, bool dim) {
  uint32_t fill = primary ? UI_ACCENT : (focused ? UI_HM_CARD_FOCUS_FILL : UI_HM_BTN_FILL);
  if (dim)
    fill = ui_color_scale_alpha(fill, 0.5f);
  ui_shape3_draw(UI_SHAPE3_PILL_48, r.x, r.y, r.w, fill);
  if (focused)
    ui_shape3_draw(UI_SHAPE3_RING_58, r.x - RING_OUT, r.y - RING_OUT, r.w + 2 * RING_OUT,
                   UI_HM_FOCUS_RING);
  const int tw = ui_text_face_width(UI_FACE_T16, label);
  uint32_t text = primary ? UI_ON_ACCENT : UI_TEXT;
  if (dim)
    text = primary ? ui_color_scale_alpha(UI_ON_ACCENT, 0.6f) : UI_TEXT_3;
  ui_text_draw_face_centered_v(UI_FACE_T16, r.x + (r.w - tw) / 2, r.y, r.h, text, label);
}

static int measure_t16(const char *text, void *ctx) {
  (void)ctx;
  return ui_text_face_width(UI_FACE_T16, text);
}

void ui_kit_switch(int right, int y, int h, bool on, bool dim) {
  const int w = UI_ST_SWITCH_W;
  const int x = right - w;
  const int ty = y + (h - 24) / 2;
  uint32_t track = on ? UI_ACCENT : UI_WHITE_PCT(16);
  if (dim)
    track = ui_color_scale_alpha(track, 0.5f);
  ui_shape3_draw(UI_SHAPE3_PILL_24, x, ty, w, track);
  const uint32_t knob = on ? UI_TEXT : RGBA8(0xC9, 0xD0, 0xDF, 0xFF);
  /* 0.1.27: the knob is centred exactly on the track's end (4 px all round), and smooth. */
  ui_draw_circle_f((float)(on ? x + w - 12 : x + 12), (float)ty + 12.0f, 8.0f,
                   dim ? ui_color_scale_alpha(knob, 0.6f) : knob);
}

int ui_kit_chevron(int right, int y, int h, uint32_t colour) {
  const int w = ui_text_face_width(UI_FACE_T16, CHEVRON);
  ui_text_draw_face_centered_v(UI_FACE_T16, right - w, y, h, colour, CHEVRON);
  return w;
}

void ui_kit_row(UiRect r, const char *label, const char *value, UiKitRowKind kind, bool on,
                bool focused, bool dim) {
  ui_kit_card(r, focused);
  const int pad = UI_HM_ROW_PAD;
  int right = r.x + r.w - pad;
  /* 0.1.27: a label never runs under the switch, the chevron or a short value: it is shortened
   * with an ellipsis ("Motion during loss (artifacts) (Experimental)" ran under it in 0.1.26). */
  int label_room = right - (r.x + pad) - UI_S2;
  if (kind == UI_KIT_ROW_TOGGLE)
    label_room -= UI_ST_SWITCH_W;
  else if (kind == UI_KIT_ROW_CHOICE || kind == UI_KIT_ROW_ACTION)
    label_room -= ui_text_face_width(UI_FACE_T16, CHEVRON) + UI_S1 + UI_KIT_VALUE_MIN_W;
  if (label && ui_text_face_width(UI_FACE_T16, label) > label_room) {
    static char label_fit[96];
    ui_ellipsize_to_fit(label, label_room, measure_t16, NULL, label_fit, sizeof(label_fit));
    label = label_fit;
  }
  ui_text_draw_face_centered_v(UI_FACE_T16, r.x + pad, r.y, r.h, dim ? UI_TEXT_3 : UI_TEXT, label);
  if (kind == UI_KIT_ROW_TOGGLE) {
    ui_kit_switch(right, r.y, r.h, on, dim);
    return;
  }
  if (kind == UI_KIT_ROW_CHOICE || kind == UI_KIT_ROW_ACTION) {
    right -= ui_kit_chevron(right, r.y, r.h, UI_TEXT_3) + UI_S1;
  }
  if (value && value[0] && kind != UI_KIT_ROW_PLAIN) {
    /* A value never runs into the label: it is shortened with an ellipsis to the room left. */
    const int room = right - (r.x + pad + ui_text_face_width(UI_FACE_T16, label) + UI_S2);
    int w = ui_text_face_width(UI_FACE_T16, value);
    if (w > room) {
      static char fit[96];
      ui_ellipsize_to_fit(value, room, measure_t16, NULL, fit, sizeof(fit));
      value = fit;
      w = ui_text_face_width(UI_FACE_T16, value);
    }
    ui_text_draw_face_centered_v(UI_FACE_T16, right - w, r.y, r.h, dim ? UI_TEXT_3 : UI_TEXT_2,
                                 value);
  }
}

void ui_kit_dot(int cx, int cy, uint32_t colour) {
  ui_draw_circle(cx, cy, 4, colour);
}

int ui_kit_chip(int right, int y, uint32_t dot, const char *text) {
  const int tw = ui_text_face_width(UI_FACE_T14, text);
  const int w = UI_S3 / 2 + (dot ? 16 : 0) + tw + UI_S3 / 2;
  const int x = right - w;
  ui_shape3_draw(UI_SHAPE3_PILL_24, x, y, w, UI_HM_CHIP_FILL);
  int tx = x + UI_S3 / 2;
  if (dot) {
    ui_kit_dot(tx + 4, y + UI_HM_CHIP_H / 2, dot);
    tx += 16;
  }
  ui_text_draw_face_centered_v(UI_FACE_T14, tx, y, UI_HM_CHIP_H, UI_TEXT_2, text);
  return w;
}

int ui_kit_tag(int x, int cy, bool recommended, const char *text) {
  const int w = ui_text_face_width(UI_FACE_T14, text) + 16;
  const uint32_t fill = recommended ? ui_color_scale_alpha(UI_OK, 0.14f) : UI_WHITE_PCT(10);
  ui_shape3_draw(UI_SHAPE3_PILL_24, x, cy - 12, w, fill);
  ui_text_draw_face_centered_v(UI_FACE_T14, x + 8, cy - 12, 24, recommended ? UI_OK : UI_TEXT_3,
                               text);
  return w;
}

void ui_kit_title(const char *text, int dy) {
  ui_text_draw_face_centered_v(UI_FACE_T20, UI_HM_CONTENT_X, UI_HM_TITLE_Y + dy, UI_HM_TITLE_H,
                               UI_TEXT, text);
}

void ui_kit_kv(int x, int right, int y, const char *key, const char *value) {
  ui_text_draw_face_centered_v(UI_FACE_T14, x, y, 20, UI_TEXT_3, key);
  const int w = ui_text_face_width(UI_FACE_T14, value);
  ui_text_draw_face_centered_v(UI_FACE_T14, right - w, y, 20, UI_TEXT, value);
}

void ui_kit_rule(int x, int y, int w) {
  vita2d_draw_rectangle((float)x, (float)y, (float)w, 1.0f, ui_layer_color(UI_HM_RULE));
}

void ui_kit_wrapped(const UiWrapped *lines, UiFace face, int x, int y, int line_h,
                    uint32_t colour) {
  for (int i = 0; i < lines->count; i++)
    ui_text_draw_face_centered_v(face, x, y + i * line_h, line_h, colour, lines->lines[i]);
}

typedef struct {
  UiFace face;
} WrapCtx;

static int measure(const char *text, void *ctx) {
  return ui_text_face_width(((const WrapCtx *)ctx)->face, text);
}

void ui_kit_wrap(const char *text, UiFace face, int w, int max_lines, UiWrapped *out) {
  WrapCtx ctx = {face};
  ui_text_wrap_lines(text ? text : "", w, max_lines, measure, &ctx, out);
}

/* A thick segment as two triangles, in the per-frame pool. */
static void segment(float x0, float y0, float x1, float y1, float half, uint32_t colour) {
  vita2d_color_vertex *v =
      vita2d_pool_memalign(6 * sizeof(vita2d_color_vertex), sizeof(vita2d_color_vertex));
  if (!v)
    return;
  float dx = x1 - x0, dy = y1 - y0;
  float len = dx * dx + dy * dy;
  if (len <= 0.0f)
    return;
  float inv = half / __builtin_sqrtf(len);
  float nx = -dy * inv, ny = dx * inv;
  const vita2d_color_vertex q[4] = {{x0 + nx, y0 + ny, 0.5f, colour},
                                    {x1 + nx, y1 + ny, 0.5f, colour},
                                    {x0 - nx, y0 - ny, 0.5f, colour},
                                    {x1 - nx, y1 - ny, 0.5f, colour}};
  v[0] = q[0];
  v[1] = q[1];
  v[2] = q[2];
  v[3] = q[1];
  v[4] = q[3];
  v[5] = q[2];
  vita2d_draw_array(SCE_GXM_PRIMITIVE_TRIANGLES, v, 6);
}

void ui_kit_check(int cx, int cy, int size, uint32_t colour) {
  const float s = (float)size;
  const uint32_t c = ui_layer_color(colour);
  const float x0 = cx - s * 0.42f, y0 = cy + s * 0.02f;
  const float x1 = cx - s * 0.12f, y1 = cy + s * 0.30f;
  const float x2 = cx + s * 0.42f, y2 = cy - s * 0.28f;
  segment(x0, y0, x1, y1, 1.1f, c);
  segment(x1, y1, x2, y2, 1.1f, c);
}

int ui_kit_steps(int right, int y, const char *const *names, int count, int current) {
  /* Measure first: the group ends at @right. */
  const int disc = 24, gap = 6, link = 16, space = 8;
  int w = 0;
  for (int i = 0; i < count; i++) {
    w += disc + gap + ui_text_face_width(UI_FACE_T14, names[i]);
    if (i + 1 < count)
      w += space + link + space;
  }
  int x = right - w;
  const int x0 = x;
  for (int i = 0; i < count; i++) {
    const bool on = i == current, done = i < current;
    const uint32_t fill = on ? UI_ACCENT : (done ? UI_WHITE_PCT(14) : UI_WHITE_PCT(6));
    ui_draw_circle(x + disc / 2, y + disc / 2, disc / 2, fill);
    if (done) {
      ui_kit_check(x + disc / 2, y + disc / 2, 12, UI_TEXT);
    } else {
      char n[4];
      snprintf(n, sizeof(n), "%d", i + 1);
      const int nw = ui_text_face_width(UI_FACE_T14, n);
      ui_text_draw_face_centered_v(UI_FACE_T14, x + (disc - nw) / 2, y, disc,
                                   on ? UI_ON_ACCENT : UI_TEXT_3, n);
    }
    x += disc + gap;
    ui_text_draw_face_centered_v(UI_FACE_T14, x, y, disc, on || done ? UI_TEXT : UI_TEXT_3,
                                 names[i]);
    x += ui_text_face_width(UI_FACE_T14, names[i]);
    if (i + 1 < count) {
      x += space;
      vita2d_draw_rectangle((float)x, (float)(y + disc / 2), (float)link, 1.0f,
                            ui_layer_color(UI_WHITE_PCT(20)));
      x += link + space;
    }
  }
  return x - x0;
}

void ui_kit_number(int x, int y, int n) {
  ui_draw_circle(x + 12, y + 12, 12, ui_color_scale_alpha(UI_ACCENT, 0.16f));
  char t[4];
  snprintf(t, sizeof(t), "%d", n);
  const int w = ui_text_face_width(UI_FACE_T14, t);
  ui_text_draw_face_centered_v(UI_FACE_T14, x + (24 - w) / 2, y, 24, UI_ACCENT, t);
}
