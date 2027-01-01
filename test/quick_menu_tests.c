// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for the stream menu's state machine, vita/include/quick_menu.h (two pages since
// VitaPlay 0.1.30, three since 0.1.35). Run with ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

#include "quick_menu.h"

enum {
  UP = 1,
  DOWN = 2,
  CROSS = 4,
  CIRCLE = 8,
  L = 16,
  R = 32,
  START = 64,
  LEFT = 256,
  RIGHT = 512
};
static const QmButtons B = {.up = UP,
                            .down = DOWN,
                            .left = LEFT,
                            .right = RIGHT,
                            .confirm = CROSS,
                            .cancel = CIRCLE,
                            .l = L,
                            .r = R,
                            .start = START};

/* A press: the buttons, then released. Returns the action of the press. */
static QmAction press(QuickMenu *m, uint32_t buttons) {
  const QmAction a = qm_buttons(m, buttons, &B);
  assert(qm_buttons(m, 0, &B) == QM_ACT_NONE);
  return a;
}

/* A tap at (x, y): one finger down, then lifted. Returns the action of the lift. */
static QmAction tap(QuickMenu *m, int x, int y) {
  assert(qm_touch(m, 1, x, y) == QM_ACT_NONE);
  return qm_touch(m, 0, 0, 0);
}

static QmAction tap_item(QuickMenu *m, int item) {
  int x, y, w, h;
  qm_item_rect(item, &x, &y, &w, &h);
  return tap(m, x + w / 2, y + h / 2);
}

