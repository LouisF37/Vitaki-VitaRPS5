/**
 * @file ui_theme.h
 * @brief Theme tokens and component geometry for the XMB UI (issue #271, SPEC.md section 1)
 *
 * Source of truth: docs/design/ui-mocks/SPEC.md section 1 and tokens-xmb.css.
 *
 * Rule for all XMB code: no raw colours or layout numbers outside this header.
 * Tokens (colours, type, spacing, lines, motion) are global; geometry that belongs
 * to one component is a UI_<COMPONENT>_* constant in that component's section below.
 * The older ui_constants.h stays for the screens that are not rebuilt yet.
 */

#pragma once

#include <stdint.h>
#include <vita2d.h>

#include "ui/ui_gesture.h"

/* ============================================================================
 * Colour (SPEC 1.1). Every colour is a vita2d ABGR value with alpha baked in.
 * ============================================================================ */

/* ----------------------------------------------------------------------------
 * Colour themes (issue #348). Five presets; the user's choice is context.config.theme.
 * A themed token below reads its RGB from the current theme and keeps its own alpha, so it is a
 * runtime expression: it cannot sit in a static or file-scope const initialiser.
 * ---------------------------------------------------------------------------- */

/** One colour of a theme: 8-bit channels, no alpha (each token adds its own). */
typedef struct {
  uint8_t r, g, b;
} UiRgb;

/** The colours one preset sets (tokens-themes.css). Text, status and white fills never change. */
typedef struct UiTheme {
  UiRgb wave_top, wave_mid, wave_bottom;
  UiRgb ribbon_1, ribbon_2, ribbon_3;
  UiRgb horizon;
  UiRgb ink, wash, deep, deep_edge;
  UiRgb accent, accent_hi, halo;
} UiTheme;

/**
 * ui_theme_current() - The theme chosen in the settings (Ocean when the value is out of range).
 * An index into a const table: no allocation, no copy. The returned pointer is stable, so two
 * calls return the same pointer exactly when the theme did not change.
 */
const UiTheme *ui_theme_current(void);

/** ui_rgb_alpha() - @p c with the 8-bit alpha @p a, as a vita2d ABGR colour. */
static inline uint32_t ui_rgb_alpha(UiRgb c, uint8_t a) {
  return RGBA8(c.r, c.g, c.b, a);
}

/** Converts a percentage (0..100) to an 8-bit alpha, rounded. */
#define UI_ALPHA_PCT(pct) (((pct) * 255 + 50) / 100)

#define UI_WHITE_PCT(pct) RGBA8(255, 255, 255, UI_ALPHA_PCT(pct))

#define UI_TEXT RGBA8(0xFF, 0xFF, 0xFF, 0xFF)
#define UI_TEXT_2 RGBA8(0xDD, 0xE3, 0xF0, 0xFF)
#define UI_TEXT_3 RGBA8(0xB3, 0xBD, 0xD2, 0xFF)
#define UI_OK RGBA8(0x4E, 0xE0, 0x9A, 0xFF)
#define UI_WARN RGBA8(0xFF, 0xBE, 0x4D, 0xFF)
#define UI_ERR RGBA8(0xFF, 0x80, 0x80, 0xFF)
#define UI_INTERNET RGBA8(0xA9, 0xB2, 0xFF, 0xFF)
#define UI_ACCENT ui_rgb_alpha(ui_theme_current()->accent, 0xFF)
/* Beta 3: text on the accent (the primary button), dark as the mock-ups. */
#define UI_ON_ACCENT RGBA8(0x06, 0x10, 0x1E, 0xFF)
#define UI_ACCENT_ZONE ui_rgb_alpha(ui_theme_current()->accent, UI_ALPHA_PCT(28))

#define UI_PANEL ui_rgb_alpha(ui_theme_current()->deep, UI_ALPHA_PCT(92))
#define UI_SCRIM ui_rgb_alpha(ui_theme_current()->ink, UI_ALPHA_PCT(55))
#define UI_HUD ui_rgb_alpha(ui_theme_current()->deep, UI_ALPHA_PCT(60))
#define UI_PAGE_WASH ui_rgb_alpha(ui_theme_current()->wash, UI_ALPHA_PCT(60))
#define UI_FILL_FOCUS UI_WHITE_PCT(12)
#define UI_FILL_ON UI_WHITE_PCT(26)
#define UI_LINE UI_WHITE_PCT(26)
#define UI_LINE_FAINT UI_WHITE_PCT(14)

/* Effect colours */
#define UI_GLOW UI_WHITE_PCT(70)
#define UI_GLOW_INNER UI_WHITE_PCT(45)
#define UI_LEADER UI_WHITE_PCT(55)
#define UI_ZONE_LINE UI_WHITE_PCT(22)
#define UI_ZONE_MAPPED_LINE ui_rgb_alpha(ui_theme_current()->accent_hi, UI_ALPHA_PCT(60))
#define UI_QR_PLATE RGBA8(0xFA, 0xFA, 0xFA, 0xFF)
#define UI_QR_INK RGBA8(0x0A, 0x0A, 0x0A, 0xFF)
#define UI_QR_HIDDEN RGBA8(26, 26, 26, UI_ALPHA_PCT(55))
#define UI_GLASS_FROST UI_WHITE_PCT(5)

/* Home vignette gradients */
#define UI_VIG_1 ui_rgb_alpha(ui_theme_current()->ink, UI_ALPHA_PCT(50))
#define UI_VIG_2 ui_rgb_alpha(ui_theme_current()->ink, UI_ALPHA_PCT(34))
#define UI_VIG_3 ui_rgb_alpha(ui_theme_current()->ink, UI_ALPHA_PCT(38))
#define UI_VIG_STRONG ui_rgb_alpha(ui_theme_current()->ink, UI_ALPHA_PCT(55))
#define UI_VIG_TOP RGBA8(0, 0, 0, UI_ALPHA_PCT(32))
#define UI_VIG_BOTTOM RGBA8(0, 0, 0, UI_ALPHA_PCT(40))

#define UI_BG_TOP ui_rgb_alpha(ui_theme_current()->wave_top, 0xFF)
#define UI_BG_MID ui_rgb_alpha(ui_theme_current()->wave_mid, 0xFF)
#define UI_BG_BOTTOM ui_rgb_alpha(ui_theme_current()->wave_bottom, 0xFF)
#define UI_BG_RIBBON_1 ui_rgb_alpha(ui_theme_current()->ribbon_1, 0xFF)
#define UI_BG_RIBBON_2 ui_rgb_alpha(ui_theme_current()->ribbon_2, 0xFF)
#define UI_BG_RIBBON_3 ui_rgb_alpha(ui_theme_current()->ribbon_3, 0xFF)
#define UI_BG_HORIZON ui_rgb_alpha(ui_theme_current()->horizon, UI_ALPHA_PCT(28))

