// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* The page a phone sees when the Vita sends its logs (see log_page.h). Pure code. */

#include "log_page.h"

#include <stdio.h>
#include <string.h>

/* Without the characters that are read for one another (0 and O, 1, I and l). */
static const char ALPHABET[] = "abcdefghjkmnpqrstuvwxyz23456789";

bool log_page_name_ok(const char *name) {
  static const char HEAD[] = "vitaplay-";
  static const char TAIL[] = ".txt";
  if (!name)
    return false;
  const size_t len = strlen(name);
  if (len >= LOG_PAGE_NAME_MAX || len <= sizeof(HEAD) - 1 + sizeof(TAIL) - 1 ||
      strncmp(name, HEAD, sizeof(HEAD) - 1) != 0 ||
      strcmp(name + len - (sizeof(TAIL) - 1), TAIL) != 0)
    return false;
  for (const char *c = name; *c; c++) {
    const bool ok = (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') ||
                    (*c >= '0' && *c <= '9') || *c == '.' || *c == '-' || *c == '_';
    if (!ok)
      return false;
  }
  return true;
}

void log_page_code(const uint8_t random[LOG_PAGE_CODE_LEN], char out[LOG_PAGE_CODE_LEN + 1]) {
  for (int i = 0; i < LOG_PAGE_CODE_LEN; i++)
    out[i] = ALPHABET[random[i] % (sizeof(ALPHABET) - 1)];
  out[LOG_PAGE_CODE_LEN] = '\0';
}

int log_page_count(int logs) {
  return logs > LOG_PAGE_ENTRIES ? (logs + LOG_PAGE_ENTRIES - 1) / LOG_PAGE_ENTRIES : 1;
}

/* "?p=2" right after the path: 1. Anything else is the first page. */
static int page_asked(const char *query) {
  if (strncmp(query, "?p=", 3) != 0)
    return 0;
  int page = 0;
  for (const char *c = query + 3; *c >= '0' && *c <= '9' && page < 10000; c++)
    page = page * 10 + (*c - '0');
  return page > 0 ? page - 1 : 0;
}

LogRequest log_page_request(const char *request, const char *code, char *name, size_t name_size,
                            int *page) {
  if (name && name_size > 0)
    name[0] = '\0';
  if (page)
    *page = 0;
  if (!request || !code || !code[0] || strncmp(request, "GET /", 5) != 0)
    return LOG_REQUEST_BAD;
  const char *path = request + 5;
  const char *end = strpbrk(path, " ?\r\n");
  if (!end)
    return LOG_REQUEST_BAD;
  const size_t code_len = strlen(code);
  const size_t len = (size_t)(end - path);
  if (len < code_len || strncmp(path, code, code_len) != 0)
    return LOG_REQUEST_UNKNOWN;
  if (len == code_len || (len == code_len + 1 && path[code_len] == '/')) {
    if (page)
      *page = page_asked(end);
    return LOG_REQUEST_LIST;
  }
  if (path[code_len] != '/')
    return LOG_REQUEST_UNKNOWN;
  const char *file = path + code_len + 1;
  const size_t file_len = (size_t)(end - file);
  if (!name || file_len >= name_size)
    return LOG_REQUEST_UNKNOWN;
  memcpy(name, file, file_len);
  name[file_len] = '\0';
  if (!log_page_name_ok(name)) {
    name[0] = '\0';
    return LOG_REQUEST_UNKNOWN;
  }
  return LOG_REQUEST_FILE;
}

void log_page_title(const char *name, char *out, size_t out_size) {
  static const char *const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                       "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  unsigned year, month, day, hour, minute, second;
  char version[32] = "";
  if (sscanf(name, "vitaplay-%4u-%2u-%2u_%2u-%2u-%2u-v%31[0-9.]", &year, &month, &day, &hour,
             &minute, &second, version) < 6 ||
      month < 1 || month > 12) {
    snprintf(out, out_size, "%s", name);
    return;
  }
  /* "0.1.30." when the name ends right after the version: the dot is ".txt"'s. */
  const size_t len = strlen(version);
  if (len > 0 && version[len - 1] == '.')
    version[len - 1] = '\0';
  const char *part = strstr(name, "-part");
  unsigned number = 0;
  if (part)
    sscanf(part, "-part%3u", &number);
  int n = snprintf(out, out_size, "%u %s, %02u:%02u", day, MONTHS[month - 1], hour, minute);
  if (version[0] && n > 0 && (size_t)n < out_size)
    n += snprintf(out + n, out_size - (size_t)n, " \xC2\xB7 version %s", version);
  if (number > 1 && n > 0 && (size_t)n < out_size)
    snprintf(out + n, out_size - (size_t)n, " \xC2\xB7 part %u", number);
}

static size_t fits(int written, size_t size) {
  return written > 0 && (size_t)written < size ? (size_t)written : 0;
}

size_t log_page_head(char *out, size_t size, const char *version, int count) {
  static const char STYLE[] =
      "body{margin:0;background:#0b0f16;color:#fff;font:17px -apple-system,system-ui,sans-serif}"
      "main{max-width:640px;margin:0 auto;padding:24px 16px}"
      "h1{font-size:24px;margin:0 0 4px}p{color:#b3bdd2;margin:0 0 20px;line-height:1.45}"
      "a{display:flex;justify-content:space-between;gap:12px;padding:16px;margin:0 0 8px;"
      "border-radius:12px;background:#161b24;color:#fff;text-decoration:none}"
      "a:active{background:#232b38}span{color:#b3bdd2;white-space:nowrap}";
  return fits(snprintf(out, size,
                       "<!doctype html><html lang=\"en\"><head><meta charset=\"utf-8\">"
                       "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
                       "<title>VitaPlay logs</title><style>%s</style></head><body><main>"
                       "<h1>VitaPlay logs</h1><p>%s</p><!-- %s -->",
                       STYLE,
                       count > 0 ? "The newest first. Touch one to save it."
                                 : "No log yet: turn on Session log, play, then come back.",
                       version ? version : ""),
              size);
}

size_t log_page_entry(char *out, size_t size, const char *code, const char *name, uint64_t bytes) {
  char title[LOG_PAGE_NAME_MAX];
  log_page_title(name, title, sizeof(title));
  char weight[24];
  const unsigned kb = (unsigned)((bytes + 1023) / 1024);
  if (kb >= 1024)
    snprintf(weight, sizeof(weight), "%u.%u MB", kb / 1024, kb % 1024 * 10 / 1024);
  else
    snprintf(weight, sizeof(weight), "%u KB", kb);
  return fits(snprintf(out, size, "<a href=\"/%s/%s\" download=\"%s\">%s<span>%s</span></a>", code,
                       name, name, title, weight),
              size);
}

size_t log_page_foot(char *out, size_t size, const char *code, int page, int logs) {
  const int pages = log_page_count(logs);
  size_t used = 0;
  if (pages > 1) {
    used = fits(snprintf(out, size, "<p>Page %d of %d, %d logs</p>", page + 1, pages, logs), size);
    if (page > 0)
      used +=
          fits(snprintf(out + used, size - used, "<a href=\"/%s?p=%d\">Newer logs</a>", code, page),
               size - used);
    if (page + 1 < pages)
      used += fits(
          snprintf(out + used, size - used, "<a href=\"/%s?p=%d\">Older logs</a>", code, page + 2),
          size - used);
  }
  return used + fits(snprintf(out + used, size - used, "</main></body></html>"), size - used);
}
