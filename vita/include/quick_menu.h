/**
 * @file quick_menu.h
 * @brief VitaPlay beta 1: the in-stream menu's state machine (pure, host-tested)
 *
 * Kept free of drawing and of Vita calls so it is tested on a PC (test/quick_menu_tests.c), as
 * VitaMoon's quickmenu_logic.h. The input thread (host_input.c) owns the state and carries out
 * the actions; the UI thread draws the copy it publishes (video_overlay.c).
 *
 * Open and close: L + R + Start, or three fingers on the front screen. While open: the directions
 * move, Confirm runs the item, Cancel closes (from another page it goes back to the menu); a tap
 * on an item runs it, a tap outside the panel closes. Quit asks for a second press. The game
 * receives nothing while the menu is open, nor until every button and finger is released after it
 * closes, except the PS button or the touchpad click the menu was asked to send.
 */

#ifndef VITAPLAY_QUICK_MENU_H
#define VITAPLAY_QUICK_MENU_H

#include <stdbool.h>
#include <stdint.h>

/** The most bitrates the page can show. */
#define QM_RATES_MAX 7

/** The items (VitaPlay 0.1.30, mock-up 05). The menu holds what serves during a game; what serves
 * to measure VitaPlay is on its own page, Tests. VitaPlay 0.1.35: the bitrates have a page too, one
 * row each, since a choice reconnects. */
enum {
  /* The menu, top to bottom; the PS button and the touchpad click share a row. */
  QM_RESUME,
  QM_PS_BUTTON,
  QM_TOUCHPAD,
  QM_MARK, /* 0.1.38: a line in the session log, to find this moment again */
  QM_DISPLAY,
  QM_STATS,
  QM_BITRATE, /* the page of the bitrates */
  QM_RESTORE, /* Restore full quality: reconnect, the PS5 starts again at the full bitrate */
  QM_TESTS,
  QM_QUIT,
  /* The page Tests */
  QM_MEASURE, /* start or stop the "Measure delay" test (press_measure.h) */
  QM_LOSS_REPORTS,
  QM_RELAUNCH,
  QM_LATE_WAIT,
  QM_LATE_DRAW,
  QM_SKIP_REPEATS,
  QM_BACK,
  /* The page Bitrate, lowest first; QuickMenu.rates says how many are offered */
  QM_RATE,
  QM_RATE_BACK = QM_RATE + QM_RATES_MAX,
  QM_COUNT,
  QM_FIRST_TEST = QM_MEASURE,
};

/** What an input asks for. */
typedef enum {
  QM_ACT_NONE,
  QM_ACT_OPEN,                ///< the menu just opened
  QM_ACT_CLOSE,               ///< back to the game
  QM_ACT_TOGGLE_STATS,        ///< statistics: Off, Light, Full in turn (the menu stays)
  QM_ACT_CYCLE_DISPLAY,       ///< next display mode (the menu stays)
  QM_ACT_CYCLE_LOSS_REPORTS,  ///< next Loss reports value (the menu stays)
  QM_ACT_TOGGLE_RELAUNCH,     ///< auto relaunch on or off (the menu stays)
  QM_ACT_TOGGLE_LATE_WAIT,    ///< Late packet wait on or off (the menu stays)
  QM_ACT_CYCLE_LATE_DRAW,     ///< Smooth late draw: Off, On, Direct (the menu stays)
  QM_ACT_TOGGLE_SKIP,         ///< Skip repeated pictures on or off (the menu stays)
  QM_ACT_PAGE,                ///< the menu shows its other page
  QM_ACT_PS_BUTTON,           ///< press the PS button for the player (the menu closes)
  QM_ACT_TOUCHPAD,            ///< click the touchpad for the player (the menu closes)
  QM_ACT_MARK,                ///< mark this moment in the session log (the menu closes)
  QM_ACT_RESTORE,             ///< reconnect at once (the menu closes)
  QM_ACT_BITRATE,             ///< reconnect at QuickMenu.rate (the menu closes)
  QM_ACT_MEASURE_DELAY,       ///< start or stop the delay test (the menu closes)
  QM_ACT_QUIT,                ///< quit the stream (second press on Quit)
} QmAction;