/* ============================================================================
 * Type (SPEC 1.2). Seven faces from two loaded weights; sizes are the atlas sizes.
 * ============================================================================ */

#define UI_WEIGHT_LIGHT 300
#define UI_WEIGHT_REGULAR 400

#define UI_T14_SIZE 14
#define UI_T14_LINE 20
#define UI_T14_WEIGHT UI_WEIGHT_REGULAR
#define UI_T16_SIZE 16
#define UI_T16_LINE 24
#define UI_T16_WEIGHT UI_WEIGHT_REGULAR
#define UI_T20_SIZE 20
#define UI_T20_LINE 24
#define UI_T20_WEIGHT UI_WEIGHT_LIGHT
#define UI_T28_SIZE 28
#define UI_T28_LINE 32
#define UI_T28_WEIGHT UI_WEIGHT_LIGHT
#define UI_T40_SIZE 40
#define UI_T40_LINE 48
#define UI_T40_WEIGHT UI_WEIGHT_LIGHT
/* The focused list title (#329): T20 metrics in Regular weight, so the row layout does not move. */
#define UI_T20_REGULAR_SIZE UI_T20_SIZE
#define UI_T20_REGULAR_LINE UI_T20_LINE
#define UI_T20_REGULAR_WEIGHT UI_WEIGHT_REGULAR
/* VitaPlay 0.1.27: the side menu and the Settings tabs, one size for both (Louis, 22/12/2026). */
#define UI_T18_SIZE 18
#define UI_T18_LINE 24
#define UI_T18_WEIGHT UI_WEIGHT_REGULAR

/** The seven type faces; the order is the index into the table in ui_text.c. */
typedef enum ui_face_t {
  UI_FACE_T14 = 0,
  UI_FACE_T16,
  UI_FACE_T20,
  UI_FACE_T28,
  UI_FACE_T40,
  UI_FACE_T20_REGULAR,
  UI_FACE_T18,
  UI_FACE_COUNT
} UiFace;

/* ============================================================================
 * Spacing, layout, lines, radii (SPEC 1.3). One 8 px grid.
 * ============================================================================ */

#define UI_S1 8
#define UI_S2 16
#define UI_S3 24
#define UI_S4 32

#define UI_MARGIN_X 48
#define UI_TOP_Y 16
#define UI_TITLE_Y 64
#define UI_RULE_Y 120
/* Beta 3: the hint row sits at y 504, 24 high, from the content's left (x 232). */
#define UI_HINT_Y 504
#define UI_ROW_H 48
#define UI_TAP_MIN 48

#define UI_LW1 1
#define UI_LW2 2

#define UI_R_SM 8
#define UI_R_MD 16
/* VitaPlay: cards and the console hero (R 12), and the white focus ring around them: 2 px wide,
 * 3 px outside the card ("contour blanc pour le focus", design of 20/12/2026). */
#define UI_R_LG 12
#define UI_FOCUS_RING_W 2
#define UI_FOCUS_RING_GAP 3

/** Right edge of the content area (screen width minus UI_MARGIN_X). */
#define UI_CONTENT_RIGHT 912

/* Motion */
#define UI_D1_MS 150
#define UI_D2_MS 300
/** A rising item (list row cascade, detail panel) starts this many pixels low and fades in. */
#define UI_RISE_PX 16
/** Ease-out curve cubic-bezier(.22, .7, .2, 1): control points (x1, y1) and (x2, y2). */
#define UI_EASE_X1 0.22f
#define UI_EASE_Y1 0.7f
#define UI_EASE_X2 0.2f
#define UI_EASE_Y2 1.0f

/* D-pad hold-repeat (SPEC 4, rule 3) */
#define UI_REPEAT_DELAY_MS 400
#define UI_REPEAT_INTERVAL_MS 100

/* Touch thresholds (UI_TOUCH_DRAG_PX, UI_LONG_PRESS_MS) live in ui_gesture.h, which has no SDK
 * dependency so the gesture rules can be tested natively. */

/* ============================================================================
 * C27 Background (ui_background.c). Constants are the formulas of paintRibbons in
 * docs/design/ui-mocks/xmb-wave.js; times there are milliseconds.
 * ============================================================================ */

/** Alpha of a colour with its alpha byte cleared: the same colour, fully transparent. */
#define UI_COLOR_CLEAR(c) ((c) & 0x00FFFFFFu)

/* Vertex update rate: 30 Hz, halved to 15 Hz on the Connecting and Reconnecting screens.
 * The slack lets a 60 Hz frame that lands just short of the interval still update. */
#define UI_BG_UPDATE_US 33333
#define UI_BG_UPDATE_SLOW_US 66666
#define UI_BG_UPDATE_SLACK_US 8000
#define UI_BG_MS_PER_US 0.001f

/* Vertical gradient: top, mid at 55% of the screen height, bottom. */
#define UI_BG_MID_STOP_PCT 55

/* Horizon glow: a radial gradient centred low on the screen, drawn as a triangle fan. */
#define UI_BG_HORIZON_X 560
#define UI_BG_HORIZON_Y 520
#define UI_BG_HORIZON_R 520
#define UI_BG_HORIZON_SEGMENTS 32

/* Ribbons: ribbon i has k = i / (count - 1); colours cycle through the three ribbon tokens. */
#define UI_BG_RIBBON_COUNT 5
#define UI_BG_RIBBON_COLOURS 3
#define UI_BG_COL_X0 (-30)
#define UI_BG_COL_X1 990
#define UI_BG_COL_STEP 15
#define UI_BG_COLS (((UI_BG_COL_X1 - UI_BG_COL_X0) / UI_BG_COL_STEP) + 1)
#define UI_BG_AMP_BASE 40.0f
#define UI_BG_AMP_PER_K 60.0f
#define UI_BG_SPEED_BASE 0.00014f
#define UI_BG_SPEED_PER_K 0.00022f
#define UI_BG_Y_BASE 310.0f
#define UI_BG_Y_PER_RIBBON 28.0f
#define UI_BG_Y_PER_K (-20.0f)
#define UI_BG_ALPHA_BASE 0.07f
#define UI_BG_ALPHA_PER_K 0.15f
/** Waves 1 and 2 of the centre line: spatial frequency, phase offset per ribbon, and the
 * second wave's share of the amplitude. */
