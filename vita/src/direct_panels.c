// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "direct_panels.h"

#include <stdlib.h>
#include <string.h>

#include "context.h"

#define SCREEN_ROWS 544
/* Room for the widest panel (the delay test, 460 px) and the tallest (the full statistics). */
#define PANEL_MAX_PX (480 * 220)

typedef struct {
  UiRect r;
  uint32_t *px; /* allocated once per stream, at the first capture */
} StillPanel;

static StillPanel panels[DIRECT_PANELS_MAX];
static int panel_count = 0;

bool direct_panels_capture(const uint32_t *frame, const UiRect *rects, int count) {
  panel_count = 0;
  if (!frame || count > DIRECT_PANELS_MAX)
    return false;
  for (int i = 0; i < count; i++) {
    const UiRect r = rects[i];
    if (r.x < 0 || r.y < 0 || r.w <= 0 || r.h <= 0 || r.x + r.w > DIRECT_ROW_PX ||
        r.y + r.h > SCREEN_ROWS || r.w * r.h > PANEL_MAX_PX)
      return false;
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
  for (int i = 0; i < panel_count; i++) {
    const StillPanel *p = &panels[i];
    for (int y = 0; y < p->r.h; y++)
      memcpy(picture + (size_t)(p->r.y + y) * DIRECT_ROW_PX + p->r.x, p->px + (size_t)y * p->r.w,
             (size_t)p->r.w * sizeof(uint32_t));
  }
}

void direct_panels_free(void) {
  panel_count = 0;
  for (int i = 0; i < DIRECT_PANELS_MAX; i++) {
    free(panels[i].px);
    panels[i].px = NULL;
  }
}
