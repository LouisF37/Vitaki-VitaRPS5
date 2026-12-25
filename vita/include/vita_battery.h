// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

#include <stdbool.h>
#include <stddef.h>

/** The Vita's battery (VitaPlay 0.1.30), read every 10 s at most. UI thread. */
typedef struct vita_battery_t {
  int percent;      /* -1 not known */
  int minutes_left; /* -1 while it charges, or not known */
  bool charging;
} VitaBattery;

VitaBattery vita_battery_read(void);

/** vita_battery_duration() - "35 min", "3 h 10"; "" for a negative number. */
void vita_battery_duration(int minutes, char *out, size_t out_size);
