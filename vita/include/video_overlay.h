#pragma once

#include <stdbool.h>

void vitavideo_overlay_render(void);

/** The stream menu is open. UI thread. */
bool vitavideo_overlay_menu_open(void);
void vitavideo_overlay_on_stream_start(void);
void vitavideo_overlay_on_stream_stop(void);
