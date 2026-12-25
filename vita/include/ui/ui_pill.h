/**
 * @file ui_pill.h
 * @brief C19 Pill: a 32 px pill with one line of text (SPEC.md C19)
 *
 * Display-only draw helper. HUD fill, T16 TEXT, pill caps, 16 px side padding.
 * Variants: warn (1 px WARN outline, the cooldown banner) and plain (no outline; its label may mix
 * text with button glyphs, see UiPillPart).
 */

#pragma once

#include <stdint.h>

/**
 * ui_pill_width() - Width the warn pill needs for @text, padding included.
 * Measures text, so call it once per text and keep the result, not once per frame.
 */
int ui_pill_width(const char *text);

/**
 * ui_pill_draw() - Draw a warn pill of width @w (from ui_pill_width() for the same @text) with its
 * top-left corner at (@x, @y). It does not measure text. 7 draws (fill 3, outline 3, text).
 */
void ui_pill_draw(int x, int y, int w, const char *text);

/**
 * One piece of a plain pill's label: a text run (@text set) or a button glyph (@text NULL,
 * @glyph the UI_BTN_* action, drawn like the hint row's glyph). Spaces inside text are kept, so
 * "Hold " and " + " give the gaps. @width is filled by ui_pill_plain_layout().
 */
typedef struct ui_pill_part_t {
  const char *text;
  uint32_t glyph;
  int width;
} UiPillPart;

/**
 * ui_pill_plain_layout() - Measure the parts of a plain pill once.
 * @parts: Parts to measure; their @width is set. Keep the array and reuse it for every frame.
 * @count: Number of parts.
 * Return: Width of the whole pill, side padding included. Measures text, so call it once, not
 * per frame.
 */
int ui_pill_plain_layout(UiPillPart *parts, int count);

/**
 * ui_pill_plain_draw() - Draw a plain pill of width @w (from ui_pill_plain_layout()) with its
 * top-left corner at (@x, @y). Paper cost: fill 3, plus 1 per text run and per glyph.
 */
void ui_pill_plain_draw(int x, int y, int w, const UiPillPart *parts, int count);
