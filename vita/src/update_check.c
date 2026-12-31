// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* Looks on GitHub for a newer VitaPlay and downloads it (see update_check.h).
 *
 * The repository is asked by its number, which does not change when it is renamed. Certificates are
 * checked against assets/github-ca-bundle.pem, every redirect against update_url_allowed(), and the
 * file against the SHA-256 GitHub gives. */

#include "update_check.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <curl/curl.h>
#include <openssl/evp.h>

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#include "context.h"
#include "version.h"
#include "vita_dns.h"

#define THREAD_NAME "VitaPlayUpdate"
#define THREAD_PRIORITY 176       /* below the UI thread (160) */
#define THREAD_STACK (128 * 1024) /* as PsnBackgroundRefresh: OpenSSL's handshake runs on it */
#define RELEASES_URL "https://api.github.com/repositories/1495345524/releases?per_page=1"
#define CA_BUNDLE "app0:/assets/github-ca-bundle.pem"
#define AGENT "VitaPlay/" VITAKI_FORK_VERSION_STRING
#define ANSWER_MAX (256 * 1024)
#define VPK_MAX (64 * 1024 * 1024)
#define REDIRECTS_MAX 4

typedef enum { JOB_CHECK, JOB_DOWNLOAD } Job;

typedef struct {
  char *text; /* the answer, or NULL when it goes to the file */
  size_t len;
  SceUID file;
  EVP_MD_CTX *sha;
  uint32_t expected;
  bool too_big;
  bool write_failed;
} Sink;

static SceUID s_thread = -1;
static _Atomic int s_state = UPDATE_IDLE;
static atomic_int s_percent = 0;
static atomic_bool s_cancel = false;
static Job s_job;
/* Written by the thread before it publishes s_state, read by the UI after. */
static UpdateInfo s_info;
static bool s_info_ready = false;
static const char *s_error = "";
static const char *s_folder = UPDATE_FOLDER_VITASHELL;

static const char ERROR_NETWORK[] = "GitHub did not answer. Check the Wi-Fi, then try again.";
static const char ERROR_CLOCK[] =
    "GitHub could not be trusted. Check the date and time of the Vita, then try again.";
static const char ERROR_ANSWER[] = "GitHub's answer was not understood. Try again later.";
static const char ERROR_FILE[] = "The file could not be written. Free some space on the card.";
static const char ERROR_BROKEN[] = "The file arrived damaged and was deleted. Try again.";

static size_t on_data(char *data, size_t size, size_t count, void *user) {
  Sink *sink = user;
  const size_t len = size * count;
  if (s_cancel)
    return 0;
  if (sink->file < 0) {
    if (sink->len + len >= ANSWER_MAX) {
      sink->too_big = true;
      return 0;
    }
    char *grown = realloc(sink->text, sink->len + len + 1);
    if (!grown)
      return 0;
    sink->text = grown;
    memcpy(sink->text + sink->len, data, len);
    sink->len += len;
    sink->text[sink->len] = '\0';
    return len;
  }
  if (sink->len + len > VPK_MAX) {
    sink->too_big = true;
    return 0;
  }
  if (sceIoWrite(sink->file, data, (SceSize)len) != (int)len) {
    sink->write_failed = true;
    return 0;
  }
  EVP_DigestUpdate(sink->sha, data, len);
  sink->len += len;
  if (sink->expected > 0) {
    const int percent = (int)((uint64_t)sink->len * 100u / sink->expected);
    s_percent = percent > 100 ? 100 : percent;
  }
  return len;
}

static int on_progress(void *user, curl_off_t dl_total, curl_off_t dl_now, curl_off_t ul_total,
                       curl_off_t ul_now) {
  (void)user;
  (void)dl_total;
  (void)dl_now;
  (void)ul_total;
  (void)ul_now;
  return s_cancel ? 1 : 0;
}