#define UI_BG_WAVE1_FREQ 0.0048f
#define UI_BG_WAVE1_TIME_MUL 1.3f
#define UI_BG_WAVE1_PHASE 1.7f
#define UI_BG_WAVE2_FREQ 0.011f
#define UI_BG_WAVE2_AMP 0.28f
/** Band thickness: base + per k, modulated by a slow sine. */
#define UI_BG_THICK_BASE 34.0f
#define UI_BG_THICK_PER_K 34.0f
#define UI_BG_THICK_FREQ 0.0038f
#define UI_BG_THICK_TIME 0.0002f
#define UI_BG_THICK_MOD_BASE 16.0f
#define UI_BG_THICK_MOD_PER_K 20.0f
/** Highlight line: wobble around the band centre, width and alpha. */
#define UI_BG_LINE_FREQ 0.02f
#define UI_BG_LINE_TIME 0.0005f
#define UI_BG_LINE_WOBBLE 0.1f
#define UI_BG_LINE_W_BASE 1.0f
#define UI_BG_LINE_W_PER_K 1.0f
#define UI_BG_LINE_ALPHA_BASE 0.05f
#define UI_BG_LINE_ALPHA_PER_K 0.16f
/** Horizontal fade of a band: transparent at both screen edges, full alpha between 30% and
 * 70% of the width (0.9 of it at the 70% stop). */
#define UI_BG_FADE_IN_PCT 30
#define UI_BG_FADE_OUT_PCT 70
#define UI_BG_FADE_OUT_GAIN 0.9f
/** The mock adds the ribbons to the wave (additive blending); vita2d blends with normal alpha,
 * which is darker. The band alpha is multiplied by this to keep the ribbons as bright. */
#define UI_BG_BLEND_GAIN 1.4f

/* Dust: points placed once from a small linear generator, then twinkling and drifting. */
#define UI_BG_DUST_COUNT 36
#define UI_BG_DUST_X_MUL 9301
#define UI_BG_DUST_X_ADD 49297
#define UI_BG_DUST_Y_MUL 7919
#define UI_BG_DUST_Y_ADD 1013
#define UI_BG_DUST_MOD 233280
#define UI_BG_DUST_SIZE_MUL 37
#define UI_BG_DUST_SIZE_STEPS 10
#define UI_BG_DUST_SIZE_BASE 0.5f
#define UI_BG_DUST_SIZE_DIV 12.0f
#define UI_BG_DUST_PHASE_STEP 1.3f
#define UI_BG_DUST_TWINKLE_BASE 0.3f
#define UI_BG_DUST_TWINKLE_AMP 0.3f
#define UI_BG_DUST_TWINKLE_TIME 0.0012f
#define UI_BG_DUST_ALPHA 0.5f
#define UI_BG_DUST_DRIFT 0.004f
#define UI_BG_DUST_BOB_TIME 0.0004f
#define UI_BG_DUST_BOB_AMP 6.0f

/** Depth of every background vertex (vita2d draws 2D shapes at z = 0.5). */
#define UI_BG_Z 0.5f

/* Home vignette: three gradient layers (xmb.css .vig), stops as a percentage along each axis.
 * Right edge: VIG_1 to VIG_2 at 38% to clear at 62%. Left edge: VIG_STRONG to VIG_3 at 50% to
 * clear at 70%. Vertical: VIG_TOP to clear at 20%, clear until 82%, then VIG_BOTTOM. */
#define UI_VIG_RIGHT_MID_PCT 38
#define UI_VIG_RIGHT_END_PCT 62
#define UI_VIG_LEFT_MID_PCT 50
#define UI_VIG_LEFT_END_PCT 70
#define UI_VIG_TOP_END_PCT 20
#define UI_VIG_BOTTOM_START_PCT 82

/* ============================================================================
 * C02 XmbList
 * ============================================================================ */

#define UI_LIST_Y 104
#define UI_LIST_H 392
#define UI_ITEM_ICON 38
#define UI_ROOM_ICON_GRID 48 /* Room icon in the Change-icon picker grid (SPEC C12) */
#define UI_ROOM_ICON_RING 64 /* Room icon at the ring size (the largest cut of each room icon) */
#define UI_LIST_GLOW 112
/** Rows fade out over the last UI_LIST_FADE_H pixels of the viewport (bottom edge UI_LIST_Y +
 * UI_LIST_H). */
#define UI_LIST_FADE_H 48
/** Largest number of rows the list can hold (matches the console cache). */
#define UI_LIST_MAX_ITEMS 64

/* ============================================================================
 * C05 OptionsColumn (ui_options_column.c): the console's Options sheet (Square, or Options)
 * ============================================================================ */

/* Beta 3: the column is a sheet at UI_SHEET_X (see the Home grid below), rows every
 * UI_HM_LIST_PITCH from UI_SHEET_ROW_Y. */
#define UI_OPTS_SLIDE_MS UI_D2_MS
/** Opacity of the Home layers (top bar, categories, list, detail) while the column is open. */
#define UI_OPTS_BEHIND_PCT 20
/** Most rows the column holds (Connect, Connect via, Re-pair, and room for Change icon). */
#define UI_OPTS_MAX_ROWS 4
/** Bytes kept of the console name shown as the column's title. */
#define UI_OPTS_NAME_MAX 64

/* ============================================================================
 * C11 Popup (ui_popup.c): the one modal frame (Beta 3, mock-up 6). Every size is 448 wide at
 * x 256, padded 16: a 32 px icon, the title in Poppins 20 on a 32 px line, the body in Inter 14
 * under the title (indented with it after an icon), and up to three 128 px buttons right-aligned
 * at the bottom. FIT is as tall as its text, centred; S, M and L keep their place for content.
 * ============================================================================ */

#define UI_POPUP_X 256
#define UI_POPUP_W 448
#define UI_POPUP_PAD 16
#define UI_POPUP_S_Y 144
#define UI_POPUP_S_H 256
#define UI_POPUP_M_Y 96
#define UI_POPUP_M_H 352
#define UI_POPUP_L_Y 56
#define UI_POPUP_L_H 432
#define UI_POPUP_ICON 32
#define UI_POPUP_ICON_GAP 16
#define UI_POPUP_TITLE_LINE 32
#define UI_POPUP_LINE 22
/** Space between the last header line (title or subtitle) and the body. */
#define UI_POPUP_BODY_GAP 8
#define UI_POPUP_BODY_LINES 3
/** FIT: space between the body and the buttons. */
#define UI_POPUP_FIT_GAP 28
#define UI_POPUP_BUTTON_GAP 16
#define UI_POPUP_BUTTON_MAX_W 128
#define UI_POPUP_MAX_BUTTONS 3
#define UI_POPUP_ENTER_MS UI_D2_MS
/** Bytes kept of the title and of the subtitle (UTF-8). */
#define UI_POPUP_TEXT_MAX 96

