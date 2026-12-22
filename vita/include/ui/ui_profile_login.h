/**
 * @file ui_profile_login.h
 * @brief The PlayStation Network phone sign-in (Settings > Account, mock-up 4)
 *
 * While a PSN phone sign-in runs, the Account tab's card shows the code to scan and three steps.
 * The PlayStation Network row pastes the address (Cross or a tap opens the system keyboard), and
 * Square cancels the sign-in; ui_settings handles both. The sign-in itself (psn_auth) is unchanged.
 *
 * Frame order: ui_profile_login_poll() and ui_profile_login_update() first; while
 * ui_profile_login_busy() the page ignores input; ui_profile_login_draw_card() draws the card.
 */

#pragma once

#include <stdbool.h>

#include "ui/ui_component.h"

/** True while the system keyboard is open for the address. */
bool ui_profile_login_busy(void);

/** Read the keyboard's result once it is closed and hand the address to psn_auth. */
void ui_profile_login_poll(void);

/** Follow the sign-in: rebuild the code when its address changes, forget an old refusal. */
void ui_profile_login_update(void);

/** Open the system keyboard for the address of the page the phone landed on. */
void ui_profile_login_paste(void);

/**
 * ui_profile_login_draw_card() - Draw the code and the steps inside the card @c, whose text column
 * runs from @x to @right. The caller drew the card and its title.
 */
void ui_profile_login_draw_card(UiRect c, int x, int right);