static void open_menu(QuickMenu *m) {
  qm_init(m);
  m->rates = 6;
  m->rate_now = 2;
  assert(press(m, L | R | START) == QM_ACT_OPEN);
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

/* Down goes through the rows of the menu and wraps; the two buttons of a row are reached with Left
 * and Right, and leaving that row lands on the left one next time. */
static void test_navigation(void) {
  QuickMenu m;
  open_menu(&m);
  static const int DOWNS[] = {QM_PS_BUTTON, QM_MARK,  QM_DISPLAY, QM_STATS, QM_BITRATE,
                              QM_RESTORE,   QM_TESTS, QM_QUIT,    QM_RESUME};
  for (unsigned i = 0; i < sizeof(DOWNS) / sizeof(DOWNS[0]); i++) {
    assert(press(&m, DOWN) == QM_ACT_NONE);
    assert(m.selected == DOWNS[i]);
  }
  assert(press(&m, UP) == QM_ACT_NONE && m.selected == QM_QUIT);
  assert(press(&m, UP) == QM_ACT_NONE && m.selected == QM_TESTS);
  assert(press(&m, LEFT) == QM_ACT_NONE && m.selected == QM_TESTS);
  m.selected = QM_PS_BUTTON;
  assert(press(&m, LEFT) == QM_ACT_NONE && m.selected == QM_PS_BUTTON);
  assert(press(&m, RIGHT) == QM_ACT_NONE && m.selected == QM_TOUCHPAD);
  assert(press(&m, RIGHT) == QM_ACT_NONE && m.selected == QM_TOUCHPAD);
  assert(press(&m, DOWN) == QM_ACT_NONE && m.selected == QM_MARK);
  assert(press(&m, UP) == QM_ACT_NONE && m.selected == QM_PS_BUTTON);
}

static void test_actions(void) {
  /* The menu stays for a setting, and closes for what acts on the game. */
  static const struct {
    int item;
    QmAction action;
    bool stays;
  } CASES[] = {
      {QM_RESUME, QM_ACT_CLOSE, false},
      {QM_PS_BUTTON, QM_ACT_PS_BUTTON, false},
      {QM_TOUCHPAD, QM_ACT_TOUCHPAD, false},
      {QM_MARK, QM_ACT_MARK, false},
      {QM_DISPLAY, QM_ACT_CYCLE_DISPLAY, true},
      {QM_STATS, QM_ACT_TOGGLE_STATS, true},
      {QM_RESTORE, QM_ACT_RESTORE, false},
      {QM_MEASURE, QM_ACT_MEASURE_DELAY, false},
      {QM_LOSS_REPORTS, QM_ACT_CYCLE_LOSS_REPORTS, true},
      {QM_RELAUNCH, QM_ACT_TOGGLE_RELAUNCH, true},
      {QM_LATE_WAIT, QM_ACT_TOGGLE_LATE_WAIT, true},
      {QM_LATE_DRAW, QM_ACT_CYCLE_LATE_DRAW, true},
      {QM_SKIP_REPEATS, QM_ACT_TOGGLE_SKIP, true},
  };
  for (unsigned i = 0; i < sizeof(CASES) / sizeof(CASES[0]); i++) {
    QuickMenu m;
    open_menu(&m);
    m.selected = CASES[i].item;
    assert(press(&m, CROSS) == CASES[i].action);
    assert(m.open == CASES[i].stays);
    if (m.open)
      assert(m.selected == CASES[i].item);
  }
}

/* Tests opens on its first row; Back and Circle return to the menu, on Tests; Circle there closes.
 */
static void test_the_page_of_the_tests(void) {
  QuickMenu m;
  open_menu(&m);
  m.selected = QM_TESTS;
  assert(press(&m, CROSS) == QM_ACT_PAGE && m.open && m.selected == QM_FIRST_TEST);
  assert(qm_page_of(m.selected) == 1);
  assert(press(&m, UP) == QM_ACT_NONE && m.selected == QM_BACK);
  assert(press(&m, DOWN) == QM_ACT_NONE && m.selected == QM_FIRST_TEST);
  assert(press(&m, CIRCLE) == QM_ACT_PAGE && m.open && m.selected == QM_TESTS);
  assert(press(&m, CROSS) == QM_ACT_PAGE);
  m.selected = QM_BACK;
  assert(press(&m, CROSS) == QM_ACT_PAGE && m.selected == QM_TESTS);
  assert(press(&m, CIRCLE) == QM_ACT_CLOSE && !m.open);
}

/* Bitrate opens on the one in use, goes round those offered and Back, and a choice closes the menu;
 * a place that is not offered is neither reached nor touched. */
static void test_the_page_of_the_bitrates(void) {
  QuickMenu m;
  open_menu(&m);
  m.selected = QM_BITRATE;
  assert(press(&m, CROSS) == QM_ACT_PAGE && m.open && m.selected == QM_RATE + 2);
  assert(qm_page_of(m.selected) == 2);
  for (int i = 3; i < 6; i++)
    assert(press(&m, DOWN) == QM_ACT_NONE && m.selected == QM_RATE + i);
  assert(press(&m, DOWN) == QM_ACT_NONE && m.selected == QM_RATE_BACK);
  assert(press(&m, DOWN) == QM_ACT_NONE && m.selected == QM_RATE);
  assert(press(&m, UP) == QM_ACT_NONE && m.selected == QM_RATE_BACK);
  assert(press(&m, UP) == QM_ACT_NONE && m.selected == QM_RATE + 5);
  assert(press(&m, CIRCLE) == QM_ACT_PAGE && m.open && m.selected == QM_BITRATE);
  assert(press(&m, CROSS) == QM_ACT_PAGE);
  assert(tap_item(&m, QM_RATE + 6) == QM_ACT_NONE && m.open); /* 25 Mbit/s is not offered */
  assert(tap_item(&m, QM_RATE + 4) == QM_ACT_BITRATE && !m.open && m.rate == 4);
  open_menu(&m);
  m.rates = 7;
  m.rate_now = -1; /* a held bitrate that is none of the list */
  m.selected = QM_BITRATE;
  assert(press(&m, CROSS) == QM_ACT_PAGE && m.selected == QM_RATE);
  assert(press(&m, UP) == QM_ACT_NONE && press(&m, UP) == QM_ACT_NONE);
  assert(m.selected == QM_RATE + 6 && press(&m, CROSS) == QM_ACT_BITRATE && m.rate == 6);
  /* nothing known yet: the row does nothing */
  open_menu(&m);
  m.rates = 0;
  m.selected = QM_BITRATE;
  assert(press(&m, CROSS) == QM_ACT_NONE && m.open && m.selected == QM_BITRATE);
}

static void test_quit_needs_two_presses(void) {
  QuickMenu m;
  open_menu(&m);
  m.selected = QM_QUIT;
  assert(press(&m, CROSS) == QM_ACT_NONE && m.open && m.confirm_quit);
  assert(press(&m, UP) == QM_ACT_NONE && !m.confirm_quit); /* moving away forgets it */
  assert(press(&m, DOWN) == QM_ACT_NONE && m.selected == QM_QUIT);
  assert(press(&m, CROSS) == QM_ACT_NONE && m.confirm_quit);
  assert(press(&m, CROSS) == QM_ACT_QUIT && !m.open);
}

static void test_three_fingers_and_taps(void) {
  QuickMenu m;
  qm_init(&m);
  assert(qm_touch(&m, 2, 100, 100) == QM_ACT_NONE);
  assert(qm_touch(&m, 3, 100, 100) == QM_ACT_OPEN);
  /* The fingers that opened it are not a tap. */
  assert(qm_touch(&m, 1, 100, QM_ROWS_Y + 10) == QM_ACT_NONE);
  assert(qm_touch(&m, 0, 0, 0) == QM_ACT_NONE && m.open);
  assert(tap_item(&m, QM_STATS) == QM_ACT_TOGGLE_STATS && m.selected == QM_STATS);
  assert(tap_item(&m, QM_TESTS) == QM_ACT_PAGE && qm_page_of(m.selected) == 1);
  assert(tap_item(&m, QM_LATE_WAIT) == QM_ACT_TOGGLE_LATE_WAIT);
  assert(tap_item(&m, QM_BACK) == QM_ACT_PAGE && m.selected == QM_TESTS);
  assert(tap(&m, QM_X + 4, QM_Y + 4) == QM_ACT_NONE && m.open); /* the head */
  assert(tap_item(&m, QM_TOUCHPAD) == QM_ACT_TOUCHPAD && !m.open);
  assert(qm_touch(&m, 3, 700, 300) == QM_ACT_OPEN);
  assert(qm_touch(&m, 0, 0, 0) == QM_ACT_NONE);
  assert(tap(&m, 800, 300) == QM_ACT_CLOSE && !m.open); /* outside */
}

/* Every item stays inside the panel, on the grid, and no two of a page overlap. */
static void test_layout(void) {
  for (int a = 0; a < QM_COUNT; a++) {
    int ax, ay, aw, ah;
    qm_item_rect(a, &ax, &ay, &aw, &ah);
    assert(ax >= QM_X + QM_ROW_INSET && ax + aw <= QM_X + QM_W - QM_ROW_INSET);
    assert(ay >= QM_ROWS_Y && ay + ah <= QM_Y + QM_H - 8);
    assert(ax % 8 == 0 && ay % 8 == 0 && aw % 8 == 0 && ah % 8 == 0);
    assert(qm_item_at(qm_page_of(a), QM_RATES_MAX, ax, ay) == a);
    assert(qm_item_at(qm_page_of(a), QM_RATES_MAX, ax + aw - 1, ay + ah - 1) == a);
    for (int b = a + 1; b < QM_COUNT; b++) {
      int bx, by, bw, bh;
      if (qm_page_of(a) != qm_page_of(b))
        continue;
      qm_item_rect(b, &bx, &by, &bw, &bh);
      assert(ax + aw <= bx || bx + bw <= ax || ay + ah <= by || by + bh <= ay);
    }
  }
  assert(qm_item_at(0, 6, QM_X - 1, 200) == -2);
  assert(qm_item_at(0, 6, QM_X + QM_W, 200) == -2);
  assert(qm_item_at(0, 6, QM_X + 20, QM_Y + 10) == -1);
}

int main(void) {
  test_combo_opens_and_closes();
  test_navigation();
  test_actions();
  test_the_page_of_the_tests();
  test_the_page_of_the_bitrates();
  test_quit_needs_two_presses();
  test_three_fingers_and_taps();
  test_layout();
  printf("quick_menu_tests: all passed\n");
  return 0;
}
