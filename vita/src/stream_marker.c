// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "stream_marker.h"

#include <psp2/io/fcntl.h>

#include "app_paths.h"
#include "context.h"

static bool s_found = false;
static volatile bool s_present = false;

void stream_marker_read(void) {
  const SceUID fd = sceIoOpen(VITAPLAY_STREAM_MARKER, SCE_O_RDONLY, 0);
  s_found = fd >= 0;
  if (!s_found)
    return;
  sceIoClose(fd);
  sceIoRemove(VITAPLAY_STREAM_MARKER);
}

bool stream_marker_last_game_stopped(void) {
  return s_found;
}

void stream_marker_set(void) {
  if (s_present)
    return;
  const SceUID fd =
      sceIoOpen(VITAPLAY_STREAM_MARKER, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);
  if (fd < 0) {
    LOGW("The marker of a game under way was not written: 0x%08x", (unsigned)fd);
    return;
  }
  sceIoClose(fd);
  s_present = true;
}

void stream_marker_clear(void) {
  if (!s_present)
    return;
  s_present = false;
  sceIoRemove(VITAPLAY_STREAM_MARKER);
}
