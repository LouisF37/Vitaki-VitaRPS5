#include "context.h"
#include "config.h"
#include "host.h"
#include "host_registration.h"
#include "psn_account_id.h"

#include <chiaki/base64.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(PSN_ACCOUNT_ID_BYTES == CHIAKI_PSN_ACCOUNT_ID_SIZE,
               "PSN_ACCOUNT_ID_BYTES must match lib's account ID size");

static ChiakiRegist regist = {};

/* Attempt phases. Only the UI thread starts, stops, reaps and fini()s the attempt; the lib
 * thread only records its event in regist_cb. So a stop is only ever issued while the phase is
 * RUNNING (lib has not yet reported, nothing has been fini'd) and fini can never race a stop. */
typedef enum {
  ATTEMPT_IDLE = 0,
  ATTEMPT_RUNNING,       // lib thread alive, no event yet
  ATTEMPT_LIB_DONE,      // regist_cb recorded the event; UI thread must fini and report
  ATTEMPT_RESULT_READY,  // result reported, waiting for host_registration_take_result()
} AttemptPhase;

typedef struct {
  AttemptPhase phase;
  VitaChiakiHost *host;
  char name[VITA_HOST_DISPLAY_NAME_LEN];  // snapshot taken at start, for the result
  uint64_t start_us;
  bool timeout_fired;
  bool user_cancelled;
  HostRegistrationLibEvent lib_event;
  ChiakiRegisteredHost registered;  // what the console answered, for the UI thread to store
  HostRegistrationResult result;
} RegistrationAttempt;

static RegistrationAttempt attempt;
static ChiakiMutex attempt_mutex;
static bool attempt_mutex_ready = false;

static const char *lib_event_label(HostRegistrationLibEvent event) {
  switch (event) {
    case HOST_REGISTRATION_LIB_SUCCESS:
      return "success";
    case HOST_REGISTRATION_LIB_FAILED:
      return "failed";
    case HOST_REGISTRATION_LIB_CANCELED:
      return "canceled";
    default:
      return "unknown";
  }
}

static bool host_update_registered_state_from_event(VitaChiakiHost *host,
                                                    const ChiakiRegisteredHost *event_host) {
  if (!host || !event_host) {
    LOGE("Registration callback missing host data");
    return false;
  }

  if (!host->registered_state) {
    host->registered_state = malloc(sizeof(ChiakiRegisteredHost));
    if (!host->registered_state) {
      LOGE("Out of memory while storing registration state");
      return false;
    }
  }

  copy_host_registered_state(host->registered_state, event_host);
  memcpy(&host->server_mac, &event_host->server_mac, sizeof(host->server_mac));
  return true;
}

/* VitaPlay 0.1.30: the record the registered table keeps for @host. A console found on the network
 * belongs to the discovery thread, which empties its record 5 s after the console is switched off:
 * kept in the table, that record took the pairing with it, and the next save of the config lost it.
 * The table then holds its own copy. A console found by its address (discovery_probe.c) is in no
 * list and goes in as it is. NULL when out of memory. */
static VitaChiakiHost *table_record(VitaChiakiHost *host) {
  bool listed = false;
  for (int i = 0; i < MAX_CONTEXT_HOSTS && !listed; i++)
    listed = context.hosts[i] == host;
  if (!listed)
    return host;
  VitaChiakiHost *record = calloc(1, sizeof(*record));
  if (!record)
    return NULL;
  copy_host(record, host, true);
  if (!record->registered_state) {
    free(record);
    return NULL;
  }
  record->type = REGISTERED;
  record->source = VITA_HOST_SOURCE_LOCAL_DISCOVERY;
  return record;
}

/* Stores a successful registration on the active host and persists the config. UI thread only:
 * until 0.1.30 the registration thread did it, while the menus were reading the same tables.
 * Returns true only when the host is in the registered-host table and the config file was
 * written, because only then does the pairing survive a restart. The host is marked REGISTERED
 * only on that path. On false the caller reports FAILED, never PAIRED. */