/* ============================================================================
 * C12 ListPopup (ui_list_popup.c): rows and the icon grid inside a C11 popup
 * ============================================================================ */

#define UI_LISTPOP_ROW_H UI_SHAPE_H_BAR
/** Label and right label sit this far inside the row's focus bar. */
#define UI_LISTPOP_ROW_PAD UI_S1
/** A list or grid in an M or L popup starts this far under the header. */
#define UI_LISTPOP_TOP_GAP UI_S2
/** Rows an L popup shows before it scrolls. */
#define UI_LISTPOP_MAX_VISIBLE 6
/** Rows or cells a list popup holds. */
#define UI_LISTPOP_MAX_ROWS 16
/** Bytes kept of a row's label and of its right label (UTF-8). */
#define UI_LISTPOP_TEXT_MAX 48
/** The check mark of the current row, drawn from the 32 px popup check art scaled down. */
#define UI_LISTPOP_CHECK 20
/** Space between a right label and the check mark. */
#define UI_LISTPOP_CHECK_GAP UI_S1
#define UI_LISTPOP_GRID_COLS 3
#define UI_LISTPOP_CELL_W 128
#define UI_LISTPOP_CELL_H 104
#define UI_LISTPOP_CELL_GAP UI_S2
#define UI_LISTPOP_CELL_ICON UI_ROOM_ICON_GRID
/** Gap between a cell's icon and its label. */
#define UI_LISTPOP_CELL_LABEL_GAP UI_S1
#define UI_LISTPOP_CELL_ICON_PCT 70
#define UI_LISTPOP_CELL_ICON_FOCUS_PCT 120
#define UI_LISTPOP_CELL_GLOW UI_ROW_GLOW
/** The quiet check of the current cell, and its inset from the cell's top-right corner. */
#define UI_LISTPOP_CELL_CHECK 16
#define UI_LISTPOP_CELL_CHECK_INSET UI_S1

/* ============================================================================
 * Enter an IP address (ui_pair_ip.c)
 * ============================================================================ */

/** "Looking for console" popup (ui_pair_ip.c): its spinner is centred this far from the content
 * edge, and its "Contacting the console..." line starts here. */
#define UI_PAIR_LOOKING_SPINNER_CX UI_S1
#define UI_PAIR_LOOKING_TEXT_X UI_S3

/* The background freeze (ui_freeze.c): a half-resolution copy of the screen behind a popup. */
#define UI_FREEZE_W 480
#define UI_FREEZE_H 272

/* ============================================================================
 * Rounded shapes (SPEC 1.3): fixed heights of the baked 3-slice shapes
 * ============================================================================ */

#define UI_SHAPE_H_BAR 48
#define UI_SHAPE_H_BAR_LARGE 56
#define UI_SHAPE_H_BUTTON 48
#define UI_SHAPE_H_PILL 32
#define UI_SHAPE_H_TRACK 24

/* ============================================================================
 * C19 Pill
 * ============================================================================ */

#define UI_PILL_H UI_SHAPE_H_PILL
#define UI_PILL_PAD UI_S2
#define UI_PILL_DOT_R 6
#define UI_PILL_DOT_GAP UI_S1
/** The unstable pill pulses its opacity between 100% and UI_PILL_PULSE_MIN_PCT over this period. */
#define UI_PILL_PULSE_MS 1400
#define UI_PILL_PULSE_MIN_PCT 55
/** Space either side of a button glyph drawn inside a plain pill's label. */
#define UI_PILL_GLYPH_MARGIN 2

/** Stream overlay (SPEC 3.5): the exit hint pill sits UI_STREAM_OVERLAY_MARGIN from the top and
 * right edges, stays UI_STREAM_HINT_VISIBLE_MS after the stream starts, then fades out linearly
 * over UI_STREAM_HINT_FADE_MS. */
#define UI_STREAM_OVERLAY_MARGIN UI_S2
#define UI_STREAM_HINT_VISIBLE_MS 5000
#define UI_STREAM_HINT_FADE_MS 500
/** The mic hint pill stacks under the exit hint pill: one pill height plus UI_S1 lower. With both
 * showing, the stats panel sits this much lower too. */
#define UI_STREAM_HINT_STEP (UI_PILL_H + UI_S1)

/** On-screen mic control (#474). The button rests at UI_MIC_REST_LIVE_PCT opacity while live and
 * UI_MIC_REST_MUTED_PCT while muted; after a toggle it is opaque and shows its label for
 * UI_MIC_LABEL_MS. Width and opacity follow their targets with a time constant of
 * UI_MIC_ANIM_TAU_MS. A "Mic unavailable" pill stays UI_MIC_FAILED_MS, then fades over
 * UI_STREAM_HINT_FADE_MS. */
#define UI_MIC_REST_LIVE_PCT 28
#define UI_MIC_REST_MUTED_PCT 60
#define UI_MIC_LABEL_MS 5000
#define UI_MIC_ANIM_TAU_MS 70
#define UI_MIC_FAILED_MS 4000
/** Side of the mic icon, and its gap to the label. */
#define UI_MIC_ICON 16
#define UI_MIC_ICON_GAP 10

/* ============================================================================
 * C25 StatsPanel
 * ============================================================================ */

/** Fixed slot: right edge UI_STREAM_OVERLAY_MARGIN from the screen's right, top at y 64; lower by
 * UI_STREAM_HINT_STEP while the mic hint is stacked under the exit hint. */
#define UI_STATS_TOP 64
#define UI_STATS_MIN_W 176
#define UI_STATS_PAD_X UI_S2
#define UI_STATS_PAD_Y UI_S1
#define UI_STATS_LINE_H 24
/** Space under the title line. */
#define UI_STATS_TITLE_GAP 4
/** Smallest space between a row's label and its value. */
#define UI_STATS_COL_GAP UI_S2
#define UI_STATS_ROWS 6
/** The value text is rebuilt this often (microseconds), never per frame. */
#define UI_STATS_REBUILD_US 1000000ULL

/* ============================================================================
 * C23 TopBar
 * ============================================================================ */

#define UI_TOPBAR_H 32
/* VitaPlay beta 3: the mark's texture box (64 px art whose mark spans 41 px) drawn so the visible
 * mark is UI_TB_MARK (24) wide at (UI_TB_MARK_X, UI_TB_MARK_Y), centred on (52, 32); the splash's
 * flight ends there. */
