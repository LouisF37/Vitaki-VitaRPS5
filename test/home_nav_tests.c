// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for the VitaPlay Home focus model, vita/include/ui/home_nav.h: the navigation
// charter of the redesign. Run with ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "ui/home_nav.h"

static HomeShape shapes[HOME_SEC_COUNT];

/* Consoles: row 0 = Connect, Options; row 1 = @consoles cards + Add console, entering on @sel. */
static void set_shapes(int consoles, int sel) {
  for (int i = 0; i < HOME_SEC_COUNT; i++) {
    shapes[i] = (HomeShape){0};
    shapes[i].rows = 3;
    for (int r = 0; r < 3; r++)
      shapes[i].cols[r] = 1;
  }
  shapes[HOME_SEC_CONSOLES].rows = 2;
  shapes[HOME_SEC_CONSOLES].cols[0] = consoles > 0 ? 2 : 1;
  shapes[HOME_SEC_CONSOLES].cols[1] = consoles + 1;
  shapes[HOME_SEC_CONSOLES].entry_col[1] = sel;
  shapes[HOME_SEC_QUIT].rows = 1;
  shapes[HOME_SEC_SESSIONS].rows = 0; /* no session yet: nothing to focus */
}

/* catches: the side menu moving sideways, or Down not going down (the bug Louis reported). */
static void test_menu_goes_up_and_down(void) {
  HomeNav n;
  home_nav_init(&n);
  set_shapes(2, 0);
  assert(home_nav_key(&n, HOME_KEY_DOWN, shapes) == HOME_NAV_SECTION);
  assert(n.section == HOME_SEC_SESSIONS && n.zone == HOME_ZONE_MENU);
  assert(home_nav_key(&n, HOME_KEY_DOWN, shapes) == HOME_NAV_SECTION && n.section == HOME_SEC_CONTROLLER);
  assert(home_nav_key(&n, HOME_KEY_DOWN, shapes) == HOME_NAV_SECTION && n.section == HOME_SEC_SETTINGS);
  assert(home_nav_key(&n, HOME_KEY_LEFT, shapes) == HOME_NAV_NONE && n.section == HOME_SEC_SETTINGS);
  assert(home_nav_key(&n, HOME_KEY_UP, shapes) == HOME_NAV_SECTION && n.section == HOME_SEC_CONTROLLER);
  assert(home_nav_key(&n, HOME_KEY_UP, shapes) == HOME_NAV_SECTION && n.section == HOME_SEC_SESSIONS);
  assert(home_nav_key(&n, HOME_KEY_UP, shapes) == HOME_NAV_SECTION && n.section == HOME_SEC_CONSOLES);
  assert(home_nav_key(&n, HOME_KEY_UP, shapes) == HOME_NAV_NONE); /* no wrap */
  for (int i = 0; i < 10; i++)
    home_nav_key(&n, HOME_KEY_DOWN, shapes);
  assert(n.section == HOME_SEC_QUIT);
}

/* catches: entering the content not returning to the element last chosen there; Circle or Left
 * at the edge not coming back; an empty section trapping the focus. */
static void test_enter_back_and_memory(void) {
  HomeNav n;
  home_nav_init(&n);
  set_shapes(2, 0);
  n.section = HOME_SEC_SETTINGS;
  assert(home_nav_key(&n, HOME_KEY_RIGHT, shapes) == HOME_NAV_ENTER && n.zone == HOME_ZONE_CONTENT);
  assert(home_nav_key(&n, HOME_KEY_DOWN, shapes) == HOME_NAV_MOVED && home_nav_focus(&n).row == 1);
  assert(home_nav_key(&n, HOME_KEY_CANCEL, shapes) == HOME_NAV_BACK && n.zone == HOME_ZONE_MENU);
  assert(home_nav_key(&n, HOME_KEY_CONFIRM, shapes) == HOME_NAV_ENTER);
  assert(home_nav_focus(&n).row == 1); /* remembered */
  assert(home_nav_key(&n, HOME_KEY_LEFT, shapes) == HOME_NAV_BACK);
  /* Sessions has nothing yet: Right and Cross stay in the menu. */
  n.section = HOME_SEC_SESSIONS;
  assert(home_nav_key(&n, HOME_KEY_RIGHT, shapes) == HOME_NAV_NONE && n.zone == HOME_ZONE_MENU);
  assert(home_nav_key(&n, HOME_KEY_CONFIRM, shapes) == HOME_NAV_NONE);
}

/* catches: the console card row and the hero not working as the mock: Down lands on the selected
 * console's card, Left at the first card returns to the menu, Up goes back to Connect. */
