/**
 * @file quick_menu.h
 * @brief VitaPlay beta 1: the in-stream menu's state machine (pure, host-tested)
 *
 * Kept free of drawing and of Vita calls so it is tested on a PC (test/quick_menu_tests.c), as
 * VitaMoon's quickmenu_logic.h. The input thread (host_input.c) owns the state and carries out
 * the actions; the UI thread draws the copy it publishes (video_overlay.c).
 *
 * Open and close: L + R + Start, or three fingers on the front screen. While open: up and down
 * move, Confirm runs the row, Cancel closes; a tap on a row runs it, a tap outside the panel
 * closes. Quit asks for a second press. The game receives nothing while the menu is open, nor
 * until every button and finger is released after it closes.
 */

#ifndef VITAPLAY_QUICK_MENU_H
#define VITAPLAY_QUICK_MENU_H

#include <stdbool.h>
#include <stdint.h>

/** The rows, top to bottom. Beta 2: the five test switches join the menu so an A-B-A test runs
 * in one stream; Spaced decoder calls stays in Settings only. */
enum {
  QM_RESUME,
  QM_STATS,
  QM_DISPLAY,
  QM_HEARTBEAT,
  QM_FAST_IDR,
  QM_CATCHUP,
  QM_FAST_INPUT,
  QM_ZERO_LOSS,
  QM_RELAUNCH,
  QM_MEASURE, /* VitaPlay: start or stop the "Measure delay" test (press_measure.h) */
  QM_QUIT,
  QM_COUNT
};

/** What an input asks for. */
typedef enum {
  QM_ACT_NONE,
  QM_ACT_OPEN,               ///< the menu just opened
  QM_ACT_CLOSE,              ///< back to the game
  QM_ACT_TOGGLE_STATS,       ///< statistics on screen on or off (the menu stays)
  QM_ACT_CYCLE_DISPLAY,      ///< next display mode (the menu stays)
  QM_ACT_TOGGLE_HEARTBEAT,   ///< heartbeat reply on or off (the menu stays)
  QM_ACT_TOGGLE_FAST_IDR,    ///< fast key-frame request on or off (the menu stays)
  QM_ACT_TOGGLE_CATCHUP,     ///< Smooth catch-up on or off (the menu stays)
  QM_ACT_TOGGLE_FAST_INPUT,  ///< faster input on or off (the menu stays)
  QM_ACT_TOGGLE_ZERO_LOSS,   ///< zero-loss diagnostic on or off (the menu stays)
  QM_ACT_TOGGLE_RELAUNCH,    ///< auto relaunch on or off (the menu stays)
  QM_ACT_MEASURE_DELAY,      ///< start or stop the delay test (the menu closes)
  QM_ACT_QUIT,               ///< quit the stream (second press on Quit)
} QmAction;

/** The button bits to read, so the logic needs no SDK header (host_input.c passes SCE_CTRL_*). */
typedef struct {
  uint32_t up, down, confirm, cancel, l, r, start;
} QmButtons;

typedef struct {
  bool open;
  bool confirm_quit;  ///< Quit pressed once: the next press quits
  bool wait_release;  ///< closed: the game gets nothing until all is released
  int selected;
  uint32_t prev;     ///< buttons of the previous sample, for presses
  bool combo_held;   ///< L + R + Start held at the previous sample
  int prev_fingers;  ///< front-screen fingers at the previous sample
  int touch_row;     ///< row the finger went down on; -1 none, -2 outside, -3 wait for lift
} QuickMenu;

/* Layout on the 960 x 544 screen, shared by the drawing and the touch test. Beta 2: the panel
 * sits on the left as in the design mock-ups, ten rows tall. */
/* VitaPlay redesign: a near-black panel on the left, 16 px from the edges, as the mock-up. */
#define QM_X 16
#define QM_Y 16
#define QM_W 352
#define QM_HEAD 84
#define QM_ROW_H 36
#define QM_FOOT 32
#define QM_H (QM_HEAD + QM_COUNT * QM_ROW_H + QM_FOOT)

/** Row under (x, y) in screen pixels: the row index, -1 inside the panel but on no row, -2 outside.
 */
static inline int qm_row_at(int x, int y) {
  if (x < QM_X || x >= QM_X + QM_W || y < QM_Y || y >= QM_Y + QM_H)
    return -2;
  int ry = y - QM_Y - QM_HEAD;
  if (ry < 0 || ry >= QM_COUNT * QM_ROW_H)
    return -1;
  return ry / QM_ROW_H;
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

/** Run @row: the action, closing the menu when the row leaves it. */
static inline QmAction qm_activate(QuickMenu *m, int row) {
  if (row != QM_QUIT)
    m->confirm_quit = false;
  switch (row) {
    case QM_STATS:
      return QM_ACT_TOGGLE_STATS;
    case QM_DISPLAY:
      return QM_ACT_CYCLE_DISPLAY;
    case QM_HEARTBEAT:
      return QM_ACT_TOGGLE_HEARTBEAT;
    case QM_FAST_IDR:
      return QM_ACT_TOGGLE_FAST_IDR;
    case QM_CATCHUP:
      return QM_ACT_TOGGLE_CATCHUP;
    case QM_FAST_INPUT:
      return QM_ACT_TOGGLE_FAST_INPUT;
    case QM_ZERO_LOSS:
      return QM_ACT_TOGGLE_ZERO_LOSS;
    case QM_RELAUNCH:
      return QM_ACT_TOGGLE_RELAUNCH;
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
    m->selected = (m->selected + QM_COUNT - 1) % QM_COUNT;
    m->confirm_quit = false;
    return QM_ACT_NONE;
  }
  if (pressed & b->down) {
    m->selected = (m->selected + 1) % QM_COUNT;
    m->confirm_quit = false;
    return QM_ACT_NONE;
  }
  if (pressed & b->cancel) {
    qm_close(m);
    return QM_ACT_CLOSE;
  }
  if (pressed & b->confirm)
    return qm_activate(m, m->selected);
  return QM_ACT_NONE;
}

/**
 * One sample of the front screen: @fingers touching, the first at (@x, @y) in screen pixels.
 * Three fingers open the menu. While open, a finger that goes down on a row selects it and its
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
    m->touch_row = qm_row_at(x, y);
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
