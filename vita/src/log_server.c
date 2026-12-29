// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* The logs, sent to a phone's browser (see log_server.h). One connection at a time: the page is a
 * list and files of a few hundred kilobytes. */

#include "log_server.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>

#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/netctl.h>

#include <chiaki/random.h>
#include <chiaki/sock.h>

#include "app_paths.h"
#include "context.h"
#include "log_page.h"
#include "version.h"

#define THREAD_NAME "VitaPlayLogServer"
#define THREAD_PRIORITY 176 /* below the UI thread (160) */
#define THREAD_STACK (64 * 1024)
#define POLL_MS 200
/* A phone that says nothing for this long is dropped. */
#define CLIENT_LIMIT_US (5 * 1000 * 1000ULL)
#define REQUEST_MAX 2048
#define CHUNK (16 * 1024)
#define PAGE_MAX (32 * 1024)
#define FILES_STEP 128
#define FILES_MAX 4096 /* years of games */

typedef struct {
  char name[LOG_PAGE_NAME_MAX];
  uint64_t bytes;
} LogFile;

static _Atomic int s_state = LOG_SERVER_OFF;
static atomic_bool s_stop = false;
static atomic_int s_sent = 0;
static SceUID s_thread = -1;
static chiaki_socket_t s_listen = CHIAKI_INVALID_SOCKET;
static char s_url[LOG_SERVER_URL_MAX] = "";
static char s_code[LOG_PAGE_CODE_LEN + 1] = "";

/* Waits until @sock can be read or written, or the server stops, or CLIENT_LIMIT_US. */
static bool wait_ready(chiaki_socket_t sock, bool to_write) {
  const uint64_t start = sceKernelGetProcessTimeWide();
  while (!s_stop && sceKernelGetProcessTimeWide() - start < CLIENT_LIMIT_US) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(sock, &fds);
    struct timeval tv = {.tv_sec = 0, .tv_usec = POLL_MS * 1000};
    const int ready = select(sock + 1, to_write ? NULL : &fds, to_write ? &fds : NULL, NULL, &tv);
    if (ready > 0)
      return true;
    if (ready < 0)
      return false;
  }
  return false;
}

static bool send_all(chiaki_socket_t sock, const void *data, size_t len) {
  const uint8_t *at = data;
  while (len > 0) {
    if (!wait_ready(sock, true))
      return false;
    const ssize_t n = send(sock, at, len, 0);
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
      continue;
    if (n <= 0)
      return false;
    at += n;
    len -= (size_t)n;
  }
  return true;
}

static bool send_text(chiaki_socket_t sock, const char *status, const char *type, const char *body,
                      size_t len) {
  char head[256];
  const int n = snprintf(head, sizeof(head),
                         "HTTP/1.1 %s\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %u\r\n"
                         "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
                         status, type, (unsigned)len);
  return n > 0 && send_all(sock, head, (size_t)n) && send_all(sock, body, len);
}

/* The newest first: the names start with the date. */
static int by_name_down(const void *a, const void *b) {
  return strcmp(((const LogFile *)b)->name, ((const LogFile *)a)->name);
}

/* Every log of the folder, to be freed; NULL when there is none. */
static LogFile *list_files(int *count) {
  *count = 0;
  const SceUID dir = sceIoDopen(VITAPLAY_LOG_DIR);
  if (dir < 0)
    return NULL;
  LogFile *files = NULL;
  int room = 0;
  SceIoDirent entry;
  memset(&entry, 0, sizeof(entry));
  while (*count < FILES_MAX && sceIoDread(dir, &entry) > 0) {
    if (SCE_S_ISREG(entry.d_stat.st_mode) && log_page_name_ok(entry.d_name)) {
      if (*count == room) {
        LogFile *more = realloc(files, sizeof(LogFile) * (size_t)(room + FILES_STEP));
        if (!more)
          break;
        files = more;
        room += FILES_STEP;
      }
      LogFile *file = &files[(*count)++];
      snprintf(file->name, sizeof(file->name), "%s", entry.d_name);
      file->bytes = (uint64_t)entry.d_stat.st_size;
    }
    memset(&entry, 0, sizeof(entry));
  }
  sceIoDclose(dir);
  if (*count > 0)
    qsort(files, (size_t)*count, sizeof(files[0]), by_name_down);
  return files;
}

