// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* What the Vita's own settings say about its radio (see vita_radio.h). */

#include "vita_radio.h"

#include <stddef.h>
#include <stdint.h>

#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/registrymgr.h>

#include "logging.h"

#define READ_EVERY_US (5 * 1000 * 1000ULL)
#define WATCH_EVERY_US (10 * 1000 * 1000ULL)

static int read_flag(const char *path, const char *key) {
  int value = -1;
  if (sceRegMgrGetKeyInt(path, key, &value) < 0 || value < 0)
    return -1;
  return value != 0;
}

static VitaRadio read_registry(void) {
  return (VitaRadio){.wifi_power_save = read_flag("/CONFIG/NET", "wifi_power_save"),
                     .bluetooth = read_flag("/CONFIG/BT", "bt_enable")};
}

VitaRadio vita_radio_read(void) {
  static VitaRadio radio = {-1, -1};
  static uint64_t read_us = 0;
  const uint64_t now = sceKernelGetProcessTimeWide();
  if (read_us == 0 || now - read_us >= READ_EVERY_US) {
    read_us = now;
    radio = read_registry();
  }
  return radio;
}

void vita_radio_watch(bool streaming) {
  static bool was_streaming = false;
  static VitaRadio said = {-1, -1};
  static uint64_t read_us = 0;
  const bool began = streaming && !was_streaming;
  was_streaming = streaming;
  const uint64_t now = sceKernelGetProcessTimeWide();
  if (!streaming || (!began && now - read_us < WATCH_EVERY_US))
    return;
  read_us = now;
  const VitaRadio radio = read_registry();
  if (!began && radio.wifi_power_save == said.wifi_power_save && radio.bluetooth == said.bluetooth)
    return;
  said = radio;
  char rec[120];
  const int n =
      sceClibSnprintf(rec, sizeof(rec), "H|%ju|kind=radio|wifi_power_save=%d|bluetooth=%d\n",
                      (uintmax_t)now, radio.wifi_power_save, radio.bluetooth);
  if (n > 0)
    vita_log_record(rec, (size_t)n < sizeof(rec) ? (size_t)n : sizeof(rec) - 1);
}

const char *vita_radio_notice(void) {
  const VitaRadio radio = vita_radio_read();
  if (radio.wifi_power_save == 1)
    return "Wi-Fi power saving is on: turn it off in the Vita's settings";
  if (radio.bluetooth == 1)
    return "Bluetooth is on: it disturbs the Wi-Fi";
  return NULL;
}
