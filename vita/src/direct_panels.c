// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "direct_panels.h"

#include <stdlib.h>
#include <string.h>

#include <vita2d.h>

#include "context.h"

#define SCREEN_ROWS 544
/* Room for the widest panel (the delay test, 460 px) and the tallest (the full statistics). */
#define PANEL_MAX_W 480
#define PANEL_MAX_H 220
#define PANEL_MAX_PX (PANEL_MAX_W * PANEL_MAX_H)

typedef struct {
  UiRect r;
  uint32_t *px; /* allocated once per stream, at the first capture */
  /* VitaPlay 0.1.37, Lighter statistics: the panel in the graphics memory, for the copy engine. */
  vita2d_texture *tex;
} StillPanel;

static StillPanel panels[DIRECT_PANELS_MAX];
static int panel_count = 0;
static bool in_textures = false;    /* the panels kept now are in `tex`, not in `px` */
static bool engine_refused = false; /* this stream: the processor copies, as before */

/* The copy engine of the graphics chip: rectangles of two linear pictures, without the processor.
 */
static bool engine_copy(const uint32_t *from, int from_x, int from_y, int from_row, uint32_t *to,
                        int to_x, int to_y, int to_row, const UiRect *r) {
  const int e = sceGxmTransferCopy(
      (uint32_t)r->w, (uint32_t)r->h, 0, 0, SCE_GXM_TRANSFER_COLORKEY_NONE,
      SCE_GXM_TRANSFER_FORMAT_U8U8U8U8_ABGR, SCE_GXM_TRANSFER_LINEAR, from, (uint32_t)from_x,
      (uint32_t)from_y, from_row * 4, SCE_GXM_TRANSFER_FORMAT_U8U8U8U8_ABGR,
      SCE_GXM_TRANSFER_LINEAR, to, (uint32_t)to_x, (uint32_t)to_y, to_row * 4, NULL, 0, NULL);
  if (e < 0) {
    engine_refused = true;
    LOGE("DISPLAY/PANELS the copy engine refused 0x%08x", (unsigned)e);
  }
  return e >= 0;
}

static int texture_row(const vita2d_texture *tex) {
  return (int)(vita2d_texture_get_stride(tex) / 4u);
}

static bool engine_capture(const uint32_t *frame, const UiRect *rects, int count) {
  for (int i = 0; i < count; i++) {
    StillPanel *p = &panels[i];
    if (!p->tex)
      p->tex = vita2d_create_empty_texture(PANEL_MAX_W, PANEL_MAX_H);
    if (!p->tex) {
      engine_refused = true;
      LOGE("DISPLAY/PANELS no graphics memory for a panel");
      return false;
    }
    p->r = rects[i];
    if (!engine_copy(frame, p->r.x, p->r.y, DIRECT_ROW_PX, vita2d_texture_get_datap(p->tex), 0, 0,
                     texture_row(p->tex), &p->r))
      return false;
  }
  return sceGxmTransferFinish() >= 0;
}

bool direct_panels_capture(const uint32_t *frame, const UiRect *rects, int count) {
  panel_count = 0;
  if (!frame || count > DIRECT_PANELS_MAX)
    return false;
  for (int i = 0; i < count; i++) {
    const UiRect r = rects[i];
    if (r.x < 0 || r.y < 0 || r.w <= 0 || r.h <= 0 || r.x + r.w > DIRECT_ROW_PX ||
        r.y + r.h > SCREEN_ROWS || r.w > PANEL_MAX_W || r.h > PANEL_MAX_H)
      return false;
  }
  in_textures =
      context.config.light_statistics && !engine_refused && engine_capture(frame, rects, count);
  for (int i = 0; i < count && !in_textures; i++) {
    const UiRect r = rects[i];
    StillPanel *p = &panels[i];
    if (!p->px)
      p->px = malloc(PANEL_MAX_PX * sizeof(uint32_t));
    if (!p->px) {
      LOGE("DISPLAY/DIRECT no memory for a panel");
      return false;
    }
    p->r = r;
    for (int y = 0; y < r.h; y++)
      memcpy(p->px + (size_t)y * r.w, frame + (size_t)(r.y + y) * DIRECT_ROW_PX + r.x,
             (size_t)r.w * sizeof(uint32_t));
  }
  panel_count = count;
  return true;
}

void direct_panels_blit(uint32_t *picture) {
  bool copied = in_textures && !engine_refused;
  for (int i = 0; i < panel_count && copied; i++) {
    const StillPanel *p = &panels[i];
    copied = engine_copy(vita2d_texture_get_datap(p->tex), 0, 0, texture_row(p->tex), picture,
                         p->r.x, p->r.y, DIRECT_ROW_PX, &p->r);
  }
  /* Before the screen may read the picture. */
  if (in_textures && panel_count > 0 && sceGxmTransferFinish() < 0)
    copied = false;
  for (int i = 0; i < panel_count && !copied; i++) {
    const StillPanel *p = &panels[i];
    const uint32_t *px = in_textures ? vita2d_texture_get_datap(p->tex) : p->px;
    const size_t row = in_textures ? (size_t)texture_row(p->tex) : (size_t)p->r.w;
    for (int y = 0; y < p->r.h; y++)
      memcpy(picture + (size_t)(p->r.y + y) * DIRECT_ROW_PX + p->r.x, px + (size_t)y * row,
             (size_t)p->r.w * sizeof(uint32_t));
  }
}

void direct_panels_free(void) {
  panel_count = 0;
  for (int i = 0; i < DIRECT_PANELS_MAX; i++) {
    free(panels[i].px);
    panels[i].px = NULL;
    if (panels[i].tex)
      vita2d_free_texture(panels[i].tex);
    panels[i].tex = NULL;
  }
  in_textures = engine_refused = false;
}
