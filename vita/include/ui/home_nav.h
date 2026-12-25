/**
 * @file home_nav.h
 * @brief VitaPlay Home: where the focus goes for each button (pure, host-tested)
 *
 * The navigation charter of the redesign (20/12/2026), for Home:
 *  - The arrows only move the focus. Up and Down in the side menu change the section, whose
 *    content shows at once on the right; Right or Cross enters the content, where the focus
 *    returns to the element last chosen in that section.
 *  - In the content the arrows move between its elements; Left at the left edge, or Circle, goes
 *    back to the menu. Nothing traps the focus.
 *  - L and R change the section from anywhere, without going through the menu.
 *  - Cross runs the focused element; Triangle asks for its options.
 * Home describes each section's content as rows of elements (HomeShape) every frame; the model
 * keeps one focus and remembers a spot per section. Tested natively (test/home_nav_tests.c).
 */
#pragma once

#include <stdbool.h>

/* Beta 3 (mock-ups of 22/12/2026): Profile became the Account tab of Settings, whose page Home
 * draws in its content. 0.1.27: Controller is a section again, under Sessions, so the six tabs left
 * in Settings can be written larger; its page is the Controller tab's. */
typedef enum {
  HOME_SEC_CONSOLES = 0,
  HOME_SEC_SESSIONS,
  HOME_SEC_CONTROLLER,
  HOME_SEC_SETTINGS,
  HOME_SEC_HELP,
  HOME_SEC_QUIT,
  HOME_SEC_COUNT
} HomeSection;

typedef enum { HOME_ZONE_MENU = 0, HOME_ZONE_CONTENT } HomeZone;

/* The longest list: the 30 sessions of Sessions (24 until 0.1.30: the last six could not be
 * reached). */
#define HOME_NAV_MAX_ROWS 30

/** A section's content: @rows rows, row r holding @cols[r] elements (0 = an empty row, skipped).
 * Moving into row r lands on @entry_col[r] (clamped), e.g. the selected console's card. */
typedef struct {
  int rows;
  int cols[HOME_NAV_MAX_ROWS];
  int entry_col[HOME_NAV_MAX_ROWS];
} HomeShape;

typedef struct {
  int row, col;
} HomeSpot;

typedef struct {
  HomeZone zone;
  HomeSection section;
  HomeSpot spot[HOME_SEC_COUNT];
} HomeNav;

typedef enum {
  HOME_KEY_UP,
  HOME_KEY_DOWN,
  HOME_KEY_LEFT,
  HOME_KEY_RIGHT,
  HOME_KEY_CONFIRM,
  HOME_KEY_CANCEL,
  HOME_KEY_PREV, /* L */
  HOME_KEY_NEXT, /* R */
  HOME_KEY_OPTIONS,
} HomeKey;

typedef enum {
  HOME_NAV_NONE,     /* nothing moved (an edge, or a key with no meaning here) */
  HOME_NAV_MOVED,    /* the focus moved inside the content */
  HOME_NAV_SECTION,  /* the section changed */
  HOME_NAV_ENTER,    /* the focus went from the menu into the content */
  HOME_NAV_BACK,     /* the focus went back to the menu */
  HOME_NAV_ACTIVATE, /* Cross on a content element: run it */
  HOME_NAV_OPTIONS,  /* Triangle on a content element */
} HomeNavEvent;

/** home_nav_init() - Menu zone on Consoles, every spot at the first element. */
void home_nav_init(HomeNav *n);

/**
 * home_nav_key() - Apply one button press. @shapes holds every section's content (indexed by
 * HomeSection), so L and R can land in another section. The focus is clamped to the shapes first,
 * so a content that shrank (a console removed) never leaves it outside.
 */
HomeNavEvent home_nav_key(HomeNav *n, HomeKey key, const HomeShape shapes[HOME_SEC_COUNT]);

/** home_nav_clamp() - Bring the spot of every section inside its shape. */
void home_nav_clamp(HomeNav *n, const HomeShape shapes[HOME_SEC_COUNT]);

/** home_nav_focus() - The current section's spot. */
static inline HomeSpot home_nav_focus(const HomeNav *n) {
  return n->spot[n->section];
}