#define UI_TOPBAR_MARK 37
#define UI_TOPBAR_MARK_CX 52
#define UI_TOPBAR_MARK_CY 32
#define UI_APP_NAME "VitaPlay"
#define UI_TOPBAR_ICON 24
#define UI_TOPBAR_SLOT_PAD UI_S3
/** System reads (Wi-Fi link, battery, clock) are refreshed this often, never per frame. */
#define UI_TOPBAR_POLL_MS 1000
/** Wi-Fi icon opacity while there is no link. */
#define UI_TOPBAR_OFFLINE_PCT 45

/* ============================================================================
 * C06 HintRow
 * ============================================================================ */

#define UI_HINT_H 24
/* A hint's tap target reaches 8 px above and below its row. */
#define UI_HINT_HIT_PAD UI_S1
#define UI_HINT_X 232
#define UI_HINT_GAP UI_S3
#define UI_HINT_GLYPH_H 20
/** Height of the Cross, Circle, Square and Triangle symbols: baked at this size, drawn 1:1. */
#define UI_FACE_GLYPH_H 16
#define UI_HINT_GLYPH_GAP UI_S1
/** Gap between the two badges of the combined L R glyph. */
#define UI_HINT_LR_GAP 4
#define UI_HINT_DIM_PCT 45
/** Right slot reserved for the Network Unstable pill. */
#define UI_HINT_ALERT_W 200
/** Hints never run closer than this to the alert slot. */
#define UI_HINT_ALERT_GAP UI_S2
/** The most hints one row can hold. */
#define UI_HINT_MAX_ITEMS 8

/* ============================================================================
 * Type logo (ui_type_logo.c): "PS5" or "PS4" in Poppins 40 (UI_FACE_T40), centred on its ink.
 * ============================================================================ */

/* Height of Poppins' capitals and figures at 40 px (cap height 0.70 em), above the baseline. */
#define UI_LOGO_CAP_H 28
/* The figure's own size and how far it is tucked towards the S (VitaPlay 0.1.28, ui_type_logo.c):
 * measured on the 2x-baked atlas so its top and foot meet the capitals' and the S-to-figure gap
 * matches P-to-S. */
#define UI_LOGO_FIG5_PX 38
#define UI_LOGO_FIG4_PX 39
#define UI_LOGO_FIG5_TUCK 2
#define UI_LOGO_FIG4_TUCK 0

/* ============================================================================
 * C07 PageShell frame (ui_page_frame.c)
 * ============================================================================ */

#define UI_PAGE_TITLE_X 72
#define UI_PAGE_TITLE_H 48
/** The back chevron at the left of the title row (Settings, Profile, Controller): a UI_TAP_MIN box
 * at x 0 holding the art. */
#define UI_PAGE_BACK_ART 24
#define UI_PAGE_BACK_STROKE 2.0f

/* ============================================================================
 * C08 SettingRow list, C09 Toggle, C10 ChoiceValue (ui_setting_list.c)
 * ============================================================================ */

#define UI_ROW_GLOW 12
#define UI_ROW_GLOW_PCT 20
/** A vertical swipe on the pane moves the focus one row per this many pixels from touch-down. */
#define UI_ROW_SWIPE_PX UI_ROW_H

/* Info: the value is right-aligned at the row padding, at least UI_INFO_VALUE_GAP after the label.
 */
#define UI_INFO_VALUE_GAP UI_S2
/* A locked choice (SPEC 3.6, FPS Target at 1080p): no chevrons; a lock icon, the value and a T16
 * tag, as one group centred in the choice's value box. The icon is UI_SETTING_LOCK_ICON, its gap
 * to the value UI_SETTING_LOCK_GAP, and the tag UI_SETTING_LOCK_TAG_GAP after the value. */
#define UI_SETTING_LOCK_ICON 18
#define UI_SETTING_LOCK_GAP UI_S1
#define UI_SETTING_LOCK_TAG_GAP UI_S2

#define UI_CHOICE_ARROW_ART 16
/** The chevron is drawn as a line this thick (in art pixels) with round ends. */
#define UI_CHOICE_ARROW_STROKE 1.5f

/* ============================================================================
 * C24 ScrollIndicator (ui_scroll_indicator.c)
 * ============================================================================ */

#define UI_SCROLL_W UI_LW2

/* ============================================================================
 * C15 Toast (ui_toast.c): a pill centred at the bottom of the screen, one at a time. It rises
 * UI_RISE_PX and fades in over UI_TOAST_ENTER_MS, stays until UI_TOAST_VISIBLE_MS after it was
 * shown, then fades out over UI_TOAST_EXIT_MS.
 * ============================================================================ */

#define UI_TOAST_Y 432
#define UI_TOAST_H UI_SHAPE_H_BUTTON
#define UI_TOAST_PAD UI_S3
#define UI_TOAST_ICON 24
#define UI_TOAST_ICON_GAP UI_S2
#define UI_TOAST_MAX_W 720
#define UI_TOAST_ENTER_MS UI_D2_MS
#define UI_TOAST_VISIBLE_MS 3000
#define UI_TOAST_EXIT_MS UI_D2_MS
/** Bytes kept of a toast's text (UTF-8). */
#define UI_TOAST_TEXT_MAX 96

/* ============================================================================
 * C16 Spinner and ProgressSteps (ui_spinner.c, ui_steps.c)
 * ============================================================================ */

#define UI_SPINNER_ARC_DEG 270
#define UI_SPINNER_BIG 176
#define UI_SPINNER_BIG_MS 1800
#define UI_SPINNER_SMALL 16
#define UI_SPINNER_SMALL_MS 800

/** Most steps ui_draw_steps() takes (the longest flow, ui_connecting_flow.h). */
#define UI_STEPS_MAX 7

/* ============================================================================
 * C22 TextButton (ui_text_button.c)
 * ============================================================================ */

#define UI_BUTTON_H UI_SHAPE_H_BUTTON
#define UI_BUTTON_MIN_W 128
#define UI_BUTTON_PAD UI_S3
/** The small variant (SPEC 4.1 footer buttons): a 32 px pill, T16 label, UI_S2 padding, at least
 * 96 wide, with a UI_TAP_MIN high hit rect. */
#define UI_BUTTON_SMALL_H 32
#define UI_BUTTON_SMALL_MIN_W 96
#define UI_BUTTON_SMALL_PAD UI_S2
#define UI_BUTTON_PRESS_MS UI_D1_MS
#define UI_BUTTON_DISABLED_PCT 45

