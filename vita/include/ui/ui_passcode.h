/**
 * @file ui_passcode.h
 * @brief VitaPlay 0.1.30: the passcode of a protected PS5 profile (mock-up 07)
 *
 * The PS5 asks for the four digits when a session starts (CHIAKI_EVENT_LOGIN_PIN_REQUEST, handed
 * over by the session thread in context.stream.passcode_wanted). The card asks the player, with the
 * number pad or with the directional buttons, and sends them. They are never written to the memory
 * card nor to the log; they stay in memory until the player is back on Home, so that a relaunch or
 * a recovery during the game does not ask again. UI thread only.
 */
#pragma once

#include <stdbool.h>

/** ui_passcode_tick() - Once per frame, before the screens: opens the card when the PS5 asks,
 * answers by itself when the digits of this game are known, closes it when the session ended. */
void ui_passcode_tick(void);

bool ui_passcode_is_open(void);

/** ui_passcode_frame() - Draw the card over the screen and read its input. True when the player
 * gave up: the caller ends the connection. */
bool ui_passcode_frame(void);

/** ui_passcode_forget() - Erase the digits (Home). */
void ui_passcode_forget(void);