/** The button bits to read, so the logic needs no SDK header (host_input.c passes SCE_CTRL_*). */
typedef struct {
  uint32_t up, down, left, right, confirm, cancel, l, r, start;
} QmButtons;

typedef struct {
  bool open;
  bool confirm_quit;  ///< Quit pressed once: the next press quits
  bool wait_release;  ///< closed: the game gets nothing until all is released
  int selected;
  uint32_t prev;     ///< buttons of the previous sample, for presses
  bool combo_held;   ///< L + R + Start held at the previous sample
  int prev_fingers;  ///< front-screen fingers at the previous sample
  int touch_row;     ///< item the finger went down on; -1 none, -2 outside, -3 wait for lift
  int rates;         ///< how many bitrates the page offers (set by the owner before qm_open())
  int rate_now;      ///< the one the stream uses, where the page opens; -1 for another value
  int rate;          ///< the one chosen, for QM_ACT_BITRATE
} QuickMenu;

/* Layout on the 960 x 544 screen (8 px grid, mock-up 05), shared by the drawing and the touch test:
 * a near-black panel 24 px from the left and 16 from the top, its head (the console's name, the
 * clock, the time played, the battery), then rows of 40 px every 48 px from y 88, 16 px inside the
 * panel; the last item of a page, Quit or Back, sits at the bottom. */
#define QM_X 24
#define QM_Y 16
#define QM_W 352
#define QM_H 512
#define QM_ROWS_Y 88
#define QM_LAST_Y 472
#define QM_ROW_H 40
#define QM_ROW_PITCH 48
#define QM_ROW_INSET 16
#define QM_HALF_W 152

/** The page an item is on: 0 the menu, 1 Tests, 2 the bitrates. */
static inline int qm_page_of(int item) {
  return item >= QM_RATE ? 2 : (item >= QM_FIRST_TEST ? 1 : 0);
}

/** The row an item is on, from the top of its page. */
static inline int qm_row_of(int item) {
  if (item >= QM_RATE)
    return item - QM_RATE;
  if (item >= QM_FIRST_TEST)
    return item - QM_FIRST_TEST;
  return item <= QM_PS_BUTTON ? item : item - 1; /* two items on the second row */
}

/** Where an item is drawn and touched. */
static inline void qm_item_rect(int item, int *x, int *y, int *w, int *h) {
  *x = QM_X + QM_ROW_INSET + (item == QM_TOUCHPAD ? QM_HALF_W + QM_ROW_INSET : 0);
  *w = item == QM_PS_BUTTON || item == QM_TOUCHPAD ? QM_HALF_W : QM_W - 2 * QM_ROW_INSET;
  *h = QM_ROW_H;
  *y = item == QM_QUIT || item == QM_BACK || item == QM_RATE_BACK
           ? QM_LAST_Y
           : QM_ROWS_Y + qm_row_of(item) * QM_ROW_PITCH;
}

/** False for a bitrate that is not offered: not drawn, not touched, not chosen. */
static inline bool qm_item_shown(int item, int rates) {
  return item < QM_RATE || item >= QM_RATE + QM_RATES_MAX || item < QM_RATE + rates;
}

/** The item of @page under (x, y) in screen pixels, @rates bitrates being offered; -1 inside the
 * panel but on none, -2 outside. */
static inline int qm_item_at(int page, int rates, int x, int y) {
  if (x < QM_X || x >= QM_X + QM_W || y < QM_Y || y >= QM_Y + QM_H)
    return -2;
  for (int i = 0; i < QM_COUNT; i++) {
    int ix, iy, iw, ih;
    if (qm_page_of(i) != page || !qm_item_shown(i, rates))
      continue;
    qm_item_rect(i, &ix, &iy, &iw, &ih);
    if (x >= ix && x < ix + iw && y >= iy && y < iy + ih)
      return i;
  }
  return -1;
}

