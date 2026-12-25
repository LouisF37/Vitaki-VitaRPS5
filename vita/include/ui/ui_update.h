/**
 * @file ui_update.h
 * @brief VitaPlay 0.1.30: a newer version is announced, then downloaded (mock-up 13)
 *
 * Home looks once a day, a few seconds after it opens and only while nothing else runs
 * (ui_update_tick). A newer version opens one popup, once; after it, a chip beside Home's title and
 * the row Check for updates keep saying it. The popup downloads the VPK (update_check.h) and says
 * how to install it. UI thread only.
 */
#pragma once

#include <stdbool.h>

#include "ui/ui_component.h"
#include "ui/ui_hint_row.h"

/** ui_update_tick() - Once per frame on Home. @idle: Consoles is shown, nothing is open and no
 * connection is under way; without it a look at launch waits, and one under way is given up. */
void ui_update_tick(bool idle);

/** ui_update_check_now() - The row Check for updates: look now, and answer whatever it finds. */
void ui_update_check_now(void);

/** ui_update_state_text() - The row's value: this version, or what is under way. */
const char *ui_update_state_text(void);

/** ui_update_notice() - Home's chip: "VitaPlay 0.1.31 is ready", or NULL. */
const char *ui_update_notice(void);

bool ui_update_popup_open(void);
void ui_update_input(const UiInput *in);
void ui_update_draw(void);
int ui_update_hints(UiHintItem out[UI_HINT_MAX_ITEMS]);
