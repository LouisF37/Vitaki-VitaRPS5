/**
 * @file vita_clocks.h
 * @brief The speed of the Vita's processor and graphics chip (VitaPlay 0.1.31)
 *
 * Until 0.1.30 the app asked for the highest speeds at launch and never looked at what it got. The
 * setting Speed chooses among three, applied at once, in the menus as in a stream, and each second
 * of the session log says the real values. With the graphics chip at 166 MHz or more while the
 * Wi-Fi is on, the system holds the screen under 77 % of its brightness; at 111 MHz it does not.
 */
#pragma once

typedef enum {
  VITA_SPEED_FULL = 0, /**< processor 444, graphics 222 MHz (as until 0.1.30) */
  VITA_SPEED_COOL,     /**< 444 and 111 */
  VITA_SPEED_LOW,      /**< 333 and 111, the system's own */
  VITA_SPEED_COUNT
} VitaSpeed;

typedef struct {
  int arm, gpu, bus, xbar; /**< MHz, as the system reports them */
} VitaClocks;

/** vita_clocks_apply() - Ask for @speed and log what the system gives. Any thread. */
void vita_clocks_apply(int speed);

/** vita_clocks_read() - The speeds now. */
VitaClocks vita_clocks_read(void);
