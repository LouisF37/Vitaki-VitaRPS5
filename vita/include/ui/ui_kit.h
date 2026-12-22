/**
 * @file ui_kit.h
 * @brief VitaPlay beta 3: the drawing pieces every redesigned screen shares (mock-ups of
 * 22/12/2026, SPEC.md "Beta 3 redesign")
 *
 * Cards and rows (R 12, 3 % white, a 7 % border; focused: 8 % and the white ring 3 px outside),
 * pill buttons with a pill-shaped ring, the switch, the chevron, the chip at the right of a title,
 * the side card of two-column pages and its key-value lines, the step marks of a guided page. One
 * place for the look, so the screens only place things on the 8 px grid. Draw only; nothing here
 * keeps state between frames.
 */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "ui/ui_component.h"
#include "ui/ui_text_wrap.h"
#include "ui/ui_theme.h"

/** What sits at the right end of a row. */
typedef enum ui_kit_row_kind_t {
  UI_KIT_ROW_PLAIN = 0, /**< nothing */
  UI_KIT_ROW_CHOICE,    /**< the value, then a chevron */
  UI_KIT_ROW_TOGGLE,    /**< a switch */
  UI_KIT_ROW_ACTION,    /**< the value if any, then a chevron */
  UI_KIT_ROW_INFO,      /**< the value only */
} UiKitRowKind;

/** ui_kit_ring() - The 2 px white focus ring 3 px outside the R 12 card @r. */
void ui_kit_ring(UiRect r);

/** ui_kit_card() - A card or a row's background: 3 % white and a 7 % border; focused, 8 % white
 * and the ring. */
void ui_kit_card(UiRect r, bool focused);

/** ui_kit_side_card() - The card of a two-column page or a sheet: near-black, the 7 % border. */
void ui_kit_side_card(UiRect r);

/** ui_kit_dashed_card() - A card with a dashed border and no fill (Add console); focused: the
 * ring. */
void ui_kit_dashed_card(UiRect r, bool focused);

/**
 * ui_kit_button() - A 48 px pill button, its label centred in Inter 16: the accent with dark text
 * when @primary, 8 % white otherwise; @focused draws a pill ring 3 px outside; @dim halves it.
 */
void ui_kit_button(UiRect r, const char *label, bool primary, bool focused, bool dim);

/** ui_kit_switch() - A 40 x 24 switch whose right edge is @right, centred in @y..@y+@h. */
void ui_kit_switch(int right, int y, int h, bool on, bool dim);

/** ui_kit_chevron() - "›" right-aligned on @right, centred in @y..@y+@h; returns its width. */
int ui_kit_chevron(int right, int y, int h, uint32_t colour);

/**
 * ui_kit_row() - A 48 px row (card, label 16 px in from the left, the right end per @kind).
 * @value: the value text, or NULL; @on: a toggle's state; @dim: drawn as disabled.
 */
void ui_kit_row(UiRect r, const char *label, const char *value, UiKitRowKind kind, bool on,
                bool focused, bool dim);

/** ui_kit_dot() - An 8 px status dot centred on (@cx, @cy). */
void ui_kit_dot(int cx, int cy, uint32_t colour);

/**
 * ui_kit_chip() - The 24 px chip at the right of a page title, ending at @right: an optional
 * status dot (@dot 0 for none) and @text. Returns its width.
 */
int ui_kit_chip(int right, int y, uint32_t dot, const char *text);

/** ui_kit_tag() - The small "Recommended" (green) or "Not recommended" (grey) tag at (@x, @cy),
 * left-aligned; returns its width. */
int ui_kit_tag(int x, int cy, bool recommended, const char *text);

/** ui_kit_title() - A page title in Poppins at (232, 64 + @dy). */
void ui_kit_title(const char *text, int dy);

/** ui_kit_kv() - A key-value line of a side card: the key in grey at @x, the value right-aligned
 * on @right, both in Inter 14, centred in @y..@y+20. */
void ui_kit_kv(int x, int right, int y, const char *key, const char *value);

/** ui_kit_rule() - A 1 px 8 % white line from @x to @x+@w at @y. */
void ui_kit_rule(int x, int y, int w);

/** ui_kit_wrapped() - Draw @lines (from ui_text_wrap) in @face, @line_h apart, from @y. */
void ui_kit_wrapped(const UiWrapped *lines, UiFace face, int x, int y, int line_h, uint32_t colour);

/** ui_kit_wrap() - Wrap @text to @w in @face into at most @max_lines lines of @out (measure once,
 * when the text changes). */
void ui_kit_wrap(const char *text, UiFace face, int w, int max_lines, UiWrapped *out);

/** ui_kit_check() - A check mark of side @size centred on (@cx, @cy). */
void ui_kit_check(int cx, int cy, int size, uint32_t colour);

/**
 * ui_kit_steps() - The steps of a guided page ("Find", "Pair", "Done") ending at @right, at y
 * @y: done steps carry a check, the current one the accent; returns the width.
 */
int ui_kit_steps(int right, int y, const char *const *names, int count, int current);

/** ui_kit_number() - A numbered step marker: @n in the accent on a 24 px accent-tinted disc whose
 * top-left is (@x, @y). */
void ui_kit_number(int x, int y, int n);