/* GET @url into @sink, following GitHub's own redirects only. NULL on success, else the reason. */
static const char *get(const char *first_url, Sink *sink) {
  char url[1536];
  snprintf(url, sizeof(url), "%s", first_url);
  for (int hop = 0; hop <= REDIRECTS_MAX; hop++) {
    char host[128];
    if (!update_url_allowed(url) || !update_url_host(url, host, sizeof(host))) {
      LOGE("UPDATE/GET refused: not GitHub's (hop %d)", hop);
      return ERROR_ANSWER;
    }
    CURL *curl = curl_easy_init();
    if (!curl)
      return ERROR_NETWORK;
    struct curl_slist *resolve = NULL;
    struct curl_slist *headers = curl_slist_append(NULL, "Accept: */*");
#ifdef __PSVITA__
    if (!vita_curl_add_resolve(host, 443, &resolve))
      LOGW("UPDATE/GET no address for the host (hop %d)", hop);
#endif
    if (resolve)
      curl_easy_setopt(curl, CURLOPT_RESOLVE, resolve);
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, AGENT);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 15L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1024L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 20L);
    curl_easy_setopt(curl, CURLOPT_IPRESOLVE, CURL_IPRESOLVE_V4);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 1L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, 2L);
    curl_easy_setopt(curl, CURLOPT_CAINFO, CA_BUNDLE);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_NOPROGRESS, 0L);
    curl_easy_setopt(curl, CURLOPT_XFERINFOFUNCTION, on_progress);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, sink);
    const CURLcode res = curl_easy_perform(curl);
    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    char *next = NULL;
    curl_easy_getinfo(curl, CURLINFO_REDIRECT_URL, &next);
    const bool redirect =
        res == CURLE_OK && status >= 300 && status < 400 && next && strlen(next) < sizeof(url);
    if (redirect) {
      char copy[sizeof(url)];
      snprintf(copy, sizeof(copy), "%s", next);
      snprintf(url, sizeof(url), "%s", copy);
    }
    curl_easy_cleanup(curl);
    curl_slist_free_all(headers);
    curl_slist_free_all(resolve);
    LOGD("UPDATE/GET host=%s http=%ld curl=%d bytes=%u", host, status, (int)res,
         (unsigned)sink->len);
    if (sink->write_failed)
      return ERROR_FILE;
    if (res == CURLE_PEER_FAILED_VERIFICATION || res == CURLE_SSL_CACERT_BADFILE)
      return ERROR_CLOCK;
    if (res != CURLE_OK)
      return sink->too_big ? ERROR_ANSWER : ERROR_NETWORK;
    if (redirect) {
      /* What came with the redirect is not the file. */
      if (sink->file < 0)
        sink->len = 0;
      else if (sink->len > 0)
        return ERROR_ANSWER;
      continue;
    }
    return status == 200 ? NULL : ERROR_ANSWER;
  }
  return ERROR_ANSWER;
}

static UpdateState run_check(void) {
  Sink sink = {.file = -1};
  const char *error = get(RELEASES_URL, &sink);
  UpdateState result = UPDATE_FAILED;
  if (!error) {
    UpdateInfo found;
    if (!update_info_parse(sink.text, &found)) {
      error = ERROR_ANSWER;
    } else {
      s_info = found;
      s_info_ready = true;
      const bool newer = update_version_compare(found.version, VITAKI_FORK_VERSION_STRING) > 0;
      LOGD("UPDATE/CHECK newest=%s newer=%d", found.version, newer);
      result = newer ? UPDATE_READY : UPDATE_NONE;
    }
  }
  free(sink.text);
  if (error)
    s_error = error;
  return result;
}

static bool sha_matches(EVP_MD_CTX *sha, const char *expected) {
  unsigned char digest[EVP_MAX_MD_SIZE];
  unsigned int len = 0;
  if (EVP_DigestFinal_ex(sha, digest, &len) != 1 || len != 32)
    return false;
  char hex[UPDATE_SHA_HEX_LEN];
  for (unsigned i = 0; i < len; i++)
    snprintf(hex + 2 * i, 3, "%02x", digest[i]);
  return strcmp(hex, expected) == 0;
}

/* The folder the player already keeps VPKs in; else VitaShell's, made when it is not there. */
static const char *choose_folder(void) {
  SceIoStat stat;
  memset(&stat, 0, sizeof(stat));
  if (sceIoGetstat(UPDATE_FOLDER_PLAYER, &stat) >= 0 && SCE_S_ISDIR(stat.st_mode))
    return UPDATE_FOLDER_PLAYER;
  sceIoMkdir(UPDATE_FOLDER_VITASHELL, 0777);
  return UPDATE_FOLDER_VITASHELL;
}