/* ============================================================================
 * C17 PinField (ui_pin_field.c) and the PIN screen (ui_pin.c, SPEC 3.2)
 * ============================================================================ */

/* The number of digits is UI_PIN_DIGITS (ui_pin_digits.h). Beta 3 (mock-up 5): eight 36 x 48 boxes
 * every 44 px from the content column's left edge, Pair and Back under them, as wide together as a
 * list row (164 + 16 + 164 = UI_HM_LIST_W). */
#define UI_PIN_BOX_W 36
#define UI_PIN_BOX_H 48
#define UI_PIN_PITCH 44
#define UI_PIN_ROW_Y 192
#define UI_PIN_BTN_Y 264
#define UI_PIN_BTN_W 164
#define UI_PIN_BTN_GAP 16
/** The cursor of an empty focused box blinks over UI_PIN_BLINK_MS: full, then
 * UI_PIN_CURSOR_LOW_PCT. */
#define UI_PIN_CURSOR_W 2
#define UI_PIN_CURSOR_H 24
#define UI_PIN_BLINK_MS 1000
#define UI_PIN_CURSOR_LOW_PCT 20
#define UI_PIN_LOCKED_PCT UI_BUTTON_DISABLED_PCT
/** Bytes kept of the console name and address line and of the prompt. */
#define UI_PIN_TEXT_MAX 160

/* ============================================================================
 * C18 QrPanel (ui_qr_panel.c): the layout slot the panel owns, square. The code is drawn at a
 * whole number of pixels per module on a white plate that wraps it with UI_QR_QUIET_MODULES
 * modules of white on every side, both centred in the slot.
 * ============================================================================ */

#define UI_QR_BOX 216
#define UI_QR_QUIET_MODULES 2

/* ============================================================================
 * Reconnecting screen (ui_reconnecting.c, SPEC 3.4): the right column starts here, under the
 * same art box as Connecting
 * ============================================================================ */

/** Bitrate shown when no recovery bitrate is set yet (the old screen's fallback). */
#define UI_RECON_DEFAULT_KBPS 800

/* ============================================================================
 * Controller page (ui_controller_page.c, SPEC C20 and section 3.8)
 * ============================================================================ */

/** Every diagram box ends UI_CTRL_DIAGRAM_BOTTOM_GAP above the footer buttons (UI_CTRL_FOOT_BTN_Y),
 * so the Clear and Whole surface buttons never touch the art: the boxes below are as wide as that
 * allows, centred on the page, with the height rounded up from the art's shape (so the art is
 * limited by the width). */
#define UI_CTRL_DIAGRAM_BOTTOM_GAP 8

/** The Summary page 1 front diagram box (art 874 : 396). */
#define UI_CTRL_FRONT_X 175
#define UI_CTRL_FRONT_Y 176
#define UI_CTRL_FRONT_W 609
#define UI_CTRL_FRONT_H 276

/** The preset switcher in the title row's right slot: chevron box, label box, chevron box, with
 * UI_CTRL_PRESET_GAP between them, ending at UI_CONTENT_RIGHT. The label is centred in its box. */
#define UI_CTRL_PRESET_LABEL_W 96
#define UI_CTRL_PRESET_GAP UI_S1

/** The L1 and R1 callouts: a UI_CTRL_CALLOUT_W box (wider when the text is) UI_CTRL_CALLOUT_H high
 * at UI_CTRL_CALLOUT_Y, the left one at UI_CTRL_CALLOUT_LEFT_X, the right one ending at
 * UI_CTRL_CALLOUT_RIGHT_EDGE. The hit rect reaches UI_CTRL_CALLOUT_HIT_PAD above and below. */
#define UI_CTRL_CALLOUT_Y 136
#define UI_CTRL_CALLOUT_H 32
#define UI_CTRL_CALLOUT_W 136
#define UI_CTRL_CALLOUT_HIT_PAD 8
#define UI_CTRL_CALLOUT_LEFT_X 64
#define UI_CTRL_CALLOUT_RIGHT_EDGE 896
#define UI_CTRL_CALLOUT_TEXT_MAX 48
/** The callout's arrow (Roboto has no U+2192, so it is a baked texture): UI_CTRL_ARROW_W x
 * UI_CTRL_ARROW_H, the head's strokes reaching UI_CTRL_ARROW_HEAD back from the tip, drawn
 * UI_CTRL_ARROW_STROKE thick. It sits one space (at T20) from the shoulder name and from the
 * output, and UI_CTRL_ARROW_DROP px below the box's middle, where the capitals' middle is. */
#define UI_CTRL_ARROW_W 16
#define UI_CTRL_ARROW_H 12
#define UI_CTRL_ARROW_HEAD 4.0f
#define UI_CTRL_ARROW_STROKE 1.5f
#define UI_CTRL_ARROW_DROP 2
/** The leader ends at the shoulder: this far from the diagram's top, and from its left (L1) or
 * right (R1) side, in percent of the diagram box. It ends in a UI_CTRL_DOT px dot. */
#define UI_CTRL_SHOULDER_X_PCT 10
#define UI_CTRL_SHOULDER_Y_PCT 10
#define UI_CTRL_DOT 6

/** The Summary page 2 rear diagram box (art 720 : 327, the height rounded up like the front's) and
 * the two zone-view boxes, front (874 : 396) and rear. */
#define UI_CTRL_REAR_X 176
#define UI_CTRL_REAR_Y 176
#define UI_CTRL_REAR_W 607
#define UI_CTRL_REAR_H 276
#define UI_CTRL_ZONE_FRONT_X 132
#define UI_CTRL_ZONE_FRONT_Y 136
#define UI_CTRL_ZONE_FRONT_W 697
#define UI_CTRL_ZONE_FRONT_H 316
#define UI_CTRL_ZONE_REAR_X 132
#define UI_CTRL_ZONE_REAR_Y 136
#define UI_CTRL_ZONE_REAR_W 695
#define UI_CTRL_ZONE_REAR_H 316

/** The "Left" and "Right" labels beside the rear diagram (Summary page 2 and the Rear Touch zone
 * view): each sits UI_CTRL_SIDE_LABEL_GAP outside its side of the diagram box, vertically centred
 * on the box. "Left" is the side of columns A to C (a low touch x, under the user's left hand). */
#define UI_CTRL_SIDE_LABEL_GAP UI_S2

/** The footers: the preset description at the left margin, the page label at the right. The page
 * label's hit rect reaches UI_CTRL_FOOT_HIT_PAD_X to each side and UI_CTRL_FOOT_HIT_PAD_Y above
 * and below, to UI_TAP_MIN high. */
