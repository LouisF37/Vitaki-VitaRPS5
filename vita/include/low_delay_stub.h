#pragma once

#include <psp2/types.h>

/** sceAvcdecSetLowDelayModeNongameapp: how the hardware decoder hands its pictures out. 6, the
 * value of Sony's own Remote Play; 0 puts it back. Only accepted after sceVideodecSetConfig*(2) and
 * while no decoder exists (docs/design/streaming.md 19.4). */
extern int vitaplay_avcdec_set_low_delay(SceUInt32 codec, SceUInt32 mode);
