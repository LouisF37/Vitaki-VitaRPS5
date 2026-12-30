/* Host preview: the Vita SDK calls the UI makes, with a clock and input the harness drives. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <psp2/rtc.h>
#include <psp2/net/netctl.h>
#include <psp2/kernel/processmgr.h>

int shim_wifi_percent = 86;
uint64_t shim_now_us = 1000000ull;
uint64_t shim_tick_us = 1; /* clock step per read; the harness raises it while the splash runs */
uint32_t shim_buttons = 0;
int shim_touch_n = 0;
int shim_touch_x = 0, shim_touch_y = 0; /* screen pixels */

SceUInt64 sceKernelGetProcessTimeWide(void) {
  shim_now_us += shim_tick_us; /* every read moves the clock a little, so time-waits end */
  return shim_now_us;
}
SceUInt32 sceKernelGetProcessTimeLow(void) {
  return (SceUInt32)sceKernelGetProcessTimeWide();
}
int sceKernelGetProcessTime(SceKernelSysClock *c) {
  if (c)
    *(uint64_t *)c = sceKernelGetProcessTimeWide();
  return 0;
}

int sceCtrlPeekBufferPositive(int port, SceCtrlData *d, int n) {
  (void)port;
  (void)n;
  memset(d, 0, sizeof(*d));
  d->buttons = shim_buttons;
  d->lx = d->ly = d->rx = d->ry = 128;
  return 1;
}
int sceCtrlReadBufferPositive(int port, SceCtrlData *d, int n) {
  return sceCtrlPeekBufferPositive(port, d, n);
}
int sceCtrlPeekBufferPositiveExt2(int port, SceCtrlData *d, int n) {
  return sceCtrlPeekBufferPositive(port, d, n);
}

int sceTouchPeek(SceUInt32 port, SceTouchData *d, SceUInt32 n) {
  (void)n;
  memset(d, 0, sizeof(*d));
  if (port == SCE_TOUCH_PORT_FRONT && shim_touch_n > 0) {
    d->reportNum = 1;
    d->report[0].x = (uint16_t)(shim_touch_x * 2);
    d->report[0].y = (uint16_t)(shim_touch_y * 2);
    d->report[0].id = 1;
  }
  return 1;
}
int sceTouchRead(SceUInt32 port, SceTouchData *d, SceUInt32 n) {
  return sceTouchPeek(port, d, n);
}

int sceRtcGetCurrentClockLocalTime(SceDateTime *t) {
  memset(t, 0, sizeof(*t));
  t->year = 2026;
  t->month = 6;
  t->day = 22;
  t->hour = 14;
  t->minute = 30;
  return 0;
}
int sceRtcGetCurrentClock(SceDateTime *t, int tz) {
  (void)tz;
  return sceRtcGetCurrentClockLocalTime(t);
}

int sceNetCtlInetGetInfo(int code, SceNetCtlInfo *info) {
  memset(info, 0, sizeof(*info));
  if (code == SCE_NETCTL_INFO_GET_RSSI_PERCENTAGE)
    info->rssi_percentage = (unsigned)shim_wifi_percent;
  if (code == SCE_NETCTL_INFO_GET_CHANNEL)
    info->channel = 6;
  if (code == SCE_NETCTL_INFO_GET_SSID)
    snprintf((char *)info->ssid, 33, "Hotel");
  if (code == SCE_NETCTL_INFO_GET_IP_ADDRESS)
    snprintf(info->ip_address, 16, "192.168.1.27");
  return 0;
}
int sceNetCtlInetGetState(int *state) {
  *state = 3;
  return 0;
}
int scePowerGetBatteryLifePercent(void) {
  return 86;
}
int scePowerIsBatteryCharging(void) {
  return 0;
}

int sceClibSnprintf(char *b, SceSize n, const char *f, ...) {
  va_list ap;
  va_start(ap, f);
  int r = vsnprintf(b, n, f, ap);
  va_end(ap);
  return r;
}
int sceClibVsnprintf(char *b, SceSize n, const char *f, va_list ap) {
  return vsnprintf(b, n, f, ap);
}
int sceClibPrintf(const char *f, ...) {
  va_list ap;
  va_start(ap, f);
  int r = vfprintf(stderr, f, ap);
  va_end(ap);
  return r;
}
void *sceClibMemcpy(void *d, const void *s, SceSize n) {
  return memcpy(d, s, n);
}
void *sceClibMemset(void *d, int c, SceSize n) {
  return memset(d, c, n);
}
int sceClibStrcmp(const char *a, const char *b) {
  return strcmp(a, b);
}
SceSize sceClibStrnlen(const char *s, SceSize n) {
  return strnlen(s, n);
}
char *sceClibStrncpy(char *d, const char *s, SceSize n) {
  return strncpy(d, s, n);
}
SceUID sceKernelCreateThread(const char *name, SceKernelThreadEntry entry, int p, SceSize st,
                             SceUInt attr, int cpu, const SceKernelThreadOptParam *opt) {
  (void)name;
  (void)entry;
  (void)p;
  (void)st;
  (void)attr;
  (void)cpu;
  (void)opt;
  return -1;
}
int sceKernelGetThreadId(void) {
  return 1;
}
int sceDisplayGetVcount(void) {
  return (int)(shim_now_us / 16667ull);
}

/* ---- IME: types g_ime_text and closes with Enter at once ---- */
#include <psp2/ime_dialog.h>
#include <psp2/common_dialog.h>
const char *g_ime_text = NULL;
static SceWChar16 *s_ime_buf = NULL;
static int s_ime_open = 0;
int sceImeDialogInit(const SceImeDialogParam *param) {
  if (!g_ime_text)
    return -1;
  s_ime_buf = param->inputTextBuffer;
  int i = 0;
  for (; g_ime_text[i] && i < (int)param->maxTextLength; i++)
    s_ime_buf[i] = (SceWChar16)g_ime_text[i];
  s_ime_buf[i] = 0;
  s_ime_open = 1;
  return 0;
}
SceCommonDialogStatus sceImeDialogGetStatus(void) {
  return s_ime_open ? SCE_COMMON_DIALOG_STATUS_FINISHED : SCE_COMMON_DIALOG_STATUS_NONE;
}
int sceImeDialogGetResult(SceImeDialogResult *r) {
  r->button = SCE_IME_DIALOG_BUTTON_ENTER;
  return 0;
}
int sceImeDialogTerm(void) {
  s_ime_open = 0;
  return 0;
}
