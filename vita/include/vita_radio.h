// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

#include <stdbool.h>

/** What the Vita's own settings say about its radio (VitaPlay 0.1.30): the Wi-Fi power save, which
 * holds packets back, and Bluetooth, which shares the Wi-Fi's antenna. Read from the registry every
 * 5 s at most; the keys are those VitaMoon reads. UI thread. */
typedef struct vita_radio_t {
  int wifi_power_save; /* 1 on, 0 off, -1 not known */
  int bluetooth;       /* 1 on, 0 off, -1 not known */
} VitaRadio;

VitaRadio vita_radio_read(void);

/** vita_radio_watch() - The same in the session log: when a stream begins, then at each change
 * (looked at every 10 s). The log's writer thread, so that reading the registry never holds the
 * picture. */
void vita_radio_watch(bool streaming);

/** vita_radio_notice() - What Home says about it, or NULL when there is nothing to change. */
const char *vita_radio_notice(void);