static inline void qm_init(QuickMenu *m) {
  m->open = false;
  m->confirm_quit = false;
  m->wait_release = false;
  m->selected = QM_RESUME;
  m->prev = 0;
  m->combo_held = false;
  m->prev_fingers = 0;
  m->touch_row = -1;
  m->rates = 0;
  m->rate_now = -1;
  m->rate = 0;
}

static inline void qm_open(QuickMenu *m) {
  m->open = true;
  m->confirm_quit = false;
  m->wait_release = false;
  m->selected = QM_RESUME;
  m->touch_row = -3; /* the fingers or buttons that opened it are not a tap */
}

static inline void qm_close(QuickMenu *m) {
  m->open = false;
  m->confirm_quit = false;
  m->wait_release = true;
  m->touch_row = -1;
}

/** Run @item: the action, closing the menu when the item leaves it. */
static inline QmAction qm_activate(QuickMenu *m, int item) {
  if (item != QM_QUIT)
    m->confirm_quit = false;
  if (item >= QM_RATE && item < QM_RATE + QM_RATES_MAX) {
    m->rate = item - QM_RATE;
    qm_close(m);
    return QM_ACT_BITRATE;
  }
  switch (item) {
    case QM_STATS:
      return QM_ACT_TOGGLE_STATS;
    case QM_DISPLAY:
      return QM_ACT_CYCLE_DISPLAY;
    case QM_LOSS_REPORTS:
      return QM_ACT_CYCLE_LOSS_REPORTS;
    case QM_RELAUNCH:
      return QM_ACT_TOGGLE_RELAUNCH;
    case QM_LATE_WAIT:
      return QM_ACT_TOGGLE_LATE_WAIT;
    case QM_LATE_DRAW:
      return QM_ACT_CYCLE_LATE_DRAW;
    case QM_SKIP_REPEATS:
      return QM_ACT_TOGGLE_SKIP;
    case QM_BITRATE:
      if (m->rates <= 0)
        return QM_ACT_NONE;
      m->selected = QM_RATE + (m->rate_now >= 0 && m->rate_now < m->rates ? m->rate_now : 0);
      return QM_ACT_PAGE;
    case QM_RATE_BACK:
      m->selected = QM_BITRATE;
      return QM_ACT_PAGE;
    case QM_TESTS:
      m->selected = QM_FIRST_TEST;
      return QM_ACT_PAGE;
    case QM_BACK:
      m->selected = QM_TESTS;
      return QM_ACT_PAGE;
    case QM_PS_BUTTON:
      qm_close(m);
      return QM_ACT_PS_BUTTON;
    case QM_TOUCHPAD:
      qm_close(m);
      return QM_ACT_TOUCHPAD;
    case QM_MARK:
      qm_close(m);
      return QM_ACT_MARK;
    case QM_RESTORE:
      qm_close(m);
      return QM_ACT_RESTORE;
    case QM_MEASURE:
      qm_close(m); /* the test needs the game: the player presses in a PS5 menu */
      return QM_ACT_MEASURE_DELAY;
    case QM_QUIT:
      if (!m->confirm_quit) {
        m->confirm_quit = true;
        return QM_ACT_NONE;
      }
      qm_close(m);
      return QM_ACT_QUIT;
    default:
      qm_close(m);
      return QM_ACT_CLOSE;
  }
}

/** The item @step rows from @item on its page, wrapping around; from a row of two, or to it, the
 * left one. @rates bitrates are offered. */
static inline int qm_neighbour(int item, int step, int rates) {
  const int page = qm_page_of(item);
  if (page == 2) { /* the bitrates offered, then Back */
    const int at = item == QM_RATE_BACK ? rates : item - QM_RATE;
    const int next = (at + rates + 1 + step) % (rates + 1);
    return next == rates ? QM_RATE_BACK : QM_RATE + next;
  }
  const int first = page ? QM_FIRST_TEST : QM_RESUME;
  const int last = page ? QM_BACK : QM_QUIT;
  const int rows = qm_row_of(last) + 1;
  const int row = (qm_row_of(item) + rows + step) % rows;
  for (int i = first; i <= last; i++)
    if (qm_row_of(i) == row)
      return i;
  return item;
}

