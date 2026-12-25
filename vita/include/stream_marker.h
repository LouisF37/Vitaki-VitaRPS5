/**
 * @file stream_marker.h
 * @brief A small file that exists while a game runs (VitaPlay 0.1.31)
 *
 * Found at launch, it says that the app did not come back from the last game: it crashed, or it was
 * closed from the Vita's home screen. Home then offers to put the options on trial back
 * (ui_home_notice.c), so that one that stops the app cannot stop it at each game.
 */
#pragma once

#include <stdbool.h>

/** stream_marker_read() - At launch: remember whether the file was there, and remove it. */
void stream_marker_read(void);

/** stream_marker_last_game_stopped() - What stream_marker_read() found. */
bool stream_marker_last_game_stopped(void);

/** stream_marker_set() - A connection starts. Any thread. */
void stream_marker_set(void);

/** stream_marker_clear() - Back in the menus. Costs nothing when there is no file. */
void stream_marker_clear(void);
