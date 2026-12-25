#pragma once
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <chiaki/discoveryservice.h>
#include <chiaki/log.h>

#include "config.h"
#include "discovery.h"
#include "host.h"
#include "logging.h"
#include "message_log.h"
#include "recv_probe.h"
#include "stream_state.h"
#include "ui.h"
// #include "debugnet.h"

#define LOGD(fmt, ...)                                                                    \
  do {                                                                                    \
    uint64_t timestamp = sceKernelGetProcessTimeWide();                                   \
    RecvProbeLog recv_probe_log = recv_probe_log_begin_at(timestamp);                     \
    char msg[800];                                                                        \
    sceClibSnprintf(msg, sizeof(msg), "[DEBUG] %ju " fmt "\n", timestamp, ##__VA_ARGS__); \
    sceClibPrintf("%s", msg);                                                             \
    vita_log_submit_line(CHIAKI_LOG_DEBUG, msg);                                          \
    recv_probe_log_end(recv_probe_log, CHIAKI_LOG_DEBUG);                                 \
    if (!context.stream.is_streaming) {                                                   \
      if (context.mlog) {                                                                 \
        write_message_log(context.mlog, msg);                                             \
      }                                                                                   \
    }                                                                                     \
  } while (0)
// debugNetPrintf(DEBUG, "%ju "fmt"\n", timestamp __VA_OPT__(,) __VA_ARGS__);
#define LOGE(fmt, ...)                                                                    \
  do {                                                                                    \
    uint64_t timestamp = sceKernelGetProcessTimeWide();                                   \
    RecvProbeLog recv_probe_log = recv_probe_log_begin_at(timestamp);                     \
    char msg[800];                                                                        \
    sceClibSnprintf(msg, sizeof(msg), "[ERROR] %ju " fmt "\n", timestamp, ##__VA_ARGS__); \
    sceClibPrintf("%s", msg);                                                             \
    vita_log_submit_line(CHIAKI_LOG_ERROR, msg);                                          \
    recv_probe_log_end(recv_probe_log, CHIAKI_LOG_ERROR);                                 \
    if (!context.stream.is_streaming) {                                                   \
      if (context.mlog) {                                                                 \
        write_message_log(context.mlog, msg);                                             \
      }                                                                                   \
    }                                                                                     \
  } while (0)
// debugNetPrintf(ERROR, "%ju "fmt"\n", timestamp __VA_OPT__(,) __VA_ARGS__);
#define LOGW(fmt, ...)                                                                   \
  do {                                                                                   \
    uint64_t timestamp = sceKernelGetProcessTimeWide();                                  \
    RecvProbeLog recv_probe_log = recv_probe_log_begin_at(timestamp);                    \
    char msg[800];                                                                       \
    sceClibSnprintf(msg, sizeof(msg), "[WARN] %ju " fmt "\n", timestamp, ##__VA_ARGS__); \
    sceClibPrintf("%s", msg);                                                            \
    vita_log_submit_line(CHIAKI_LOG_WARNING, msg);                                       \
    recv_probe_log_end(recv_probe_log, CHIAKI_LOG_WARNING);                              \
    if (!context.stream.is_streaming) {                                                  \
      if (context.mlog) {                                                                \
        write_message_log(context.mlog, msg);                                            \
      }                                                                                  \
    }                                                                                    \
  } while (0)

typedef struct vita_chiaki_context_t {
  ChiakiLog log;
  ChiakiDiscoveryService discovery;
  bool discovery_enabled;
  bool discovery_resume_after_stream;
  VitaChiakiDiscoveryCallbackState *discovery_cb_state;
  VitaChiakiHost *hosts[MAX_CONTEXT_HOSTS];
  VitaChiakiHost *active_host;
  VitaChiakiStream stream;
  VitaChiakiConfig config;
  VitaChiakiUIState ui_state;
  uint8_t num_hosts;
  volatile bool config_persist_pending;
  /* VitaPlay beta 2: Home's Quit was chosen; draw_ui() returns after this frame and main()
   * writes the config and the log before the app ends. UI thread only. */
  bool quit_requested;
  /* VitaPlay 0.1.27: the UI started with 4x MSAA (vita2d_init_advanced_with_msaa succeeded).
   * Circles and rings are polygons whose edges only MSAA smooths; the session log says which (H
   * record stream_start, ui_msaa). */
  bool ui_msaa;
  /* VitaPlay 0.1.31: what did not start at launch, in the player's words, or NULL. Shown once on
   * Home. Until then the app went on, or closed, without a word. */
  const char *start_message;
  VitaChiakiMessageLog *mlog;
} VitaChiakiContext;

/// Global context singleton
extern VitaChiakiContext context;

/* True when the per-second metric lines (PIPE/...) and loss lines are to be logged: with Show
 * Latency on, as before, or whenever the VitaPlay full session log is on, so a test session is
 * fully measured without the stats panel on screen. It gates log lines only, never behaviour. */
static inline bool metrics_log_on(void) {
  return context.config.show_latency || vita_log_full_active();
}

/* VitaPlay beta 1: the per-frame R, D and V records are written in the full session log while the
 * Frame Records setting is on (on by default; off measures what they cost). */
static inline bool frame_records_on(void) {
  return context.config.frame_records && vita_log_full_active();
}

bool vita_chiaki_init_context();
