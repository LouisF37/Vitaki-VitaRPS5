// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/*
 * Looks on GitHub for a newer VitaPlay and downloads its VPK (VitaPlay 0.1.30). One job at a time,
 * on a thread below the UI's priority; the UI thread starts it, reads its state and never waits.
 * VitaPlay cannot install itself: the file goes to VitaShell's own download folder, and the player
 * opens it there.
 */
#pragma once

#include <stdbool.h>

#include "update_info.h"

typedef enum update_state_t {
  UPDATE_IDLE = 0,
  UPDATE_CHECKING,
  UPDATE_NONE,         ///< this version is the newest
  UPDATE_READY,        ///< a newer one is there: update_check_info()
  UPDATE_DOWNLOADING,  ///< update_check_percent()
  UPDATE_DOWNLOADED,   ///< the file is in update_check_folder()
  UPDATE_FAILED,       ///< update_check_error()
} UpdateState;

/** The player's own folder, used when there is one; VitaShell's otherwise. */
#define UPDATE_FOLDER_PLAYER "ux0:downloads"
#define UPDATE_FOLDER_VITASHELL "ux0:download"

/** update_check_begin() - Ask GitHub. False when a job already runs. */
bool update_check_begin(void);

/** update_check_download() - Download what update_check_info() describes. */
bool update_check_download(void);

/** update_check_cancel() - Give up the job under way: a connection to a console comes first. Does
 * not wait. */
void update_check_cancel(void);

UpdateState update_check_state(void);

/** update_check_info() - The newest version found; NULL before UPDATE_READY. */
const UpdateInfo *update_check_info(void);

int update_check_percent(void);

/** update_check_folder() - Where the last download went. Only the new file is added there: nothing
 * else in the folder is read, replaced or deleted. */
const char *update_check_folder(void);

/** update_check_error() - Why the last job failed, a sentence for the player. */
const char *update_check_error(void);
