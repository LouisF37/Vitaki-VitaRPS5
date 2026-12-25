// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* What the Vita's own settings say about its radio (see vita_radio.h). */

#include "vita_radio.h"

#include <stddef.h>
#include <stdint.h>

#include <psp2/kernel/processmgr.h>
#include <psp2/registrymgr.h>

#define READ_EVERY_US (5 * 1000 * 1000ULL)

static int read_flag(const char *path, const char *key) {
  int value = -1;
  if (sceRegMgrGetKeyInt(path, key, &value) < 0 || value < 0)
    return -1;
  return value != 0;
}

VitaRadio vita_radio_read(void) {
  static VitaRadio radio = {-1, -1};
  static uint64_t read_us = 0;
  const uint64_t now = sceKernelGetProcessTimeWide();
  if (read_us == 0 || now - read_us >= READ_EVERY_US) {
    read_us = now;
    radio.wifi_power_save = read_flag("/CONFIG/NET", "wifi_power_save");
    radio.bluetooth = read_flag("/CONFIG/BT", "bt_enable");
  }
  return radio;
}

const char *vita_radio_notice(void) {
  const VitaRadio radio = vita_radio_read();
  if (radio.wifi_power_save == 1)
    return "Wi-Fi power saving is on: turn it off in the Vita's settings";
  if (radio.bluetooth == 1)
    return "Bluetooth is on: it disturbs the Wi-Fi";
  return NULL;
}
