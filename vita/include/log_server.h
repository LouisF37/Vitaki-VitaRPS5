// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/*
 * Sends the session logs to a phone's browser over the local network (VitaPlay 0.1.29), so that a
 * player needs neither FTP nor a computer. A small HTTP server on a thread of its own, running only
 * while Settings shows its page, serving nothing but the session logs, and only to a request that
 * carries the code shown on the screen (log_page.h).
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

#define LOG_SERVER_PORT 8080
#define LOG_SERVER_URL_MAX 64

typedef enum log_server_state_t {
  LOG_SERVER_OFF = 0,
  LOG_SERVER_NO_WIFI,  ///< the Vita is on no network
  LOG_SERVER_FAILED,   ///< the port could not be opened
  LOG_SERVER_OPEN,
} LogServerState;

/** log_server_start() - Open the server; its state tells how it went. UI thread. */
LogServerState log_server_start(void);

/** log_server_stop() - Close it. Returns at once: the thread ends within a fifth of a second, and
 * the next start waits for it. */
void log_server_stop(void);

LogServerState log_server_state(void);

/** log_server_url() - "http://192.168.1.24:8080/k7f3mp" while it is open, else "". */
const char *log_server_url(void);

/** log_server_sent() - How many logs were sent since it opened. */
int log_server_sent(void);
