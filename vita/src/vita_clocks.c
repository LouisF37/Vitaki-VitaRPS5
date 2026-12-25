// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "vita_clocks.h"

#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>

#include "context.h"

static const VitaClocks WANTED[VITA_SPEED_COUNT] = {
    [VITA_SPEED_FULL] = {444, 222, 222, 166},
    [VITA_SPEED_COOL] = {444, 111, 222, 111},
    [VITA_SPEED_LOW] = {333, 111, 222, 111},
};

/* The graphics chip can refuse a speed while its crossbar is not at the matching one: both are set
 * again, a few times, until they read as asked (seen on VitaMoon 1.6.0, where the chip stayed at
 * 222 MHz after a change without a restart). */
#define GPU_TRIES 4

VitaClocks vita_clocks_read(void) {
  return (VitaClocks){scePowerGetArmClockFrequency(), scePowerGetGpuClockFrequency(),
                      scePowerGetBusClockFrequency(), scePowerGetGpuXbarClockFrequency()};
}

void vita_clocks_apply(int speed) {
  if (speed < 0 || speed >= VITA_SPEED_COUNT)
    speed = VITA_SPEED_FULL;
  const VitaClocks want = WANTED[speed];
  const int arm_ret = scePowerSetArmClockFrequency(want.arm);
  const int bus_ret = scePowerSetBusClockFrequency(want.bus);
  int xbar_ret = 0, gpu_ret = 0;
  for (int i = 0; i < GPU_TRIES; i++) {
    if (i > 0)
      sceKernelDelayThread(1000);
    xbar_ret = scePowerSetGpuXbarClockFrequency(want.xbar);
    gpu_ret = scePowerSetGpuClockFrequency(want.gpu);
    if (scePowerGetGpuClockFrequency() == want.gpu &&
        scePowerGetGpuXbarClockFrequency() == want.xbar)
      break;
  }
  const VitaClocks got = vita_clocks_read();
  if (got.arm == want.arm && got.gpu == want.gpu && got.bus == want.bus && got.xbar == want.xbar)
    LOGD("PIPE/CLOCKS speed=%d arm=%d gpu=%d bus=%d xbar=%d", speed, got.arm, got.gpu, got.bus,
         got.xbar);
  else
    LOGW(
        "PIPE/CLOCKS speed=%d refused: arm %d for %d (0x%08x), gpu %d for %d (0x%08x), bus %d for "
        "%d (0x%08x), xbar %d for %d (0x%08x)",
        speed, got.arm, want.arm, (unsigned)arm_ret, got.gpu, want.gpu, (unsigned)gpu_ret, got.bus,
        want.bus, (unsigned)bus_ret, got.xbar, want.xbar, (unsigned)xbar_ret);
}
