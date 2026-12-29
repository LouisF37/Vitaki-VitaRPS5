#pragma once

#include <stdbool.h>

#include "ui/ui_component.h"

void vitavideo_overlay_render(void);

/** The stream menu is open. UI thread. */
bool vitavideo_overlay_menu_open(void);

/* VitaPlay 0.1.33, direct display (direct_panels.h, docs/design/streaming.md 19.2). UI thread. */

/** vitavideo_overlay_set_still() - While @still, the statistics and the delay test are drawn square
 * and opaque, so that their pixels can be copied onto the next pictures. */
void vitavideo_overlay_set_still(bool still);

/** vitavideo_overlay_needs_drawing() - Whether something over the picture must be drawn now: it
 * moves, it is see-through, or a still panel has new text. */
bool vitavideo_overlay_needs_drawing(void);

/** vitavideo_overlay_still_panels() - The still panels of the last frame drawn, in @rects (room for
 * DIRECT_PANELS_MAX); returns how many. */
int vitavideo_overlay_still_panels(UiRect *rects);
void vitavideo_overlay_on_stream_start(void);
void vitavideo_overlay_on_stream_stop(void);
