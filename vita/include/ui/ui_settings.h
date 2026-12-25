/**
 * @file ui_settings.h
 * @brief VitaPlay Settings (beta 3 redesign): the tabbed page in Home's content, the value picker
 * and the quick settings sheet
 *
 * Home's Settings section shows the page beside the side menu: a row of five tabs at y 64 (Stream,
 * On screen, Account, Appearance, Advanced; VitaPlay 0.1.29, mock-ups 08 to 10), the focused tab's
 * rows in a list at x 232 and the focused row's card at x 600. The options under test have a page
 * of their own, opened from Advanced. Every row is data in the tab tables of ui_settings.c (label,
 * kind, description, how to read the value, how to change it); values save as soon as they change.
 * A choice row opens the value picker, a sheet on the right. Triangle on a console opens the quick
 * settings sheet, five rows of the same tables. Home owns the focus between its menu and this page
 * (home_nav.h) and hands the page its input while the page has it.
 */

#pragma once

#include <stdbool.h>

#include "ui/ui_component.h"
#include "ui/ui_hint_row.h"
#include "ui/ui_types.h"

/** The tabs, left to right. */
typedef enum ui_settings_tab_t {
  UI_SETTINGS_TAB_STREAM = 0,
  UI_SETTINGS_TAB_ON_SCREEN,
  UI_SETTINGS_TAB_ACCOUNT,
  UI_SETTINGS_TAB_APPEARANCE,
  UI_SETTINGS_TAB_ADVANCED,
  UI_SETTINGS_BAR_TABS,                              /* the tabs above are in the bar */
  UI_SETTINGS_TAB_CONTROLLER = UI_SETTINGS_BAR_TABS, /* Home's Controller section */
  UI_SETTINGS_TAB_TESTS,                             /* opened from Advanced, Test options */
  UI_SETTINGS_TAB_COUNT
} UiSettingsTab;

/** What a frame of input asked of Home. */
/** 0.1.27: what Home's content shows: Settings with its tabs, or the Controller section, which is
 * the Controller tab's page under its own title (no tabs; L and R change Home's section). */
typedef enum ui_settings_page_t {
  UI_SETTINGS_PAGE_SETTINGS = 0,
  UI_SETTINGS_PAGE_CONTROLLER,
} UiSettingsPage;

typedef enum ui_settings_result_t {
  UI_SETTINGS_STAY = 0, /**< nothing for Home to do */
  UI_SETTINGS_BACK,     /**< give the focus back to the side menu */
  UI_SETTINGS_SCREEN,   /**< a row opened another screen: *next says which */
} UiSettingsResult;

/** What the quick settings sheet asked of Home. */
typedef enum ui_quick_result_t {
  UI_QUICK_STAY = 0,
  UI_QUICK_CLOSE,        /**< closed: back to the console */
  UI_QUICK_CONNECT,      /**< closed with Connect */
  UI_QUICK_ALL_SETTINGS, /**< closed: open Settings on the Stream tab */
} UiQuickResult;

/** ui_settings_init() - Set up the page. Call once from init_ui(), after ui_shapes_init(). */
void ui_settings_init(void);

/** ui_settings_open() - Show @tab with its last focused row (Home calls it for "All settings" and
 * "Sign in to PSN"). */
void ui_settings_open(int tab);

/** ui_settings_set_page() - Show Settings (on the tab it last showed) or the Controller page. Home
 * calls it for the section it shows; a change closes an open value picker. */
void ui_settings_set_page(UiSettingsPage page);

/**
 * ui_settings_page_draw() - Draw the page in Home's content, @dy pixels low (Home's fade-in rise).
 * @focused: the page has the focus (its focused row has the ring); otherwise the menu has it.
 */
void ui_settings_page_draw(bool focused, int dy);

/**
 * ui_settings_page_input() - One frame of input while the page has the focus. Up and Down move,
 * L and R change the tab, Cross runs the row (a choice opens the picker), Circle or Left gives the
 * focus back. Touch: a tab, a row, the card's button.
 * @next: set when the result is UI_SETTINGS_SCREEN
 */
UiSettingsResult ui_settings_page_input(const UiInput *in, UIScreenType *next);

/** ui_settings_page_hints() - The hint row for the page (and for the picker while it is open). */
int ui_settings_page_hints(UiHintItem out[UI_HINT_MAX_ITEMS]);

/** ui_settings_page_tap() - Home's menu has the focus and the finger touched the page: true when
 * the tap landed on a tab or a row, which then takes the focus (the page runs it). */
bool ui_settings_page_tap(const UiInput *in);

/** ui_settings_overlay_draw() - Draw the picker or the quick settings sheet when one is open. */
void ui_settings_overlay_draw(void);

/** ui_settings_poll() - Every Home frame, whatever the section: the system keyboards of the Account
 * tab and the phone sign-in. True while a keyboard is open (Home then takes no input). */
bool ui_settings_poll(void);

/* Quick settings (Triangle on a console, mock-up 2) */

/** ui_settings_quick_open() - Open the sheet for the console called @console. */
void ui_settings_quick_open(const char *console);

bool ui_settings_quick_is_open(void);

/** ui_settings_quick_input() - One frame of input while the sheet is open. */
UiQuickResult ui_settings_quick_input(const UiInput *in);

/** ui_settings_quick_hints() - The hint row while the sheet (or its picker) is open. */
int ui_settings_quick_hints(UiHintItem out[UI_HINT_MAX_ITEMS]);

/** ui_settings_summary() - "Smooth · 540p · 60 fps · 8 Mbit/s" for Home's console card: the
 * profile, then what it sets. */
const char *ui_settings_summary(bool internet);