/** One sample of the buttons. L + R + Start (on its press) opens or closes the menu. */
static inline QmAction qm_buttons(QuickMenu *m, uint32_t buttons, const QmButtons *b) {
  uint32_t pressed = buttons & ~m->prev;
  m->prev = buttons;
  bool combo = (buttons & b->l) && (buttons & b->r) && (buttons & b->start);
  bool combo_press = combo && !m->combo_held;
  m->combo_held = combo;
  if (combo_press) {
    if (m->open) {
      qm_close(m);
      return QM_ACT_CLOSE;
    }
    qm_open(m);
    return QM_ACT_OPEN;
  }
  if (!m->open || combo || !pressed)
    return QM_ACT_NONE;
  if (pressed & b->up) {
    m->selected = qm_neighbour(m->selected, -1, m->rates);
    m->confirm_quit = false;
    return QM_ACT_NONE;
  }
  if (pressed & b->down) {
    m->selected = qm_neighbour(m->selected, 1, m->rates);
    m->confirm_quit = false;
    return QM_ACT_NONE;
  }
  if ((pressed & b->right) && m->selected == QM_PS_BUTTON) {
    m->selected = QM_TOUCHPAD;
    return QM_ACT_NONE;
  }
  if ((pressed & b->left) && m->selected == QM_TOUCHPAD) {
    m->selected = QM_PS_BUTTON;
    return QM_ACT_NONE;
  }
  if (pressed & b->cancel) {
    if (qm_page_of(m->selected) != 0)
      return qm_activate(m, qm_page_of(m->selected) == 1 ? QM_BACK : QM_RATE_BACK);
    qm_close(m);
    return QM_ACT_CLOSE;
  }
  if (pressed & b->confirm)
    return qm_activate(m, m->selected);
  return QM_ACT_NONE;
}

/**
 * One sample of the front screen: @fingers touching, the first at (@x, @y) in screen pixels.
 * Three fingers open the menu. While open, a finger that goes down on an item selects it and its
 * lift runs it; a finger that goes down outside the panel closes the menu on its lift.
 */
static inline QmAction qm_touch(QuickMenu *m, int fingers, int x, int y) {
  int prev = m->prev_fingers;
  m->prev_fingers = fingers;
  if (!m->open) {
    if (fingers >= 3 && prev < 3) {
      qm_open(m);
      return QM_ACT_OPEN;
    }
    return QM_ACT_NONE;
  }
  if (m->touch_row == -3) {
    if (fingers == 0)
      m->touch_row = -1; /* everything lifted: taps count from now */
    return QM_ACT_NONE;
  }
  if (fingers > 0 && prev == 0) {
    m->touch_row = qm_item_at(qm_page_of(m->selected), m->rates, x, y);
    if (m->touch_row >= 0) {
      if (m->touch_row != m->selected)
        m->confirm_quit = false;
      m->selected = m->touch_row;
    }
    return QM_ACT_NONE;
  }
  if (fingers == 0 && prev > 0) {
    int row = m->touch_row;
    m->touch_row = -1;
    if (row >= 0)
      return qm_activate(m, row);
    if (row == -2) {
      qm_close(m);
      return QM_ACT_CLOSE;
    }
  }
  return QM_ACT_NONE;
}

/** True while the game must receive nothing: the menu is open, or it closed and a button or a
 * finger is still down. */
static inline bool qm_blocks(QuickMenu *m, uint32_t buttons, int fingers) {
  if (m->open)
    return true;
  if (m->wait_release) {
    if (buttons != 0 || fingers > 0)
      return true;
    m->wait_release = false;
  }
  return false;
}

#endif /* VITAPLAY_QUICK_MENU_H */