static bool store_registration(const ChiakiRegisteredHost *registered) {
  VitaChiakiHost *host = context.active_host;
  if (!host) {
    LOGE("Registration callback missing active host");
    return false;
  }
  const char *name = host->display_name[0] ? host->display_name : host->hostname;

  if (!host_update_registered_state_from_event(host, registered))
    return false;

  VitaChiakiHost *record = table_record(host);
  if (!record) {
    LOGE("Out of memory while storing the registration of \"%s\".", name);
    return false;
  }
  bool in_table = false;
  for (int rhost_idx = 0; rhost_idx < context.config.num_registered_hosts; rhost_idx++) {
    VitaChiakiHost *rhost = context.config.registered_hosts[rhost_idx];
    if (!rhost)
      continue;
    if (mac_addrs_match(&(rhost->server_mac), &(host->server_mac))) {
      context.config.registered_hosts[rhost_idx] = record;
      in_table = true;
      break;
    }
  }

  if (!in_table) {
    if (context.config.num_registered_hosts >= MAX_REGISTERED_HOSTS) {
      LOGE("Max registered hosts reached; could not store the registration of \"%s\".", name);
      if (record != host) {
        free(record->registered_state);
        free(record);
      }
      return false;
    }
    context.config.registered_hosts[context.config.num_registered_hosts++] = record;
  }

  if (!config_serialize(&context.config)) {
    LOGE("Failed to write the config; the registration of \"%s\" would be lost at restart.", name);
    return false;
  }

  host->type |= REGISTERED;
  return true;
}

/* Runs on lib's registration thread, as the last thing it does. Records the event for the UI
 * thread, which does the stop-free cleanup (fini) and reports the result. */
static void regist_cb(ChiakiRegistEvent *event, void *user) {
  LOGD("regist event %d", event->type);
  HostRegistrationLibEvent lib_event = HOST_REGISTRATION_LIB_FAILED;

  if (event->type == CHIAKI_REGIST_EVENT_TYPE_FINISHED_SUCCESS && event->registered_host) {
    lib_event = HOST_REGISTRATION_LIB_SUCCESS;
  } else if (event->type == CHIAKI_REGIST_EVENT_TYPE_FINISHED_CANCELED) {
    lib_event = HOST_REGISTRATION_LIB_CANCELED;
  }

  chiaki_mutex_lock(&attempt_mutex);
  attempt.lib_event = lib_event;
  if (lib_event == HOST_REGISTRATION_LIB_SUCCESS)
    attempt.registered = *event->registered_host;
  attempt.phase = ATTEMPT_LIB_DONE;
  chiaki_mutex_unlock(&attempt_mutex);
}

/* Records the result of the attempt and logs it once. Caller must be the UI thread. */
static void report_result(HostRegistrationResult result, const char *lib_label) {
  chiaki_mutex_lock(&attempt_mutex);
  attempt.result = result;
  attempt.phase = ATTEMPT_RESULT_READY;
  chiaki_mutex_unlock(&attempt_mutex);
  LOGD("Pairing result %s for \"%s\" (lib event: %s)", host_registration_result_name(result),
       attempt.name, lib_label);
}

/* Begins an attempt record for @host. Returns false (with a warning) when one is still running. */
static bool begin_attempt(VitaChiakiHost *host) {
  if (!attempt_mutex_ready) {
    if (chiaki_mutex_init(&attempt_mutex, false) != CHIAKI_ERR_SUCCESS) {
      LOGE("Failed to create registration mutex; cannot register host.");
      return false;
    }
    attempt_mutex_ready = true;
  }
  if (host_registration_in_progress()) {
    LOGE("Pairing already in progress; refusing a second attempt.");
    return false;
  }

  chiaki_mutex_lock(&attempt_mutex);
  memset(&attempt, 0, sizeof(attempt));
  attempt.host = host;
  if (host) {
    const char *name = host->display_name[0] ? host->display_name : host->hostname;
    snprintf(attempt.name, sizeof(attempt.name), "%s", name);
  }
  chiaki_mutex_unlock(&attempt_mutex);
  return true;
}