static void answer_list(chiaki_socket_t sock, int page) {
  int count = 0;
  LogFile *files = list_files(&count);
  char *text = malloc(PAGE_MAX);
  if (text) {
    if (page >= log_page_count(count))
      page = log_page_count(count) - 1;
    const int first = page * LOG_PAGE_ENTRIES;
    size_t len = log_page_head(text, PAGE_MAX, VITAKI_FORK_VERSION_STRING, count);
    for (int i = first; i < count && i < first + LOG_PAGE_ENTRIES; i++)
      len += log_page_entry(text + len, PAGE_MAX - len, s_code, files[i].name, files[i].bytes);
    len += log_page_foot(text + len, PAGE_MAX - len, s_code, page, count);
    send_text(sock, "200 OK", "text/html", text, len);
    LOGD("LOGS/PAGE logs=%d page=%d", count, page + 1);
  }
  free(text);
  free(files);
}

static void answer_file(chiaki_socket_t sock, const char *name) {
  static const char GONE[] = "This log is not on the Vita any more.";
  char path[sizeof(VITAPLAY_LOG_DIR) + 1 + LOG_PAGE_NAME_MAX];
  snprintf(path, sizeof(path), "%s/%s", VITAPLAY_LOG_DIR, name);
  const SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
  uint8_t *chunk = fd >= 0 ? malloc(CHUNK) : NULL;
  if (!chunk) {
    LOGW("LOGS/PAGE a log could not be opened: 0x%08x", (unsigned)fd);
    if (fd >= 0)
      sceIoClose(fd);
    send_text(sock, "404 Not Found", "text/plain", GONE, sizeof(GONE) - 1);
    return;
  }
  /* The log of this launch keeps growing: send what it holds now, no more. */
  const SceOff size = sceIoLseek(fd, 0, SCE_SEEK_END);
  sceIoLseek(fd, 0, SCE_SEEK_SET);
  char head[320];
  const int n =
      snprintf(head, sizeof(head),
               "HTTP/1.1 200 OK\r\nContent-Type: text/plain; charset=utf-8\r\n"
               "Content-Length: %u\r\nContent-Disposition: attachment; filename=\"%s\"\r\n"
               "Cache-Control: no-store\r\nConnection: close\r\n\r\n",
               (unsigned)size, name);
  bool ok = n > 0 && send_all(sock, head, (size_t)n);
  SceOff left = size;
  while (ok && left > 0) {
    const int got = sceIoRead(fd, chunk, (SceSize)(left < CHUNK ? left : CHUNK));
    ok = got > 0 && send_all(sock, chunk, (size_t)got);
    left -= got;
  }
  sceIoClose(fd);
  free(chunk);
  if (ok)
    s_sent++;
  LOGD("LOGS/PAGE sent=%d kb=%u", ok, (unsigned)(size / 1024));
}

static void answer(chiaki_socket_t sock) {
  char request[REQUEST_MAX];
  size_t len = 0;
  while (len + 1 < sizeof(request)) {
    if (!wait_ready(sock, false))
      return;
    const ssize_t n = recv(sock, request + len, sizeof(request) - 1 - len, 0);
    if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
      continue;
    if (n <= 0)
      return;
    len += (size_t)n;
    request[len] = '\0';
    if (strstr(request, "\r\n\r\n"))
      break;
  }
  request[len] = '\0';
  char name[LOG_PAGE_NAME_MAX];
  static const char NO[] = "Scan the code on the Vita's screen again.";
  int page = 0;
  switch (log_page_request(request, s_code, name, sizeof(name), &page)) {
    case LOG_REQUEST_LIST:
      answer_list(sock, page);
      break;
    case LOG_REQUEST_FILE:
      answer_file(sock, name);
      break;
    case LOG_REQUEST_UNKNOWN:
      send_text(sock, "404 Not Found", "text/plain", NO, sizeof(NO) - 1);
      break;
    default:
      send_text(sock, "400 Bad Request", "text/plain", NO, sizeof(NO) - 1);
      break;
  }
}

