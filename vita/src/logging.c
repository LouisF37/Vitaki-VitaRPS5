#include "logging.h"
#include "context.h"
#include "version.h"
#include "thread_watch.h"
#include "vita_radio.h"

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/rtc.h>

#include <stdlib.h>
#include <string.h>

// Production-safe fallback defaults: minimal logging if build system fails to configure.
// Build scripts (CMakeLists.txt, build.sh) override these via -D flags for debug/testing builds.
//
// COMPILE-TIME VALIDATION: If you see warnings below, the build system did not pass explicit
// logging configuration. This is acceptable (fallbacks are production-safe) but may indicate
// a build configuration issue. Expected behavior:
// - build.sh sets these flags based on .env.prod or .env.testing
// - CMakeLists.txt passes them to the compiler via target_compile_definitions
//
// If warnings appear during normal builds, verify:
// 1. tools/build.sh is reading the correct .env file
// 2. CMake is receiving the -D flags (check CMAKE_EXTRA_FLAGS in build.sh)
// 3. The build environment matches expectations (prod/testing/debug)

#ifndef VITARPS5_LOGGING_DEFAULT_ENABLED
#warning "VITARPS5_LOGGING_DEFAULT_ENABLED not defined by build system - using fallback default (0)"
#define VITARPS5_LOGGING_DEFAULT_ENABLED 0  // Default OFF for production safety
#define VITARPS5_USING_FALLBACK_ENABLED
#endif

#ifndef VITARPS5_LOGGING_DEFAULT_FORCE_ERRORS
#warning \
    "VITARPS5_LOGGING_DEFAULT_FORCE_ERRORS not defined by build system - using fallback default (1)"
#define VITARPS5_LOGGING_DEFAULT_FORCE_ERRORS \
  1  // Always log critical errors even when logging disabled
#define VITARPS5_USING_FALLBACK_FORCE_ERRORS
#endif

#ifndef VITARPS5_DEFAULT_LOG_PROFILE
#warning \
    "VITARPS5_DEFAULT_LOG_PROFILE not defined by build system - using fallback default (ERRORS)"
#define VITARPS5_DEFAULT_LOG_PROFILE VITA_LOG_PROFILE_ERRORS  // Only critical errors by default
#define VITARPS5_USING_FALLBACK_PROFILE
#endif

#ifndef VITARPS5_LOGGING_DEFAULT_QUEUE_DEPTH
#warning "VITARPS5_LOGGING_DEFAULT_QUEUE_DEPTH not defined by build system - using fallback default"
#define VITARPS5_LOGGING_DEFAULT_QUEUE_DEPTH VITA_LOG_DEFAULT_QUEUE_DEPTH
#define VITARPS5_USING_FALLBACK_QUEUE_DEPTH
#endif

#ifndef VITARPS5_LOGGING_DEFAULT_PATH
#warning "VITARPS5_LOGGING_DEFAULT_PATH not defined by build system - using fallback default"
#define VITARPS5_LOGGING_DEFAULT_PATH VITA_LOG_DEFAULT_PATH
#define VITARPS5_USING_FALLBACK_PATH
#endif

#ifndef VITARPS5_BUILD_GIT_COMMIT
#define VITARPS5_BUILD_GIT_COMMIT "unknown"
#endif

#ifndef VITARPS5_BUILD_GIT_BRANCH
#define VITARPS5_BUILD_GIT_BRANCH "unknown"
#endif

#ifndef VITARPS5_BUILD_GIT_DIRTY
#define VITARPS5_BUILD_GIT_DIRTY -1
#endif

#ifndef VITARPS5_BUILD_TIMESTAMP
#define VITARPS5_BUILD_TIMESTAMP "unknown"
#endif

// Compile-time summary: detect if ANY fallbacks are active
#if defined(VITARPS5_USING_FALLBACK_ENABLED) || defined(VITARPS5_USING_FALLBACK_FORCE_ERRORS) || \
    defined(VITARPS5_USING_FALLBACK_PROFILE) || defined(VITARPS5_USING_FALLBACK_QUEUE_DEPTH) ||  \
    defined(VITARPS5_USING_FALLBACK_PATH)
#define VITARPS5_USING_FALLBACK_CONFIG
#endif

