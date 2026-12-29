/**
 * @file direct_panels.h
 * @brief The still panels of the direct display (VitaPlay 0.1.33, docs/design/streaming.md 19.2)
 *
 * The direct display shows the decoder's own picture, without the graphics chip. A panel that does
 * not change between two pictures (the statistics, the delay test) is drawn once by the graphics
 * chip, read back from that frame, then copied by the processor onto each picture. UI thread only,
 * except direct_panels_free(), called once the UI thread draws no more pictures.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "ui/ui_component.h"

#define DIRECT_PANELS_MAX 2
/** The screen's row, in pixels: both the display buffers' and the decoder's pictures at 540p. */
#define DIRECT_ROW_PX 960

/** direct_panels_capture() - Read @count rectangles back from the frame @frame just drawn; they
 * replace those of before. False when one is too large or memory ran out: no panel is kept. */
bool direct_panels_capture(const uint32_t *frame, const UiRect *rects, int count);

/** direct_panels_blit() - Copy them onto the picture @picture. */
void direct_panels_blit(uint32_t *picture);

void direct_panels_free(void);