#define UI_CTRL_FOOT_Y 464
#define UI_CTRL_FOOT_H 24
#define UI_CTRL_FOOT_HIT_PAD_X 8
#define UI_CTRL_FOOT_HIT_PAD_Y 12

/** The small Clear and Whole surface buttons, centred as a row in the footer band, UI_S2 apart. */
#define UI_CTRL_FOOT_BTN_Y 460
#define UI_CTRL_FOOT_BTN_GAP UI_S2

/** In a zone view the preset name follows the title as a T16 sub, this far after the title. */
#define UI_CTRL_SUB_GAP (UI_S2 + UI_S1)

/* ============================================================================
 * Splash screen (ui_splash.c, ui_splash_anim.c): the VitaPlay start-up of 20/12/2026. Times are
 * milliseconds.
 * ============================================================================ */

/* Timeline (ui_splash_timeline.c), milliseconds from the start of the splash unless said
 * otherwise. A skip cannot bring the flight earlier than UI_SPLASH_LOGO_IN_MS. The flight (the
 * timeline's "dissolve") starts at D = max(loading done, UI_SPLASH_MIN_HOLD_MS, the end of the
 * intro) and lasts UI_SPLASH_DISSOLVE_MS. Measured from D: Home starts to show
 * UI_SPLASH_UI_START_MS later, reaches full opacity after another UI_SPLASH_UI_FADE_MS, and only
 * then takes input. */
#define UI_SPLASH_LOGO_IN_MS 300.0f
#define UI_SPLASH_LOGO_SCALE_START 0.97f
#define UI_SPLASH_MIN_HOLD_MS 1600.0f
#define UI_SPLASH_DISSOLVE_MS 450.0f
#define UI_SPLASH_UI_START_MS 0.0f
#define UI_SPLASH_UI_FADE_MS 450.0f

/** Depth of the splash's vertices (vita2d draws 2D shapes at z = 0.5). */
#define UI_SPLASH_Z 0.5f

/* Start-up (ui.c): while the app loads, a splash frame is drawn only if this many microseconds
 * (one display frame at 60 Hz) have passed since the last one was presented, so a run of fast
 * loading steps is not throttled to the display rate. The scene is cleared grey, the colour every
 * screen starts from; the background covers it from the first splash frame. */
#define UI_SPLASH_FRAME_INTERVAL_US 16667
#define UI_SCENE_CLEAR_COLOR RGBA8(0x40, 0x40, 0x40, 0xFF)

/* Start-up asset preload (ui_asset_preload.c): a worker thread reads and decodes the start-up PNGs
 * while the main thread loads. Vita rule: a lower priority number runs first. The worker runs one
 * step below the main thread (clamped to the lowest user priority) so it never delays drawing,
 * with no core pinned so it can use a core the main thread is not on. The stack holds libpng's
 * frames. The main thread, when it must wait for a decode, wakes at least this often to give the
 * splash a chance to draw. Images larger than the maximum side are refused. */
#define UI_PRELOAD_THREAD_STACK 0x20000
#define UI_PRELOAD_THREAD_PRIO_STEP 1
#define UI_PRELOAD_THREAD_PRIO_LOWEST 191
#define UI_PRELOAD_WAIT_MS 8
#define UI_PRELOAD_MAX_SIDE 4096

/* Glyph baking during the splash: a frame bakes glyphs until this much time is spent (checked
 * after each glyph, so a frame can overshoot by one glyph), then the splash frame is drawn and
 * the next one resumes where this stopped. 8 ms is about half of a 16.7 ms display frame: it
 * leaves room for the three splash draws and the swap, so the logo animation stays near 60 fps. */
#define UI_PREWARM_FRAME_BUDGET_US 8000

/* ============================================================================
 * VitaPlay Home and pages: the beta 3 redesign (mock-ups of 22/12/2026, SPEC.md "Beta 3
 * redesign"). One 8 px grid for every screen: an outer margin of 24, the top bar at y 16 to 48,
 * the side menu from x 24 (184 wide, rule at x 220), the content from x 232 to 936 (704 wide),
 * a page title at y 64, the body from y 112, the hint row at y 504. Rows are 48 high every 56;
 * buttons 48 high; cards and rows R 12. Two-column pages: a list at x 232 (344 wide) and a card
 * at x 600 (336 wide).
 * ============================================================================ */

/* Top bar */
#define UI_TB_MARK_X 40
#define UI_TB_MARK_Y 20
#define UI_TB_MARK 24 /* the mark's visible box */
#define UI_TB_NAME_X 72
#define UI_TB_RIGHT 936
/* Side menu: rows of 48 every 56 from y 64, Quit apart at y 448; a rule at x 220. */
#define UI_HM_MENU_X 24
#define UI_HM_MENU_Y 64
#define UI_HM_MENU_W 184
#define UI_HM_MENU_ROW_H 48
#define UI_HM_MENU_PITCH 56
#define UI_HM_MENU_QUIT_Y 448
#define UI_HM_MENU_ICON 24
#define UI_HM_MENU_ICON_X 16
#define UI_HM_MENU_TEXT_X 48
#define UI_HM_MENU_BAR_W 3
#define UI_HM_MENU_BAR_H 20
#define UI_HM_RULE_X 220
#define UI_HM_RULE_BOTTOM 496
/* Content column */
#define UI_HM_CONTENT_X 232
#define UI_HM_CONTENT_W 704
#define UI_HM_CONTENT_RIGHT 936
#define UI_HM_TITLE_Y 64
#define UI_HM_TITLE_H 32
#define UI_HM_BODY_Y 112
/* The chip at the right of a page title (PSN state, "Last 30 days", the Add console steps) */
#define UI_HM_CHIP_Y 68
#define UI_HM_CHIP_H 24
/* Console hero card: (232, 112) 704 x 216, its tile (248, 128) 152 x 184, the text at x 424 */
#define UI_HM_HERO_H 216
#define UI_HM_TILE_INSET 16
#define UI_HM_TILE_W 152
#define UI_HM_TILE_H 184
#define UI_HM_HERO_TEXT_X 192 /* from the card's left: x 424 */
#define UI_HM_HERO_NAME_DY 12 /* name, Poppins 28, line 36: y 124 */
#define UI_HM_HERO_STATUS_DY 52
#define UI_HM_HERO_SETUP_DY 84
#define UI_HM_HERO_LAST_DY 112
#define UI_HM_BTN_H 48
#define UI_HM_BTN_CONNECT_W 144
#define UI_HM_BTN_OPTIONS_W 136
#define UI_HM_BTN_WIDE_W 184
#define UI_HM_BTN_GAP 16
#define UI_HM_BTN_DY 152 /* from the card's top: y 264 */
/* Console card row: the label at y 344, cards 164 x 120 every 180 from y 376 */
#define UI_HM_ROW_LABEL_Y 344
#define UI_HM_CARD_Y 376
#define UI_HM_CARD_W 164
#define UI_HM_CARD_H 120
#define UI_HM_CARD_PITCH 180
/* Two-column pages: rows of 48 every 56 from y 112 in a 344 wide list, a card at x 600 */
#define UI_HM_LIST_W 344
#define UI_HM_LIST_ROW_H 48
#define UI_HM_LIST_PITCH 56
#define UI_HM_LIST_VISIBLE 7
#define UI_HM_ROW_PAD 16
#define UI_HM_SIDE_X 600
#define UI_HM_SIDE_W 336
#define UI_HM_SIDE_H 384
#define UI_HM_SIDE_PAD 20
/* 0.1.27: the scroll bar of a list sits in the middle of the 24 px between the list and the card:
 * 11 px on each side of its 2 px (Louis, 22/12/2026). */