/*
 * VitaPlay session log: one text file per launch in VITAPLAY_LOG_DIR, split into parts of
 * LOG_PART_LIMIT_BYTES so each part can be sent as it is (.txt). Every thread appends whole lines
 * to a memory ring (slog.h) under a short lock: a copy, no allocation, no card access. One
 * low-priority writer thread wakes every LOG_WRITER_PERIOD_US, or at once for an error, takes what
 * is waiting, replaces public IP addresses with labels (slog_mask_line) and writes it in one call.
 * What is logged meanwhile waits for the next pass: until 0.1.36 the thread went on as long as a
 * line was waiting, and in a stream one always is; it wrote a few lines at a time without ever
 * sleeping, 6 % of a core. A line that does not fit in the ring is counted (lines_dropped, printed
 * every second in the S record) and never blocks the thread that logs. Writing stops for the launch
 * when ux0: has less than LOG_SPACE_FLOOR_BYTES free. Design: docs/design/architecture.md, "Session
 * log".
 */

#include "app_paths.h"
#include "slog.h"

#include <psp2/io/devctl.h>
#include <psp2/rtc.h>

#define LOG_RING_BYTES (2u * 1024u * 1024u) /* power of two; about 2 min of a busy session */
#define LOG_CHUNK_BYTES (256u * 1024u)
#define LOG_OUT_BYTES (2u * LOG_CHUNK_BYTES + 64u)
#define LOG_LINE_MAX 4096u
#define LOG_WRITER_PERIOD_US 250000
/* After an error was written at once: several in a row share the next pass. */
#define LOG_WRITER_REST_US 50000
#define LOG_WRITER_PRIORITY 0xB0 /* below the UI thread and every stream thread */
#define LOG_WRITER_STACK 0x4000
#define LOG_PART_LIMIT_BYTES (25ull * 1024ull * 1024ull)
#define LOG_SPACE_FLOOR_BYTES (500ull * 1024ull * 1024ull)
#define LOG_SPACE_RECHECK_US (60ull * 1000000ull)
#define LOG_SHUTDOWN_WAIT_US (2u * 1000000u)

/* The device info that sceIoDevctl("ux0:", 0x3001, ...) fills (free space). */
typedef struct {
  uint64_t max_size;
  uint64_t free_size;
  uint32_t cluster_size;
  void *unk;
} LogDevInfo;

static VitaLoggingConfig active_cfg;
static bool cfg_initialized = false;

static SceKernelLwMutexWork log_mutex;
static bool log_ready = false; /* ring, buffers, mutex and writer all set up */
static SlogRing ring;          /* head/tail under log_mutex */
static uint8_t *ring_buf = NULL;
static uint8_t *chunk_buf = NULL; /* writer thread only */
static char *out_buf = NULL;      /* writer thread only */
static SceUID writer_thread = -1;
static SceUID writer_wake = -1; /* signalled for an error, and to end the thread */
static volatile bool writer_exit = false;

/* Writer thread only. */
static SceUID log_fd = -1;
static bool log_open_failed = false;
static uint64_t part_written = 0;
static uint64_t space_checked_us = 0;
static SlogIpTable ip_table;
static char current_path[VITA_LOG_MAX_PATH];
static SceDateTime launch_time;

/* Statistics: the ring fields under log_mutex, the others written by the writer only. */
static uint32_t stat_lines_dropped = 0;
static SlogCounts stat_counts;
static uint32_t stat_ring_used_max = 0;
static uint32_t stat_write_max_us = 0;
static volatile uint64_t stat_bytes_written = 0;
static volatile uint32_t stat_part = 0;
static volatile int32_t stat_free_mb = -1;
static volatile bool stat_space_stopped = false;

static bool log_free_bytes(uint64_t *out) {
  LogDevInfo info;
  memset(&info, 0, sizeof(info));
  if (sceIoDevctl("ux0:", 0x3001, NULL, 0, &info, sizeof(info)) < 0)
    return false;
  *out = info.free_size;
  return true;
}

/* Writer thread. Re-reads the free space at most every LOG_SPACE_RECHECK_US; returns false once
 * the card is below the floor (sticky for the launch). An unreadable free space never stops the
 * log. */
