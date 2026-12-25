#pragma once
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <chiaki/discoveryservice.h>
#include <chiaki/log.h>

#include "config.h"
#include "debug_tools.h"
#include "discovery.h"
#include "host.h"
#include "logging.h"
#include "recv_probe.h"
#include "stream_state.h"
#include "ui.h"

/* VitaPlay 0.1.31: the system's debug output too, in testing builds only. Nobody reads it on a
 * player's Vita, and it was about half of the 0.2 ms that a line costs the thread that writes it.
 */
#if VITARPS5_DEBUG_TOOLS
#define LOG_TO_CONSOLE(text) sceClibPrintf("%s", (text))
#else
#define LOG_TO_CONSOLE(text) ((void)0)
#endif

/** One line of the log. A line that the log would not keep is not even made. */
#define LOG_LINE(level, tag, fmt, ...)                                                        \
  do {                                                                                        \
    if (VITARPS5_DEBUG_TOOLS || vita_log_should_write_level(level)) {                         \
      uint64_t timestamp = sceKernelGetProcessTimeWide();                                     \
      RecvProbeLog recv_probe_log = recv_probe_log_begin_at(timestamp);                       \
      char msg[800];                                                                          \
      sceClibSnprintf(msg, sizeof(msg), "[" tag "] %ju " fmt "\n", timestamp, ##__VA_ARGS__); \
      LOG_TO_CONSOLE(msg);                                                                    \
      vita_log_submit_line((level), msg);                                                     \
      recv_probe_log_end(recv_probe_log, (level));                                            \
    }                                                                                         \
  } while (0)

#define LOGD(fmt, ...) LOG_LINE(CHIAKI_LOG_DEBUG, "DEBUG", fmt, ##__VA_ARGS__)
#define LOGE(fmt, ...) LOG_LINE(CHIAKI_LOG_ERROR, "ERROR", fmt, ##__VA_ARGS__)
#define LOGW(fmt, ...) LOG_LINE(CHIAKI_LOG_WARNING, "WARN", fmt, ##__VA_ARGS__)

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