void host_registration_poll(void) {
  if (!attempt_mutex_ready)
    return;

  chiaki_mutex_lock(&attempt_mutex);
  AttemptPhase phase = attempt.phase;
  if (phase == ATTEMPT_RUNNING && !attempt.timeout_fired && !attempt.user_cancelled &&
      sceKernelGetProcessTimeWide() - attempt.start_us >= HOST_REGISTRATION_TIMEOUT_US) {
    attempt.timeout_fired = true;
    chiaki_regist_stop(&regist);
    LOGD("Pairing for \"%s\" timed out after %d ms; stopping the attempt.", attempt.name,
         HOST_REGISTRATION_TIMEOUT_MS);
  }
  chiaki_mutex_unlock(&attempt_mutex);

  if (phase == ATTEMPT_LIB_DONE) {
    // regist_cb has returned from its locked section and lib's thread is exiting: joining is brief.
    chiaki_regist_fini(&regist);
    const bool stored_ok = attempt.lib_event == HOST_REGISTRATION_LIB_SUCCESS &&
                           store_registration(&attempt.registered);
    memset(&attempt.registered, 0, sizeof(attempt.registered));
    report_result(host_registration_resolve(attempt.lib_event, stored_ok, attempt.timeout_fired,
                                            attempt.user_cancelled),
                  lib_event_label(attempt.lib_event));
  }
}

void host_registration_cancel(void) {
  if (!attempt_mutex_ready)
    return;

  chiaki_mutex_lock(&attempt_mutex);
  if (attempt.phase == ATTEMPT_RUNNING && !attempt.user_cancelled && !attempt.timeout_fired) {
    attempt.user_cancelled = true;
    chiaki_regist_stop(&regist);
    LOGD("Pairing for \"%s\" cancelled by the user.", attempt.name);
  }
  chiaki_mutex_unlock(&attempt_mutex);
}

bool host_registration_in_progress(void) {
  if (!attempt_mutex_ready)
    return false;

  chiaki_mutex_lock(&attempt_mutex);
  bool running = attempt.phase == ATTEMPT_RUNNING || attempt.phase == ATTEMPT_LIB_DONE;
  chiaki_mutex_unlock(&attempt_mutex);
  return running;
}

bool host_registration_take_result(HostRegistrationResult *result, VitaChiakiHost **host,
                                   char *name, size_t name_size) {
  if (!attempt_mutex_ready || !result)
    return false;

  bool taken = false;
  chiaki_mutex_lock(&attempt_mutex);
  if (attempt.phase == ATTEMPT_RESULT_READY) {
    *result = attempt.result;
    if (host)
      *host = attempt.host;
    if (name && name_size > 0)
      snprintf(name, name_size, "%s", attempt.name);
    attempt.phase = ATTEMPT_IDLE;
    taken = true;
  }
  chiaki_mutex_unlock(&attempt_mutex);
  return taken;
}

/* Reports a result for an attempt that never reached lib. Returns 1 for host_register()'s caller.
 */
static int fail_before_start(HostRegistrationResult result, const char *reason) {
  LOGE("Pairing could not start: %s", reason);
  report_result(result, "not started");
  return 1;
}

