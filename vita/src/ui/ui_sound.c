/**
 * @file ui_sound.c
 * @brief VitaPlay navigation sounds: the player thread (see ui_sound.h)
 */

#include "ui/ui_sound.h"

#include <stdbool.h>
#include <psp2/audioout.h>
#include <psp2/kernel/threadmgr.h>

#include "context.h"

#define SOUND_THREAD_PRIORITY 190 /* low: a menu sound may wait, nothing else should */
#define SOUND_THREAD_STACK (16 * 1024)

static SceUID s_thread = -1;
static SceUID s_sema = -1;
static int s_port = -1;
static volatile int s_pending = -1;
static bool s_failed = false;
static int16_t s_buf[UI_SOUND_MAX_SAMPLES];

static int sound_thread(SceSize args, void *argp) {
  (void)args;
  (void)argp;
  for (;;) {
    if (sceKernelWaitSema(s_sema, 1, NULL) < 0)
      return 0;
    const int sound = s_pending;
    s_pending = -1;
    if (sound < 0 || sound >= UI_SOUND_COUNT)
      continue;
    if (s_port < 0) {
      s_port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, UI_SOUND_GRAIN, UI_SOUND_RATE,
                                   SCE_AUDIO_OUT_MODE_MONO);
      if (s_port < 0) {
        LOGE("UI/SOUND audio port failed 0x%08x, navigation sounds off for this run",
             (unsigned)s_port);
        s_failed = true;
        return 0;
      }
    }
    const int n = ui_sound_synth((UiSound)sound, s_buf);
    for (int i = 0; i + UI_SOUND_GRAIN <= n; i += UI_SOUND_GRAIN)
      sceAudioOutOutput(s_port, &s_buf[i]);
    sceAudioOutOutput(s_port, NULL); /* wait for the last grain to play */
  }
}

static bool start(void) {
  if (s_thread >= 0)
    return true;
  if (s_failed)
    return false;
  s_sema = sceKernelCreateSema("VitaUiSoundSema", 0, 0, 4, NULL);
  s_thread = sceKernelCreateThread("VitaUiSound", sound_thread, SOUND_THREAD_PRIORITY,
                                   SOUND_THREAD_STACK, 0, 0, NULL);
  if (s_sema < 0 || s_thread < 0 || sceKernelStartThread(s_thread, 0, NULL) < 0) {
    LOGE("UI/SOUND thread failed (sema 0x%08x, thread 0x%08x), navigation sounds off",
         (unsigned)s_sema, (unsigned)s_thread);
    s_failed = true;
    return false;
  }
  return true;
}

void ui_sound_play(UiSound sound) {
  if (!context.config.ui_sounds || context.stream.is_streaming)
    return;
  if (!start())
    return;
  s_pending = (int)sound; /* the newest wins: a burst of moves plays once */
  sceKernelSignalSema(s_sema, 1);
}