static UpdateState run_download(void) {
  char path[96], part[104];
  s_folder = choose_folder();
  snprintf(path, sizeof(path), "%s/VitaPlay-%s.vpk", s_folder, s_info.version);
  snprintf(part, sizeof(part), "%s.part", path);
  Sink sink = {.expected = s_info.bytes};
  sink.sha = EVP_MD_CTX_new();
  sink.file = sceIoOpen(part, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  if (!sink.sha || sink.file < 0 || EVP_DigestInit_ex(sink.sha, EVP_sha256(), NULL) != 1) {
    LOGE("UPDATE/FILE could not be opened: 0x%08x", (unsigned)sink.file);
    if (sink.file >= 0)
      sceIoClose(sink.file);
    EVP_MD_CTX_free(sink.sha);
    s_error = ERROR_FILE;
    return UPDATE_FAILED;
  }
  const char *error = get(s_info.url, &sink);
  if (sceIoClose(sink.file) < 0 && !error)
    error = ERROR_FILE;
  if (!error && s_info.bytes > 0 && sink.len != s_info.bytes)
    error = ERROR_BROKEN;
  if (!error && s_info.sha256[0] && !sha_matches(sink.sha, s_info.sha256))
    error = ERROR_BROKEN;
  EVP_MD_CTX_free(sink.sha);
  if (!error) {
    sceIoRemove(path);
    if (sceIoRename(part, path) < 0)
      error = ERROR_FILE;
  }
  if (error) {
    sceIoRemove(part);
    s_error = error;
    return UPDATE_FAILED;
  }
  LOGD("UPDATE/FILE saved bytes=%u checked=%d", (unsigned)sink.len, s_info.sha256[0] != '\0');
  return UPDATE_DOWNLOADED;
}

static int update_thread(SceSize args, void *argp) {
  (void)args;
  (void)argp;
  const UpdateState result = s_job == JOB_CHECK ? run_check() : run_download();
  if (s_cancel) {
    LOGD("UPDATE/%s given up", s_job == JOB_CHECK ? "CHECK" : "FILE");
    s_state = s_job == JOB_DOWNLOAD ? UPDATE_READY : UPDATE_IDLE;
  } else {
    s_state = result;
  }
  return 0;
}

static bool running(void) {
  return s_state == UPDATE_CHECKING || s_state == UPDATE_DOWNLOADING;
}

static bool begin(Job job, UpdateState state) {
  if (running())
    return false;
  if (s_thread >= 0) {
    /* The last thread published its state just before it ended. */
    sceKernelWaitThreadEnd(s_thread, NULL, NULL);
    sceKernelDeleteThread(s_thread);
  }
  s_job = job;
  s_cancel = false;
  s_percent = 0;
  const UpdateState before = update_check_state();
  s_state = state;
  s_thread =
      sceKernelCreateThread(THREAD_NAME, update_thread, THREAD_PRIORITY, THREAD_STACK, 0, 0, NULL);
  if (s_thread < 0 || sceKernelStartThread(s_thread, 0, NULL) < 0) {
    LOGE("UPDATE/THREAD did not start");
    if (s_thread >= 0)
      sceKernelDeleteThread(s_thread);
    s_thread = -1;
    s_state = before;
    return false;
  }
  return true;
}

bool update_check_begin(void) {
  return begin(JOB_CHECK, UPDATE_CHECKING);
}

bool update_check_download(void) {
  return s_info_ready && s_info.url[0] && begin(JOB_DOWNLOAD, UPDATE_DOWNLOADING);
}

void update_check_cancel(void) {
  if (running())
    s_cancel = true;
}

UpdateState update_check_state(void) {
  return (UpdateState)s_state;
}

const UpdateInfo *update_check_info(void) {
  return s_state >= UPDATE_READY && s_info_ready ? &s_info : NULL;
}

int update_check_percent(void) {
  return s_percent;
}

const char *update_check_folder(void) {
  return s_folder;
}

const char *update_check_error(void) {
  return s_error;
}
