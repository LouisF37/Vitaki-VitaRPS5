// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for the in-stream menu's state machine, vita/include/quick_menu.h (VitaPlay
// beta 1). Run with ./tools/native_tests.sh, or:
//   cc -std=c99 -Wall -Wextra -I vita/include test/quick_menu_tests.c -o /tmp/quick_menu_tests

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "quick_menu.h"

enum { UP = 1, DOWN = 2, CROSS = 4, CIRCLE = 8, L = 16, R = 32, START = 64, TRI = 128 };
static const QmButtons B = {UP, DOWN, CROSS, CIRCLE, L, R, START};

/* A press: the buttons, then released. Returns the action of the press. */
static QmAction press(QuickMenu *m, uint32_t buttons) {
  QmAction a = qm_buttons(m, buttons, &B);
  QmAction b = qm_buttons(m, 0, &B);
  assert(b == QM_ACT_NONE || b == QM_ACT_CLOSE);
  return a;
}

/* A tap at (x, y): one finger down, then lifted. Returns the action of the lift. */
static QmAction tap(QuickMenu *m, int x, int y) {
  assert(qm_touch(m, 1, x, y) == QM_ACT_NONE);
  return qm_touch(m, 0, 0, 0);
}

static int row_y(int row) {
  return QM_Y + QM_HEAD + row * QM_ROW_PITCH + QM_ROW_H / 2;
}

static void test_combo_opens_and_closes(void) {
  QuickMenu m;
  qm_init(&m);
  assert(!qm_blocks(&m, 0, 0));
  /* L and R first, then Start: the press of the combo opens. */
  assert(qm_buttons(&m, L | R, &B) == QM_ACT_NONE);
  assert(qm_buttons(&m, L | R | START, &B) == QM_ACT_OPEN);
  assert(m.open && m.selected == QM_RESUME);
  /* Holding it does nothing more. */
  assert(qm_buttons(&m, L | R | START, &B) == QM_ACT_NONE);
  assert(m.open && qm_blocks(&m, L | R | START, 0));
  assert(qm_buttons(&m, 0, &B) == QM_ACT_NONE);
  /* Pressed again: closes; the game waits for the release. */
  assert(qm_buttons(&m, L | R | START, &B) == QM_ACT_CLOSE);
  assert(!m.open);
  assert(qm_blocks(&m, L | R | START, 0));
  assert(!qm_blocks(&m, 0, 0));
  assert(!qm_blocks(&m, CROSS, 0)); /* once released, the game gets buttons again */
}

static void test_navigation_and_actions(void) {
  QuickMenu m;
  qm_init(&m);
  qm_buttons(&m, L | R | START, &B);
  qm_buttons(&m, 0, &B);
  assert(press(&m, DOWN) == QM_ACT_NONE && m.selected == QM_STATS);
  assert(press(&m, CROSS) == QM_ACT_TOGGLE_STATS && m.open);
  assert(press(&m, DOWN) == QM_ACT_NONE && m.selected == QM_DISPLAY);
  assert(press(&m, CROSS) == QM_ACT_CYCLE_DISPLAY && m.open);
  /* Measure delay closes the menu: the test runs in the game. */
  assert(press(&m, DOWN) == QM_ACT_NONE && m.selected == QM_MEASURE);
  assert(press(&m, CROSS) == QM_ACT_MEASURE_DELAY && !m.open);
  qm_buttons(&m, 0, &B);
  qm_buttons(&m, L | R | START, &B);
  qm_buttons(&m, 0, &B);
  assert(m.open);
  m.selected = QM_MEASURE;
  assert(press(&m, DOWN) == QM_ACT_NONE && press(&m, CROSS) == QM_ACT_CYCLE_LOSS_REPORTS);
  assert(m.open && m.selected == QM_LOSS_REPORTS);
  assert(press(&m, DOWN) == QM_ACT_NONE && press(&m, CROSS) == QM_ACT_TOGGLE_RELAUNCH);
  assert(m.open && m.selected == QM_RELAUNCH);
  /* Relaunch now closes the menu at once. */
  assert(press(&m, DOWN) == QM_ACT_NONE && m.selected == QM_RELAUNCH_NOW);
  assert(press(&m, CROSS) == QM_ACT_RELAUNCH_NOW && !m.open);
  qm_buttons(&m, 0, &B);
  qm_buttons(&m, L | R | START, &B);
  qm_buttons(&m, 0, &B);
  assert(m.open);
  /* Up from the first row wraps to the last. */
  m.selected = QM_RESUME;
  assert(press(&m, UP) == QM_ACT_NONE && m.selected == QM_QUIT);
  assert(press(&m, DOWN) == QM_ACT_NONE && m.selected == QM_RESUME);
  /* Resume closes. */
  assert(press(&m, CROSS) == QM_ACT_CLOSE && !m.open);
  /* Other buttons do nothing while closed. */
  assert(press(&m, CROSS) == QM_ACT_NONE && press(&m, TRI) == QM_ACT_NONE);
}

