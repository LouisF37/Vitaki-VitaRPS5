/**
 * @file home_nav.c
 * @brief VitaPlay Home focus model (see home_nav.h)
 */

#include "ui/home_nav.h"

#include <string.h>

void home_nav_init(HomeNav *n) {
  memset(n, 0, sizeof(*n));
  n->zone = HOME_ZONE_MENU;
  n->section = HOME_SEC_CONSOLES;
}

static int clampi(int v, int lo, int hi) {
  if (hi < lo)
    return lo;
  return v < lo ? lo : (v > hi ? hi : v);
}

/* The first non-empty row at or after @from going in @dir (+1 or -1), or -1. */
static int row_with_cols(const HomeShape *s, int from, int dir) {
  for (int r = from; r >= 0 && r < s->rows && r < HOME_NAV_MAX_ROWS; r += dir)
    if (s->cols[r] > 0)
      return r;
  return -1;
}

static void clamp_spot(HomeSpot *p, const HomeShape *s) {
  if (s->rows <= 0) {
    p->row = 0;
    p->col = 0;
    return;
  }
  p->row = clampi(p->row, 0, s->rows - 1);
  if (s->cols[p->row] <= 0) {
    int r = row_with_cols(s, p->row, 1);
    if (r < 0)
      r = row_with_cols(s, p->row, -1);
    p->row = r < 0 ? 0 : r;
  }
  p->col = clampi(p->col, 0, s->cols[p->row] - 1);
}

void home_nav_clamp(HomeNav *n, const HomeShape shapes[HOME_SEC_COUNT]) {
  for (int i = 0; i < HOME_SEC_COUNT; i++)
    clamp_spot(&n->spot[i], &shapes[i]);
}

static bool has_content(const HomeShape *s) {
  return row_with_cols(s, 0, 1) >= 0;
}

/* Move to section @to (clamped); the zone stays, except that a section with nothing to focus
 * keeps the focus in the menu. */
static HomeNavEvent go_section(HomeNav *n, int to, const HomeShape shapes[HOME_SEC_COUNT]) {
  to = clampi(to, 0, HOME_SEC_COUNT - 1);
  if (to == (int)n->section)
    return HOME_NAV_NONE;
  n->section = (HomeSection)to;
  if (n->zone == HOME_ZONE_CONTENT && !has_content(&shapes[to]))
    n->zone = HOME_ZONE_MENU;
  return HOME_NAV_SECTION;
}

static HomeNavEvent menu_key(HomeNav *n, HomeKey key, const HomeShape shapes[HOME_SEC_COUNT]) {
  switch (key) {
    case HOME_KEY_UP:
      return go_section(n, (int)n->section - 1, shapes);
    case HOME_KEY_DOWN:
      return go_section(n, (int)n->section + 1, shapes);
    case HOME_KEY_RIGHT:
    case HOME_KEY_CONFIRM:
      if (!has_content(&shapes[n->section]))
        return HOME_NAV_NONE;
      n->zone = HOME_ZONE_CONTENT;
      return HOME_NAV_ENTER;
    default:
      return HOME_NAV_NONE;
  }
}

static HomeNavEvent content_key(HomeNav *n, HomeKey key, const HomeShape *s) {
  HomeSpot *p = &n->spot[n->section];
  switch (key) {
    case HOME_KEY_LEFT:
      if (p->col > 0) {
        p->col--;
        return HOME_NAV_MOVED;
      }
      n->zone = HOME_ZONE_MENU;
      return HOME_NAV_BACK;
    case HOME_KEY_CANCEL:
      n->zone = HOME_ZONE_MENU;
      return HOME_NAV_BACK;
    case HOME_KEY_RIGHT:
      if (p->col + 1 < s->cols[p->row]) {
        p->col++;
        return HOME_NAV_MOVED;
      }
      return HOME_NAV_NONE;
    case HOME_KEY_UP:
    case HOME_KEY_DOWN: {
      const int r =
          row_with_cols(s, p->row + (key == HOME_KEY_DOWN ? 1 : -1), key == HOME_KEY_DOWN ? 1 : -1);
      if (r < 0)
        return HOME_NAV_NONE;
      p->row = r;
      /* A list of one element per row keeps column 0; a row of elements takes its entry. */
      p->col = clampi(s->entry_col[r], 0, s->cols[r] - 1);
      return HOME_NAV_MOVED;
    }
    case HOME_KEY_CONFIRM:
      return HOME_NAV_ACTIVATE;
    case HOME_KEY_OPTIONS:
      return HOME_NAV_OPTIONS;
    default:
      return HOME_NAV_NONE;
  }
}

HomeNavEvent home_nav_key(HomeNav *n, HomeKey key, const HomeShape shapes[HOME_SEC_COUNT]) {
  home_nav_clamp(n, shapes);
  if (key == HOME_KEY_PREV)
    return go_section(n, (int)n->section - 1, shapes);
  if (key == HOME_KEY_NEXT)
    return go_section(n, (int)n->section + 1, shapes);
  if (n->zone == HOME_ZONE_MENU)
    return menu_key(n, key, shapes);
  return content_key(n, key, &shapes[n->section]);
}
