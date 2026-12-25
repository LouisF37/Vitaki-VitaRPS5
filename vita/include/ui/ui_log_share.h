/**
 * @file ui_log_share.h
 * @brief VitaPlay 0.1.29: Settings, Advanced, Send logs to a phone (mock-up 12)
 *
 * The card at the right of the list shows a QR code and three lines: the phone's browser opens the
 * list of the logs and saves the one that is touched. The server (log_server.h) runs only while the
 * card is shown. UI thread only.
 */
#pragma once

#include <stdbool.h>

#include "ui/ui_component.h"

/** ui_log_share_open() - Start the server and show the card. An action row's run. */
void ui_log_share_open(void);

/** ui_log_share_close() - Stop the server and hide the card. Safe when it is closed. */
void ui_log_share_close(void);

bool ui_log_share_is_open(void);

/** ui_log_share_draw() - The card's content in @card, whose background is already drawn. */
void ui_log_share_draw(UiRect card);