static void test_quit_needs_two_presses(void) {
  QuickMenu m;
  qm_init(&m);
  qm_buttons(&m, L | R | START, &B);
  qm_buttons(&m, 0, &B);
  m.selected = QM_QUIT;
  assert(press(&m, CROSS) == QM_ACT_NONE && m.confirm_quit && m.open);
  /* Moving away forgets the first press. */
  assert(press(&m, UP) == QM_ACT_NONE && !m.confirm_quit);
  assert(press(&m, DOWN) == QM_ACT_NONE);
  assert(press(&m, CROSS) == QM_ACT_NONE && m.confirm_quit);
  assert(press(&m, CROSS) == QM_ACT_QUIT && !m.open);
}

static void test_cancel_closes(void) {
  QuickMenu m;
  qm_init(&m);
  qm_buttons(&m, L | R | START, &B);
  qm_buttons(&m, 0, &B);
  assert(press(&m, CIRCLE) == QM_ACT_CLOSE && !m.open);
}

static void test_three_fingers_and_taps(void) {
  QuickMenu m;
  qm_init(&m);
  /* One or two fingers do not open it. */
  assert(qm_touch(&m, 1, 10, 10) == QM_ACT_NONE);
  assert(qm_touch(&m, 2, 10, 10) == QM_ACT_NONE);
  assert(qm_touch(&m, 3, 10, 10) == QM_ACT_OPEN && m.open);
  /* The opening fingers are not a tap, even when they lift over a row. */
  assert(qm_touch(&m, 1, QM_X + 10, row_y(QM_QUIT)) == QM_ACT_NONE);
  assert(qm_touch(&m, 0, 0, 0) == QM_ACT_NONE && m.open);
  /* A tap on a row selects and runs it. */
  assert(tap(&m, QM_X + 10, row_y(QM_STATS)) == QM_ACT_TOGGLE_STATS && m.selected == QM_STATS);
  assert(tap(&m, QM_X + 10, row_y(QM_QUIT)) == QM_ACT_NONE && m.confirm_quit);
  assert(tap(&m, QM_X + 10, row_y(QM_QUIT)) == QM_ACT_QUIT && !m.open);
  /* Reopen; a tap on the panel's title does nothing; a tap outside closes. */
  qm_touch(&m, 3, 10, 10);
  qm_touch(&m, 0, 0, 0);
  assert(tap(&m, QM_X + 10, QM_Y + 5) == QM_ACT_NONE && m.open);
  assert(tap(&m, 5, 5) == QM_ACT_CLOSE && !m.open);
  /* The game waits until the last finger is lifted. */
  assert(!qm_blocks(&m, 0, 0));
}

static void test_row_hit_test(void) {
  assert(qm_row_at(QM_X - 1, row_y(0)) == -2);
  assert(qm_row_at(QM_X + QM_W, row_y(0)) == -2);
  assert(qm_row_at(QM_X, QM_Y) == -1);
  assert(qm_row_at(QM_X, QM_Y + QM_H - 1) == -1);
  for (int r = 0; r < QM_COUNT; r++) {
    assert(qm_row_at(QM_X + 1, row_y(r)) == r);
    /* the 8 px gap under a row is no row, so a tap between two rows runs neither */
    assert(qm_row_at(QM_X + 1, QM_Y + QM_HEAD + r * QM_ROW_PITCH + QM_ROW_H) == -1);
  }
  /* The panel fits on the screen and keeps 16 px under it (mock-up 13: 16 to 528). */
  assert(QM_Y + QM_H == 528);
  assert(QM_X + QM_W <= 960 && QM_Y + QM_H <= 544);
}

int main(void) {
  test_combo_opens_and_closes();
  test_navigation_and_actions();
  test_quit_needs_two_presses();
  test_cancel_closes();
  test_three_fingers_and_taps();
  test_row_hit_test();
  printf("quick_menu_tests: all passed\n");
  return 0;
}