int host_register(VitaChiakiHost *host, int pin) {
  if (!begin_attempt(host))
    return 1;
  if (!host)
    return fail_before_start(HOST_REGISTRATION_FAILED, "missing host");
  if (!host->hostname[0] || !host->discovery_state)
    return fail_before_start(HOST_REGISTRATION_UNREACHABLE,
                             "console has no hostname or is not on the network");
  PsnAccountIdSource account_id_source;
  const char *account_id_b64 = config_psn_account_id_in_use(&context.config, &account_id_source);
  if (!account_id_b64 || !account_id_b64[0])
    return fail_before_start(HOST_REGISTRATION_NO_ACCOUNT_ID, "missing PSN account id");

  ChiakiRegistInfo regist_info = {};
  regist_info.target = host->target;
  size_t account_id_size = sizeof(uint8_t[CHIAKI_PSN_ACCOUNT_ID_SIZE]);
  ChiakiErrorCode decode_err = chiaki_base64_decode(account_id_b64, strlen(account_id_b64),
                                                    regist_info.psn_account_id, &(account_id_size));
  if (decode_err != CHIAKI_ERR_SUCCESS) {
    LOGE("Failed to decode PSN account id for registration: %s", chiaki_error_string(decode_err));
    return fail_before_start(HOST_REGISTRATION_NO_ACCOUNT_ID, "undecodable PSN account id");
  }
  if (!psn_account_id_is_valid(regist_info.psn_account_id, account_id_size))
    return fail_before_start(HOST_REGISTRATION_NO_ACCOUNT_ID,
                             "PSN account id is the wrong length or all zero (not signed in)");
  LOGD("Pairing with the %s PSN account id ending ...%s",
       account_id_source == PSN_ACCOUNT_ID_SOURCE_MANUAL ? "manual" : "Vita",
       psn_account_id_fingerprint(account_id_b64));
  regist_info.psn_online_id = NULL;
  regist_info.pin = pin;
  regist_info.host = host->hostname;
  regist_info.broadcast = false;

  // Mark the attempt running before lib's thread can call regist_cb.
  chiaki_mutex_lock(&attempt_mutex);
  attempt.phase = ATTEMPT_RUNNING;
  attempt.start_us = sceKernelGetProcessTimeWide();
  chiaki_mutex_unlock(&attempt_mutex);

  ChiakiErrorCode start_err =
      chiaki_regist_start(&regist, &context.log, &regist_info, regist_cb, NULL);
  if (start_err != CHIAKI_ERR_SUCCESS) {
    LOGE("chiaki_regist_start failed: %s", chiaki_error_string(start_err));
    return fail_before_start(HOST_REGISTRATION_FAILED, "registration thread did not start");
  }
  return 0;
}

int host_wake_address(VitaChiakiHost *host, const char *address) {
  if (!host || !address || !address[0]) {
    LOGE("Missing host or address. Cannot send wakeup signal.");
    return 1;
  }
  if (!host->registered_state || !host->registered_state->rp_regist_key[0]) {
    LOGE("Missing pairing keys. Cannot send wakeup signal.");
    return 1;
  }

  char *parse_end = NULL;
  uint64_t credential = (uint64_t)strtoull(host->registered_state->rp_regist_key, &parse_end, 16);
  if (parse_end == host->registered_state->rp_regist_key || *parse_end != '\0') {
    LOGE("Invalid wake credential format");
    return 1;
  }

  bool is_ps5 = chiaki_target_is_ps5(host->target);
  LOGD("Attempting wake signal to %s (target=%s, discovery_enabled=%d)", address,
       is_ps5 ? "PS5" : "PS4", context.discovery_enabled ? 1 : 0);

  ChiakiErrorCode wake_err = chiaki_discovery_wakeup(
      &context.log, context.discovery_enabled ? &context.discovery.discovery : NULL, address,
      credential, is_ps5);
  if (wake_err != CHIAKI_ERR_SUCCESS) {
    LOGE("Wake signal failed for %s: %s", address, chiaki_error_string(wake_err));
    return 1;
  }

  LOGD("Wake signal sent successfully to %s", address);
  return 0;
}

int host_wakeup(VitaChiakiHost *host) {
  if (!host) {
    LOGE("Missing host. Cannot send wakeup signal.");
    return 1;
  }
  return host_wake_address(host, host->hostname);
}
