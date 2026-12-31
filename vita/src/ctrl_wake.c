#include "ctrl_wake.h"

#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#include "context.h"
#include "host_input.h"
#include "thread_watch.h"

#define CTRL_WAKE_STACK 0x2000
#define CTRL_WAKE_RETRY_US 5000

static SceUID thread_id = -1;
static SceUID sema = -1;
static volatile bool should_exit = false;
static bool refused = false; /* it could not start: not asked again until the option changes */
static uint32_t wakes = 0;   /* input thread */

static int ctrl_wake_thread(SceSize args, void *argp) {
  (void)args;
  (void)argp;
  while (!should_exit) {
    SceCtrlData data;
    /* Returns with the next reading, 17 ms at most. The Ext variant: the system keeps one read
     * position for each variant, and ui.c waits on the plain one in Current and in the menus. Two
     * readers of the same one take each other's readings, and the screen loop skips its pass when
     * it gets none (until 0.1.32). */
    if (sceCtrlReadBufferPositiveExt(0, &data, 1) < 0)
      sceKernelDelayThread(CTRL_WAKE_RETRY_US);
    else
      sceKernelSignalSema(sema, 1); /* fails when the last one was not taken yet: fine */
  }
  return 0;
}

static void ctrl_wake_stop(void) {
  if (thread_id >= 0) {
    should_exit = true;
    sceKernelWaitThreadEnd(thread_id, NULL, NULL);
    sceKernelDeleteThread(thread_id);
    LOGD("INPUT/WAKE stopped, %u readings awaited", wakes);
  }
  if (sema >= 0)
    sceKernelDeleteSema(sema);
  thread_id = sema = -1;
}

static bool ctrl_wake_start(void) {
  should_exit = false;
  wakes = 0;
  sema = sceKernelCreateSema("VitaPlayCtrl", 0, 0, 1, NULL);
  if (sema >= 0)
    thread_id = sceKernelCreateThread("VitaPlayCtrl", ctrl_wake_thread, VITA_INPUT_THREAD_PRIORITY,
                                      CTRL_WAKE_STACK, 0, 0, NULL);
  if (thread_id >= 0) {
    const int r = sceKernelStartThread(thread_id, 0, NULL);
    if (r >= 0) {
      thread_watch_add(thread_id, "VitaPlayCtrl");
      return true;
    }
    sceKernelDeleteThread(thread_id);
    thread_id = r;
  }
  LOGE("INPUT/WAKE could not start: 0x%08x", (unsigned)(sema < 0 ? sema : thread_id));
  if (sema >= 0)
    sceKernelDeleteSema(sema);
  thread_id = sema = -1;
  return false;
}

void ctrl_wake_use(bool on) {
  if (!on) {
    refused = false;
    if (thread_id >= 0)
      ctrl_wake_stop();
  } else if (thread_id < 0 && !refused) {
    refused = !ctrl_wake_start();
  }
}

bool ctrl_wake_on(void) {
  return thread_id >= 0;
}

bool ctrl_wake_sleep(uint32_t us) {
  if (thread_id < 0) {
    sceKernelDelayThread(us);
    return false;
  }
  SceUInt timeout = us;
  if (sceKernelWaitSema(sema, 1, &timeout) < 0)
    return false;
  wakes++;
  return true;
}