static int server_thread(SceSize args, void *argp) {
  (void)args;
  (void)argp;
  while (!s_stop) {
    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(s_listen, &fds);
    struct timeval tv = {.tv_sec = 0, .tv_usec = POLL_MS * 1000};
    if (select(s_listen + 1, &fds, NULL, NULL, &tv) <= 0)
      continue;
    const chiaki_socket_t client = accept(s_listen, NULL, NULL);
    if (CHIAKI_SOCKET_IS_INVALID(client))
      continue;
    if (chiaki_socket_set_nonblock(client, true) == CHIAKI_ERR_SUCCESS)
      answer(client);
    shutdown(client, SHUT_RDWR);
    CHIAKI_SOCKET_CLOSE(client);
  }
  CHIAKI_SOCKET_CLOSE(s_listen);
  s_listen = CHIAKI_INVALID_SOCKET;
  return 0;
}

/* The thread of the last run ends by itself; it is joined here, before the next one. */
static void join_last(void) {
  if (s_thread < 0)
    return;
  s_stop = true;
  sceKernelWaitThreadEnd(s_thread, NULL, NULL);
  sceKernelDeleteThread(s_thread);
  s_thread = -1;
}

static bool open_port(void) {
  s_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (CHIAKI_SOCKET_IS_INVALID(s_listen))
    return false;
  const int yes = 1;
  setsockopt(s_listen, SOL_SOCKET, SO_REUSEADDR, (const void *)&yes, sizeof(yes));
  struct sockaddr_in here;
  memset(&here, 0, sizeof(here));
  here.sin_family = AF_INET;
  here.sin_port = htons(LOG_SERVER_PORT);
  here.sin_addr.s_addr = htonl(INADDR_ANY);
  if (bind(s_listen, (struct sockaddr *)&here, sizeof(here)) < 0 || listen(s_listen, 4) < 0) {
    LOGE("LOGS/PAGE port %d could not be opened: errno %d", LOG_SERVER_PORT, errno);
    CHIAKI_SOCKET_CLOSE(s_listen);
    s_listen = CHIAKI_INVALID_SOCKET;
    return false;
  }
  return true;
}

LogServerState log_server_start(void) {
  join_last();
  s_sent = 0;
  s_url[0] = '\0';
  SceNetCtlInfo info;
  memset(&info, 0, sizeof(info));
  if (sceNetCtlInetGetInfo(SCE_NETCTL_INFO_GET_IP_ADDRESS, &info) < 0 || !info.ip_address[0]) {
    s_state = LOG_SERVER_NO_WIFI;
    return LOG_SERVER_NO_WIFI;
  }
  uint8_t random[LOG_PAGE_CODE_LEN];
  if (chiaki_random_bytes_crypt(random, sizeof(random)) != CHIAKI_ERR_SUCCESS || !open_port()) {
    s_state = LOG_SERVER_FAILED;
    return LOG_SERVER_FAILED;
  }
  log_page_code(random, s_code);
  s_stop = false;
  s_thread =
      sceKernelCreateThread(THREAD_NAME, server_thread, THREAD_PRIORITY, THREAD_STACK, 0, 0, NULL);
  if (s_thread < 0 || sceKernelStartThread(s_thread, 0, NULL) < 0) {
    LOGE("LOGS/PAGE the thread did not start");
    if (s_thread >= 0)
      sceKernelDeleteThread(s_thread);
    s_thread = -1;
    CHIAKI_SOCKET_CLOSE(s_listen);
    s_listen = CHIAKI_INVALID_SOCKET;
    s_state = LOG_SERVER_FAILED;
    return LOG_SERVER_FAILED;
  }
  snprintf(s_url, sizeof(s_url), "http://%s:%d/%s", info.ip_address, LOG_SERVER_PORT, s_code);
  s_state = LOG_SERVER_OPEN;
  LOGD("LOGS/PAGE open");
  return LOG_SERVER_OPEN;
}

void log_server_stop(void) {
  if (s_state == LOG_SERVER_OPEN)
    LOGD("LOGS/PAGE closed sent=%d", (int)s_sent);
  s_stop = true;
  s_state = LOG_SERVER_OFF;
  s_url[0] = '\0';
}

LogServerState log_server_state(void) {
  return (LogServerState)s_state;
}

const char *log_server_url(void) {
  return s_url;
}

int log_server_sent(void) {
  return s_sent;
}