static void test_consoles_grid(void) {
  HomeNav n;
  home_nav_init(&n);
  set_shapes(3, 2);
  assert(home_nav_key(&n, HOME_KEY_CONFIRM, shapes) == HOME_NAV_ENTER);
  assert(home_nav_focus(&n).row == 0 && home_nav_focus(&n).col == 0); /* Connect */
  assert(home_nav_key(&n, HOME_KEY_CONFIRM, shapes) == HOME_NAV_ACTIVATE);
  assert(home_nav_key(&n, HOME_KEY_RIGHT, shapes) == HOME_NAV_MOVED && home_nav_focus(&n).col == 1);
  assert(home_nav_key(&n, HOME_KEY_RIGHT, shapes) == HOME_NAV_NONE); /* Options is the last */
  assert(home_nav_key(&n, HOME_KEY_DOWN, shapes) == HOME_NAV_MOVED);
  assert(home_nav_focus(&n).row == 1 && home_nav_focus(&n).col == 2); /* the selected console */
  assert(home_nav_key(&n, HOME_KEY_RIGHT, shapes) == HOME_NAV_MOVED && home_nav_focus(&n).col == 3);
  assert(home_nav_key(&n, HOME_KEY_RIGHT, shapes) == HOME_NAV_NONE); /* Add console is last */
  assert(home_nav_key(&n, HOME_KEY_DOWN, shapes) == HOME_NAV_NONE);
  assert(home_nav_key(&n, HOME_KEY_OPTIONS, shapes) == HOME_NAV_OPTIONS);
  for (int i = 0; i < 3; i++)
    assert(home_nav_key(&n, HOME_KEY_LEFT, shapes) == HOME_NAV_MOVED);
  assert(home_nav_key(&n, HOME_KEY_LEFT, shapes) == HOME_NAV_BACK);
  assert(home_nav_key(&n, HOME_KEY_RIGHT, shapes) == HOME_NAV_ENTER);
  assert(home_nav_key(&n, HOME_KEY_UP, shapes) == HOME_NAV_MOVED);
  assert(home_nav_focus(&n).row == 0 && home_nav_focus(&n).col == 0);
}

/* catches: L and R not changing section from the content, or dropping the focus into an empty
 * section's content. */
static void test_l_r_from_anywhere(void) {
  HomeNav n;
  home_nav_init(&n);
  set_shapes(1, 0);
  home_nav_key(&n, HOME_KEY_CONFIRM, shapes);
  assert(home_nav_key(&n, HOME_KEY_NEXT, shapes) == HOME_NAV_SECTION);
  assert(n.section == HOME_SEC_SESSIONS && n.zone == HOME_ZONE_MENU); /* empty: menu */
  assert(home_nav_key(&n, HOME_KEY_NEXT, shapes) == HOME_NAV_SECTION && n.section == HOME_SEC_CONTROLLER);
  assert(home_nav_key(&n, HOME_KEY_NEXT, shapes) == HOME_NAV_SECTION && n.section == HOME_SEC_SETTINGS);
  n.zone = HOME_ZONE_CONTENT;
  assert(home_nav_key(&n, HOME_KEY_NEXT, shapes) == HOME_NAV_SECTION);
  assert(n.section == HOME_SEC_HELP && n.zone == HOME_ZONE_CONTENT);
  assert(home_nav_key(&n, HOME_KEY_PREV, shapes) == HOME_NAV_SECTION && n.section == HOME_SEC_SETTINGS);
}

/* catches: a console removed while its card was focused leaving the focus outside the row. */
static void test_shrinking_content_is_clamped(void) {
  HomeNav n;
  home_nav_init(&n);
  set_shapes(4, 0);
  home_nav_key(&n, HOME_KEY_CONFIRM, shapes);
  home_nav_key(&n, HOME_KEY_DOWN, shapes);
  for (int i = 0; i < 4; i++)
    home_nav_key(&n, HOME_KEY_RIGHT, shapes);
  assert(home_nav_focus(&n).col == 4);
  set_shapes(1, 0);
  home_nav_clamp(&n, shapes);
  assert(home_nav_focus(&n).row == 1 && home_nav_focus(&n).col == 1);
  set_shapes(0, 0); /* no console: the hero has one button, Add console */
  home_nav_clamp(&n, shapes);
  assert(home_nav_focus(&n).col == 0);
}

int main(void) {
  test_menu_goes_up_and_down();
  test_enter_back_and_memory();
  test_consoles_grid();
  test_l_r_from_anywhere();
  test_shrinking_content_is_clamped();
  printf("home_nav_tests: all passed\n");
  return 0;
}