#define UI_HM_SCROLL_X              \
  (UI_HM_CONTENT_X + UI_HM_LIST_W + \
   (UI_HM_SIDE_X - UI_HM_CONTENT_X - UI_HM_LIST_W - UI_SCROLL_W) / 2)
/* Fills: cards and rows at 3 % white, focused at 8 %, borders at 7 %, the rule at 8 %. */
#define UI_HM_CARD_FILL UI_WHITE_PCT(3)
#define UI_HM_CARD_FOCUS_FILL UI_WHITE_PCT(8)
#define UI_HM_CARD_BORDER UI_WHITE_PCT(7)
#define UI_HM_SIDE_FILL RGBA8(0x10, 0x13, 0x1A, 0xEB)
#define UI_HM_RULE UI_WHITE_PCT(8)
#define UI_HM_MENU_FOCUS_FILL UI_WHITE_PCT(6)
#define UI_HM_FOCUS_RING UI_WHITE_PCT(100)
#define UI_HM_TILE_FILL RGBA8(0x16, 0x1B, 0x24, 0xFF)
#define UI_HM_BTN_FILL UI_WHITE_PCT(8)
#define UI_HM_CHIP_FILL UI_WHITE_PCT(6)
#define UI_HM_DASH UI_WHITE_PCT(18)
#define UI_INTERNET RGBA8(0xA9, 0xB2, 0xFF, 0xFF)
/* The content fades and rises in over this long when a section opens. */
#define UI_HM_ENTER_MS 180
#define UI_HM_ENTER_RISE 8

/* Settings, inside Home's content: a row of tabs at y 64, the list and the card below. */
#define UI_ST_TAB_Y 64
#define UI_ST_TAB_H 32
/* 0.1.27: the six tabs in Inter 18 (UI_FACE_T18), as the side menu: about 676 of the 704 px. */
#define UI_ST_TAB_PAD 16
#define UI_ST_TAB_GAP 8
#define UI_ST_TAB_FILL UI_WHITE_PCT(10)
#define UI_ST_SWITCH_W 40
/* 0.1.27: room a row keeps for its value when its label must be shortened. */
#define UI_KIT_VALUE_MIN_W 48
/* The sheet on the right (quick settings, value picker): (568, 64) 368 x 432, near-black */
#define UI_SHEET_X 568
#define UI_SHEET_Y 64
#define UI_SHEET_W 368
#define UI_SHEET_H 432
#define UI_SHEET_PAD 16
#define UI_SHEET_ROW_Y 136
#define UI_SHEET_ROWS_VISIBLE 5
/* 0.1.27: what a sheet covers stays at a fifth of its brightness, so the text it cuts in half
 * (the large console card under Quick settings or Options) no longer reads (Louis, 22/12/2026). */
#define UI_ST_PICK_SCRIM RGBA8(0, 0, 0, 204)
#define UI_ST_PICK_FILL RGBA8(0x0B, 0x0D, 0x12, 0xF7)
/* 0.1.27: the value picker of a Settings row takes the side card's place, opaque, so it never
 * covers the list nor lets the card show through (Louis's photo of 0.1.26). */
#define UI_ST_PICK_OPAQUE RGBA8(0x0B, 0x0D, 0x12, 0xFF)
#define UI_ST_PICK_TITLE_DY 20
#define UI_ST_PICK_NOTE_DY 48
#define UI_ST_PICK_ROW_DY 80
#define UI_ST_PICK_ROWS_VISIBLE 5
/* Messages (C11 popups): one opaque card, 448 wide, centred */
#define UI_MSG_FILL RGBA8(0x0E, 0x11, 0x17, 0xFF)
#define UI_MSG_BORDER UI_WHITE_PCT(12)
#define UI_MSG_SCRIM RGBA8(0, 0, 0, 140)

/* VitaPlay start-up (ui_splash_anim.h): the mark 110 px high centred at (480, 230), "VitaPlay" in
 * Poppins 40 centred at y 330, the light bar 120 x 2 at y 372. The flight ends on the top bar's
 * mark (centre UI_TOPBAR_MARK_CX, UI_TOPBAR_MARK_CY, texture box UI_TOPBAR_MARK). */
#define UI_SPLASH_MARK_SIZE 110
#define UI_SPLASH_MARK_CY 230
#define UI_SPLASH_WORD_Y 312
#define UI_SPLASH_WORD_H 48
#define UI_SPLASH_BAR_W 120
#define UI_SPLASH_BAR_Y 372

/* VitaPlay Connecting screen (ui_connecting.c, mock-up 12): the tile at (232, 112) as on Home, the
 * text at x 424, the steps every 32 from y 192, the bar at y 296. */
#define UI_CN_TILE_X 232
#define UI_CN_TILE_Y 112
#define UI_CN_TEXT_X 424
#define UI_CN_NAME_Y 108
#define UI_CN_NAME_W 512
#define UI_CN_STEPS_Y 192
#define UI_CN_STEP_PITCH 32
#define UI_CN_BAR_W 512
/* VitaPlay Reconnecting screen (ui_reconnecting.c): one centred card. */
#define UI_RC_CARD_W 440
#define UI_RC_CARD_H 128
#define UI_RC_CARD_Y 190
/* VitaPlay: the stream overlay panels (statistics, delay test), as the mock-up. */
#define UI_OVERLAY_FILL RGBA8(10, 12, 16, 209)
