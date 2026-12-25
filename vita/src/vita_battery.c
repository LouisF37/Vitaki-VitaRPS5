// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* The Vita's battery (see vita_battery.h). */

#include "vita_battery.h"

#include <stdint.h>
#include <stdio.h>

#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>

#define READ_EVERY_US (10 * 1000 * 1000ULL)
/* More than a Vita lasts: the system's estimate has not settled yet. */
#define MINUTES_MAX (12 * 60)

VitaBattery vita_battery_read(void) {
  static VitaBattery battery = {-1, -1, false};
  static uint64_t read_us = 0;
  const uint64_t now = sceKernelGetProcessTimeWide();
  if (read_us != 0 && now - read_us < READ_EVERY_US)
    return battery;
  read_us = now;
  const int percent = scePowerGetBatteryLifePercent();
  battery.percent = percent >= 0 && percent <= 100 ? percent : -1;
  battery.charging = scePowerIsBatteryCharging() == SCE_TRUE;
  const int minutes = battery.charging ? -1 : scePowerGetBatteryLifeTime();
  battery.minutes_left = minutes > 0 && minutes <= MINUTES_MAX ? minutes : -1;
  return battery;
}

void vita_battery_duration(int minutes, char *out, size_t out_size) {
  if (minutes < 0)
    snprintf(out, out_size, "%s", "");
  else if (minutes < 60)
    snprintf(out, out_size, "%d min", minutes);
  else
    snprintf(out, out_size, "%d h %02d", minutes / 60, minutes % 60);
}
