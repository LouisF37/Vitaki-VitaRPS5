// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* The LiveArea's "Connect to my console" (see launch_request.h). */

#include "launch_request.h"

#include <stdint.h>
#include <string.h>

#include <psp2/apputil.h>
#include <psp2/kernel/processmgr.h>

#include "context.h"

#define ASK_EVERY_US (1000 * 1000ULL)
/* The event a LiveArea target sends, and the room its text can take. */
#define EVENT_LIVEAREA 0x05
#define EVENT_TEXT_MAX 2048

void launch_request_discard(void) {
  SceAppUtilAppEventParam event;
  memset(&event, 0, sizeof(event));
  sceAppUtilReceiveAppEvent(&event);
}

bool launch_request_connect(void) {
  static uint64_t asked_us = 0;
  const uint64_t now = sceKernelGetProcessTimeWide();
  if (asked_us != 0 && now - asked_us < ASK_EVERY_US)
    return false;
  asked_us = now;
  SceAppUtilAppEventParam event;
  memset(&event, 0, sizeof(event));
  if (sceAppUtilReceiveAppEvent(&event) < 0 || event.type != EVENT_LIVEAREA)
    return false;
  static char text[EVENT_TEXT_MAX];
  memset(text, 0, sizeof(text));
  if (sceAppUtilAppEventParseLiveArea(&event, text) < 0)
    return false;
  text[sizeof(text) - 1] = '\0';
  const bool connect = strstr(text, "connect") != NULL;
  LOGD("LAUNCH/LIVEAREA connect=%d", connect);
  return connect;
}