static bool log_space_allows_writing(bool force_check) {
  if (stat_space_stopped)
    return false;
  uint64_t now_us = sceKernelGetProcessTimeWide();
  if (!force_check && space_checked_us != 0 && now_us - space_checked_us < LOG_SPACE_RECHECK_US)
    return true;
  space_checked_us = now_us;
  uint64_t free_bytes = 0;
  if (!log_free_bytes(&free_bytes)) {
    stat_free_mb = -1;
    return true;
  }
  stat_free_mb = (int32_t)(free_bytes / (1024ull * 1024ull));
  if (slog_space_ok(free_bytes, LOG_SPACE_FLOOR_BYTES))
    return true;
  stat_space_stopped = true;
  return false;
}

static int log_write_all(const char *data, size_t len) {
  size_t done = 0;
  while (done < len) {
    int w = sceIoWrite(log_fd, data + done, len - done);
    if (w <= 0)
      return w < 0 ? w : -1;
    done += (size_t)w;
  }
  return (int)done;
}

static void log_close_part(void) {
  if (log_fd >= 0) {
    sceIoClose(log_fd);
    log_fd = -1;
  }
}

/* Writer thread. Opens the next part and writes its header. */
static bool log_open_next_part(void) {
  log_close_part();
  unsigned part = stat_part + 1;
  slog_file_name(current_path, sizeof(current_path), VITAPLAY_LOG_DIR, launch_time.year,
                 launch_time.month, launch_time.day, launch_time.hour, launch_time.minute,
                 launch_time.second, VITAKI_FORK_VERSION_STRING, part);
  sceIoMkdir("ux0:data", 0777);
  sceIoMkdir(VITAPLAY_DATA_DIR, 0777);
  sceIoMkdir(VITAPLAY_LOG_DIR, 0777);
  log_fd = sceIoOpen(current_path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  if (log_fd < 0) {
    log_open_failed = true;
    return false;
  }
  stat_part = part;
  part_written = 0;

  char header[2560];
  int n = sceClibSnprintf(
      header, sizeof(header),
      "# VitaPlay session log, format 5, part %u\n"
      "# app=VitaPlay version=%s commit=%s branch=%s dirty=%d built=%s title=%s\n"
      "# launched=%04u-%02u-%02u %02u:%02u:%02u (Vita local time). Times are the process clock "
      "in microseconds.\n"
      "# Lines starting with '[' are log lines: [LEVEL] <us> text, or [CHIAKI] <us> <E|W|I|D> "
      "text.\n"
      "# Public IP addresses are replaced by pub4-N / pub6-N, the same number for the same "
      "address in this launch.\n"
      "# H|<us>|key=value|...  facts (launch, stream start, stream end, menu changes); "
      "kind=log_counts says how many lines of each letter were written before it, since format 5\n"
      "# S|<us>|key=value|...  once per second\n"
      "# T|<us>|key=value|...  time each thread ran, in us, once per second (since 0.1.36)\n"
      "# R|<seq>|<us>|<first_packet_us>|<bytes>|<corrupt>|<queued>|<wait_us>|<dropped>|<qp>|"
      "<deblock>|<number>  frame handed to the decode queue (receive thread; qp = the first "
      "slice's quantiser 0-51, deblock = disable_deblocking_filter_idc, -1 = not read, since "
      "format 3; number = the console's own, 16 bits, one skipped is a picture that never came, "
      "since format 5)\n"
      "# D|<seq>|<start_us>|<dur_us>|<since_prev_us>|<outputs>|<out_seq>|<held>|<pulled>  "
      "decoder call (decode thread; pulled = 2 on the picture thread, since format 4)\n"
      "# V|<seq>|<us>|<fresh>|<draw_us>|<gpu_wait_us>|<swap_us>|<vcount>|<scan_us>|<direct>  "
      "picture put on screen (UI thread; vcount = screen refresh number at the swap, since format "
      "2; scan_us = from the swap to the screen, since format 3; direct = 1 without the graphics "
      "chip, since format 4)\n"
      "# PS5/MSG lines: control messages from the console that the app does not use, raw.\n",
      part, VITAKI_FORK_VERSION_STRING, VITARPS5_BUILD_GIT_COMMIT, VITARPS5_BUILD_GIT_BRANCH,
      VITARPS5_BUILD_GIT_DIRTY, VITARPS5_BUILD_TIMESTAMP, VITAPLAY_TITLE_ID, launch_time.year,
      launch_time.month, launch_time.day, launch_time.hour, launch_time.minute, launch_time.second);
  if (n > 0) {
    size_t len = (size_t)n < sizeof(header) ? (size_t)n : sizeof(header) - 1;
    if (log_write_all(header, len) > 0) {
      part_written += len;
      stat_bytes_written += len;
    }
  }
  return true;
}

/* Writer thread: writes data (already masked) to the current part, opening a part first when
 * needed. */
static void log_write_out(const char *data, size_t len) {
  if (len == 0 || log_open_failed)
    return;
  if (log_fd < 0 || slog_needs_new_part(part_written, (uint32_t)len, LOG_PART_LIMIT_BYTES)) {
    if (!log_open_next_part())
      return;
  }
  uint64_t start_us = sceKernelGetProcessTimeWide();
  int w = log_write_all(data, len);
  uint32_t took_us = (uint32_t)(sceKernelGetProcessTimeWide() - start_us);
  if (w < 0) {
    /* The card refused the write: stop for this launch rather than retry on every pass. */
    log_close_part();
    log_open_failed = true;
    return;
  }
  part_written += len;
  stat_bytes_written += len;
  sceKernelLockLwMutex(&log_mutex, 1, NULL);
  if (took_us > stat_write_max_us)
    stat_write_max_us = took_us;
  sceKernelUnlockLwMutex(&log_mutex, 1);
}

/* Writer thread: moves what waits in the ring to the card, in one write; more than one only for a
 * backlog larger than the buffer. */
static void log_drain(void) {
  bool first = true, more = true;
  while (more) {
    sceKernelLockLwMutex(&log_mutex, 1, NULL);
    uint32_t tail = ring.tail;
    uint32_t avail = ring.head - ring.tail;
    sceKernelUnlockLwMutex(&log_mutex, 1);
    if (avail == 0)
      return;

    uint32_t n = slog_ring_copy_out(&ring, tail, avail, chunk_buf, LOG_CHUNK_BYTES);
    uint32_t take = slog_cut_at_line_end(chunk_buf, n);
    if (take == 0)
      take = n; /* cannot happen: every line ends with '\n' and is shorter than the chunk */
    more = avail > LOG_CHUNK_BYTES;

    if (log_space_allows_writing(first && log_fd < 0)) {
      size_t out_len =
          slog_mask_line((const char *)chunk_buf, take, out_buf, LOG_OUT_BYTES, &ip_table);
      log_write_out(out_buf, out_len);
    } else if (log_fd >= 0) {
      static const char stop_note[] = "# Log stopped: the memory card has less than 500 MB free.\n";
      log_write_all(stop_note, sizeof(stop_note) - 1);
      log_close_part();
    }
    first = false;

    sceKernelLockLwMutex(&log_mutex, 1, NULL);
    ring.tail = tail + take;
    sceKernelUnlockLwMutex(&log_mutex, 1);
  }
}

/* VitaPlay 0.1.35: the times this thread did not run. The app was paused (PS button) or the Vita
 * slept, and the session log says how long: by the calendar clock, and by the clock every other
 * record uses, which may have stopped meanwhile. */
#define STOPPED_MIN_US 3000000ULL
static void log_note_stopped(void) {
  static uint64_t last_us = 0, last_tick = 0;
  const uint64_t now_us = sceKernelGetProcessTimeWide();
  SceRtcTick tick;
  const uint64_t now_tick = sceRtcGetCurrentTick(&tick) >= 0 ? tick.tick : 0;
  const uint64_t counted_us = now_us - last_us;
  const uint64_t real_us = now_tick > last_tick && last_tick != 0 ? now_tick - last_tick : 0;
  const bool stopped = last_us != 0 && (counted_us >= STOPPED_MIN_US || real_us >= STOPPED_MIN_US);
  last_us = now_us;
  last_tick = now_tick;
  if (!stopped || !vita_log_full_active())
    return;
  char rec[96];
  const int n = sceClibSnprintf(rec, sizeof(rec), "H|%ju|kind=sleep|real_ms=%u|counted_ms=%u\n",
                                (uintmax_t)now_us, (unsigned)(real_us / 1000u),
                                (unsigned)(counted_us / 1000u));
  if (n > 0)
    vita_log_record(rec, (size_t)n < sizeof(rec) ? (size_t)n : sizeof(rec) - 1);
}

/* Between two counts of the lines. */
#define COUNTS_GAP_US (60ull * 1000000ull)

static int log_writer_func(SceSize args, void *argp) {
  (void)args;
  (void)argp;
  uint64_t counted_us = 0;
  thread_watch_add(sceKernelGetThreadId(), "VitaLogWriter");
  while (!writer_exit) {
    SceUInt period = LOG_WRITER_PERIOD_US;
    const bool error = sceKernelWaitSema(writer_wake, 1, &period) >= 0;
    log_note_stopped();
    vita_radio_watch(vita_log_full_active() && context.stream.is_streaming);
    if (vita_log_full_active())
      thread_watch_tick(context.stream.is_streaming);
    const uint64_t now_us = sceKernelGetProcessTimeWide();
    if (now_us - counted_us >= COUNTS_GAP_US) {
      if (counted_us != 0)
        vita_log_record_counts("minute");
      counted_us = now_us;
    }
    log_drain();
    if (error && !writer_exit)
      sceKernelDelayThread(LOG_WRITER_REST_US);
  }
  vita_log_record_counts("close");
  log_drain();
  log_close_part();
  return 0;
}

/* Under log_mutex. */
static void log_push_locked(const char *line, size_t len, bool add_newline) {
  uint32_t total = (uint32_t)len + (add_newline ? 1u : 0u);
  if (ring.cap - slog_ring_used(&ring) < total) {
    stat_lines_dropped++;
    return;
  }
  slog_ring_push(&ring, line, (uint32_t)len);
  if (add_newline)
    slog_ring_push(&ring, "\n", 1);
  slog_count_lines(&stat_counts, line, len);
  uint32_t used = slog_ring_used(&ring);
  if (used > stat_ring_used_max)
    stat_ring_used_max = used;
}

/* Any thread. Copies one line into the ring, adding the '\n' when it is missing. */
static void log_push_line(const char *line, size_t len) {
  if (!log_ready || !line || len == 0)
    return;
  bool add_newline = line[len - 1] != '\n';
  if (len + (add_newline ? 1 : 0) > LOG_LINE_MAX) {
    len = LOG_LINE_MAX - 1;
    add_newline = true;
  }
  sceKernelLockLwMutex(&log_mutex, 1, NULL);
  log_push_locked(line, len, add_newline);
  sceKernelUnlockLwMutex(&log_mutex, 1);
}

/* VitaPlay 0.1.38: how many lines this launch wrote before this very one. Counted and written under
 * one lock, and the ring keeps the order, so the figures are exact whatever the other threads do.
 */
void vita_log_record_counts(const char *when) {
  if (!log_ready || !vita_log_full_active())
    return;
  const uint64_t now_us = sceKernelGetProcessTimeWide();
  char rec[192];
  sceKernelLockLwMutex(&log_mutex, 1, NULL);
  const SlogCounts c = stat_counts;
  const int n = sceClibSnprintf(
      rec, sizeof(rec),
      "H|%ju|kind=log_counts|when=%s|r=%u|d=%u|v=%u|s=%u|t=%u|h=%u|text=%u|dropped=%u\n",
      (uintmax_t)now_us, when, c.r, c.d, c.v, c.s, c.t, c.h, c.text, stat_lines_dropped);
  if (n > 0 && (size_t)n < sizeof(rec))
    log_push_locked(rec, (size_t)n, false);
  sceKernelUnlockLwMutex(&log_mutex, 1);
}

static void log_backend_init(void) {
  if (log_ready)
    return;
  ring_buf = malloc(LOG_RING_BYTES);
  chunk_buf = malloc(LOG_CHUNK_BYTES);
  out_buf = malloc(LOG_OUT_BYTES);
  if (!ring_buf || !chunk_buf || !out_buf)
    goto fail;
  slog_ring_init(&ring, ring_buf, LOG_RING_BYTES);
  memset(&ip_table, 0, sizeof(ip_table));
  memset(&launch_time, 0, sizeof(launch_time));
  if (sceRtcGetCurrentClockLocalTime(&launch_time) < 0)
    memset(&launch_time, 0, sizeof(launch_time));

  if (sceKernelCreateLwMutex(&log_mutex, "VitaLogMutex", 0, 0, NULL) < 0)
    goto fail;
  writer_wake = sceKernelCreateSema("VitaLogWake", 0, 0, 1, NULL);
  if (writer_wake < 0) {
    sceKernelDeleteLwMutex(&log_mutex);
    goto fail;
  }
  writer_exit = false;
  writer_thread = sceKernelCreateThread("VitaLogWriter", log_writer_func, LOG_WRITER_PRIORITY,
                                        LOG_WRITER_STACK, 0, 0, NULL);
  if (writer_thread < 0) {
    sceKernelDeleteSema(writer_wake);
    sceKernelDeleteLwMutex(&log_mutex);
    goto fail;
  }
  log_ready = true;
  sceKernelStartThread(writer_thread, 0, NULL);
  return;

fail:
  free(ring_buf);
  free(chunk_buf);
  free(out_buf);
  ring_buf = NULL;
  chunk_buf = NULL;
  out_buf = NULL;
  writer_thread = writer_wake = -1;
}

void vita_logging_config_set_defaults(VitaLoggingConfig *cfg) {
  if (!cfg)
    return;
  cfg->enabled = VITARPS5_LOGGING_DEFAULT_ENABLED != 0;
  cfg->force_error_logging = VITARPS5_LOGGING_DEFAULT_FORCE_ERRORS != 0;
  cfg->profile = VITARPS5_DEFAULT_LOG_PROFILE;
  cfg->queue_depth = VITARPS5_LOGGING_DEFAULT_QUEUE_DEPTH;
  memset(cfg->path, 0, sizeof(cfg->path));
  strncpy(cfg->path, VITARPS5_LOGGING_DEFAULT_PATH, sizeof(cfg->path) - 1);
}

VitaLogProfile vita_logging_profile_from_string(const char *value) {
  if (!value)
    return VITA_LOG_PROFILE_STANDARD;
  if (strcmp(value, "off") == 0)
    return VITA_LOG_PROFILE_OFF;
  if (strcmp(value, "errors") == 0)
    return VITA_LOG_PROFILE_ERRORS;
  if (strcmp(value, "full") == 0)
    return VITA_LOG_PROFILE_FULL;
  if (strcmp(value, "verbose") == 0)
    return VITA_LOG_PROFILE_VERBOSE;
  return VITA_LOG_PROFILE_STANDARD;
}

const char *vita_logging_profile_to_string(VitaLogProfile profile) {
  switch (profile) {
    case VITA_LOG_PROFILE_OFF:
      return "off";
    case VITA_LOG_PROFILE_ERRORS:
      return "errors";
    case VITA_LOG_PROFILE_FULL:
      return "full";
    case VITA_LOG_PROFILE_VERBOSE:
      return "verbose";
    case VITA_LOG_PROFILE_STANDARD:
    default:
      return "standard";
  }
}

uint32_t vita_logging_profile_mask(VitaLogProfile profile) {
  switch (profile) {
    case VITA_LOG_PROFILE_OFF:
    case VITA_LOG_PROFILE_ERRORS:
      return CHIAKI_LOG_ERROR | CHIAKI_LOG_WARNING;
    case VITA_LOG_PROFILE_FULL:
      return CHIAKI_LOG_ALL & ~CHIAKI_LOG_VERBOSE;
    case VITA_LOG_PROFILE_VERBOSE:
      return CHIAKI_LOG_ALL;
    case VITA_LOG_PROFILE_STANDARD:
    default:
      return CHIAKI_LOG_ALL & ~(CHIAKI_LOG_VERBOSE | CHIAKI_LOG_DEBUG);
  }
}

void vita_log_module_init(const VitaLoggingConfig *cfg) {
  vita_logging_config_set_defaults(&active_cfg);
  if (cfg)
    memcpy(&active_cfg, cfg, sizeof(VitaLoggingConfig));
  if (!active_cfg.path[0])
    strncpy(active_cfg.path, VITA_LOG_DEFAULT_PATH, sizeof(active_cfg.path) - 1);
  cfg_initialized = true;
  log_backend_init();

#ifdef VITARPS5_USING_FALLBACK_CONFIG
  const char *config_source = "FALLBACK (build system did not configure)";
#else
  const char *config_source = "build system";
#endif

  if (active_cfg.enabled) {
    char init_msg[768];
    sceClibSnprintf(init_msg, sizeof(init_msg),
                    "[LOGGING] %ju Initialized from %s: enabled=%d force_errors=%d profile=%s "
                    "ring_kb=%u part_limit_mb=%u writer=%s\n"
                    "[PIPE/BUILD] %ju version=%s commit=%s branch=%s dirty=%d built=%s\n",
                    (uintmax_t)sceKernelGetProcessTimeWide(), config_source, active_cfg.enabled,
                    active_cfg.force_error_logging,
                    vita_logging_profile_to_string(active_cfg.profile), LOG_RING_BYTES / 1024u,
                    (unsigned)(LOG_PART_LIMIT_BYTES / (1024ull * 1024ull)),
                    log_ready ? "running" : "failed", (uintmax_t)sceKernelGetProcessTimeWide(),
                    VITAKI_FORK_VERSION_STRING, VITARPS5_BUILD_GIT_COMMIT,
                    VITARPS5_BUILD_GIT_BRANCH, VITARPS5_BUILD_GIT_DIRTY, VITARPS5_BUILD_TIMESTAMP);
    vita_log_submit_line(CHIAKI_LOG_INFO, init_msg);
  }
}

void vita_log_module_shutdown(void) {
  if (!log_ready)
    return;
  writer_exit = true;
  sceKernelSignalSema(writer_wake, 1);
  SceUInt timeout = LOG_SHUTDOWN_WAIT_US;
  sceKernelWaitThreadEnd(writer_thread, NULL, &timeout);
  sceKernelDeleteThread(writer_thread);
  writer_thread = -1;
  log_ready = false;
}

bool vita_log_should_write_level(ChiakiLogLevel level) {
  if (!cfg_initialized)
    return false;
  bool is_error_or_warning = (level == CHIAKI_LOG_ERROR || level == CHIAKI_LOG_WARNING);
  if (!active_cfg.enabled)
    return active_cfg.force_error_logging && is_error_or_warning;
  return true;
}

void vita_log_submit_line(ChiakiLogLevel level, const char *line) {
  if (!line || !line[0])
    return;
  if (!vita_log_should_write_level(level))
    return;
  log_push_line(line, strlen(line));
  /* On the card before whatever comes next. Fails when it was already asked: fine. */
  if (level == CHIAKI_LOG_ERROR && log_ready)
    sceKernelSignalSema(writer_wake, 1);
}

bool vita_log_full_active(void) {
  return cfg_initialized && active_cfg.enabled && active_cfg.profile >= VITA_LOG_PROFILE_FULL;
}

void vita_log_record(const char *line, size_t len) {
  if (!vita_log_full_active())
    return;
  log_push_line(line, len);
}

void vita_log_take_stats(VitaLogStats *out) {
  if (!out)
    return;
  memset(out, 0, sizeof(*out));
  out->free_mb = stat_free_mb;
  out->bytes_written = stat_bytes_written;
  out->part = stat_part;
  out->space_stopped = stat_space_stopped;
  out->ips_masked = ip_table.masked_total;
  if (!log_ready)
    return;
  sceKernelLockLwMutex(&log_mutex, 1, NULL);
  out->lines_dropped = stat_lines_dropped;
  out->ring_used_max = stat_ring_used_max;
  out->write_max_us = stat_write_max_us;
  stat_ring_used_max = slog_ring_used(&ring);
  stat_write_max_us = 0;
  sceKernelUnlockLwMutex(&log_mutex, 1);
}

bool vita_log_space_stopped(void) {
  return stat_space_stopped;
}

const VitaLoggingConfig *vita_log_get_active_config(void) {
  if (!cfg_initialized)
    return NULL;
  return &active_cfg;
}

// Called from UI thread only. active_cfg.enabled is read by log callback
// threads but bool writes are atomic on ARM Cortex-A9 (natural alignment),
// so the race is benign: readers see either old or new value safely.
void vita_log_update_enabled(bool enabled) {
  if (!cfg_initialized)
    return;
  active_cfg.enabled = enabled;
  if (enabled && active_cfg.profile < VITA_LOG_PROFILE_FULL)
    active_cfg.profile = VITA_LOG_PROFILE_FULL;
}
