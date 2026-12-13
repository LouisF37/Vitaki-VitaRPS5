#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>

#include "message_log.h"
#include "context.h"
#include "config.h"
#include "logging.h"
#include "ui.h"
#include "version.h"

VitaChiakiContext context;

static char chiaki_level_char(ChiakiLogLevel lvl) {
  switch (lvl) {
    case CHIAKI_LOG_ERROR:
      return 'E';
    case CHIAKI_LOG_WARNING:
      return 'W';
    case CHIAKI_LOG_INFO:
      return 'I';
    case CHIAKI_LOG_VERBOSE:
      return 'V';
    case CHIAKI_LOG_DEBUG:
    default:
      return 'D';
  }
}

void log_cb_debugnet(ChiakiLogLevel lvl, const char *msg, void *user) {
  (void)user;
  RecvProbeLog recv_probe_log = recv_probe_log_begin();
  char line[800];
  /* VitaPlay: the time and level make core lines comparable with every other line of the log. */
  sceClibSnprintf(line, sizeof(line), "[CHIAKI] %ju %c %s\n",
                  (uintmax_t)sceKernelGetProcessTimeWide(), chiaki_level_char(lvl), msg);
  if (vita_log_should_write_level(lvl)) {
    sceClibPrintf("%s", line);
    vita_log_submit_line(lvl, line);
  }
  recv_probe_log_end(recv_probe_log, lvl);
  if (!context.stream.is_streaming) {
    if (context.mlog) {
      write_message_log(context.mlog, line);
    }
  }
}

bool vita_chiaki_init_context() {
  config_parse(&context.config);

  vita_log_module_init(&context.config.logging);
  uint32_t log_mask = vita_logging_profile_mask(context.config.logging.profile);
  if (!log_mask)
    log_mask = CHIAKI_LOG_ERROR | CHIAKI_LOG_WARNING;
  chiaki_log_init(&(context.log), log_mask, &log_cb_debugnet, NULL);
  context.mlog = message_log_create();

  /* VitaPlay: what the first-launch import of the VitaRPS5 settings did (config_parse() runs
   * before the log exists, so it is reported here). */
  size_t import_bytes = 0;
  LegacyImportResult import_result = config_legacy_import_result(&import_bytes);
  LOGD("IMPORT/CONFIG result=%s bytes=%u from=%s to=%s", legacy_import_result_name(import_result),
       (unsigned)import_bytes, VITAPLAY_LEGACY_CFG_FILENAME, CFG_FILENAME);
  {
    char rec[384];
    int n = sceClibSnprintf(
        rec, sizeof(rec),
        "H|%ju|kind=launch|app=VitaPlay|title=%s|version=%s|log_profile=%s|import=%s|"
        "import_bytes=%u\n",
        (uintmax_t)sceKernelGetProcessTimeWide(), VITAPLAY_TITLE_ID, VITAKI_FORK_VERSION_STRING,
        vita_logging_profile_to_string(context.config.logging.profile),
        legacy_import_result_name(import_result), (unsigned)import_bytes);
    if (n > 0)
      vita_log_record(rec, (size_t)n < sizeof(rec) ? (size_t)n : sizeof(rec) - 1);
  }

  // message_log_create() returns NULL on allocation failure; run without the on-screen log.
  if (context.mlog)
    write_message_log(context.mlog, "----- Debug log start -----");  // debug

  // Initialize stream finalization mutex (prevents race condition in session cleanup)
  ChiakiErrorCode err = chiaki_mutex_init(&context.stream.finalization_mutex, false);
  if (err != CHIAKI_ERR_SUCCESS) {
    chiaki_log(&context.log, CHIAKI_LOG_ERROR, "Failed to initialize finalization mutex: %d", err);
    return false;
  }

  // add manual hosts to context
  update_context_hosts();

  return true;
}
