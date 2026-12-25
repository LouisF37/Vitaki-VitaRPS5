// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* Reads what GitHub says about the newest VitaPlay (see update_info.h). Pure code. */

#include "update_info.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "json_string.h"

static const char TAG_HEAD[] = "vitaplay-v";
/* tools/dev/release_pages.py writes this line into every release page. */
static const char NOTES_MARK[] = "<!-- vita: ";

static bool version_numbers(const char *text, unsigned out[3]) {
  char rest = '\0';
  return text && sscanf(text, "%4u.%4u.%6u%c", &out[0], &out[1], &out[2], &rest) == 3;
}

int update_version_compare(const char *a, const char *b) {
  unsigned na[3] = {0, 0, 0}, nb[3] = {0, 0, 0};
  const bool ok_a = version_numbers(a, na), ok_b = version_numbers(b, nb);
  if (!ok_a || !ok_b)
    return (int)ok_a - (int)ok_b;
  for (int i = 0; i < 3; i++)
    if (na[i] != nb[i])
      return na[i] < nb[i] ? -1 : 1;
  return 0;
}

bool update_url_host(const char *url, char *host, size_t size) {
  static const char HTTPS[] = "https://";
  if (!url || strncmp(url, HTTPS, sizeof(HTTPS) - 1) != 0)
    return false;
  const char *start = url + sizeof(HTTPS) - 1;
  const size_t len = strcspn(start, "/?#");
  /* A user name or a port in the address: neither is ever GitHub's. */
  if (len == 0 || len >= size || memchr(start, '@', len) || memchr(start, ':', len))
    return false;
  memcpy(host, start, len);
  host[len] = '\0';
  return true;
}

bool update_url_allowed(const char *url) {
  static const char CONTENT[] = ".githubusercontent.com";
  char host[128];
  if (!update_url_host(url, host, sizeof(host)))
    return false;
  if (strcmp(host, "github.com") == 0 || strcmp(host, "api.github.com") == 0)
    return true;
  const size_t len = strlen(host);
  return len > sizeof(CONTENT) - 1 && strcmp(host + len - (sizeof(CONTENT) - 1), CONTENT) == 0;
}

/* The last @key before @end, from @start: the fields of an asset come before its address. */
static const char *last_key_before(const char *start, const char *end, const char *key) {
  char quoted[32];
  snprintf(quoted, sizeof(quoted), "\"%s\"", key);
  const char *found = NULL;
  for (const char *at = strstr(start, quoted); at && at < end; at = strstr(at + 1, quoted))
    found = at;
  return found;
}

static bool sha_ok(const char *hex) {
  if (strlen(hex) != UPDATE_SHA_HEX_LEN - 1)
    return false;
  return strspn(hex, "0123456789abcdef") == UPDATE_SHA_HEX_LEN - 1;
}

static bool find_vpk(const char *json, UpdateInfo *out) {
  static const char KEY[] = "\"browser_download_url\"";
  const char *from = json;
  for (const char *at = strstr(json, KEY); at; at = strstr(at + 1, KEY)) {
    char url[UPDATE_URL_LEN];
    if (json_get_string(at, "browser_download_url", url, sizeof(url))) {
      const size_t len = strlen(url);
      if (len > 4 && strcmp(url + len - 4, ".vpk") == 0 && update_url_allowed(url)) {
        snprintf(out->url, sizeof(out->url), "%s", url);
        const char *size = last_key_before(from, at, "size");
        const char *value = size ? json_find_key_value(size, "size") : NULL;
        out->bytes = value ? (uint32_t)strtoul(value, NULL, 10) : 0;
        char digest[96];
        const char *sha = last_key_before(from, at, "digest");
        if (sha && json_get_string(sha, "digest", digest, sizeof(digest)) &&
            strncmp(digest, "sha256:", 7) == 0 && sha_ok(digest + 7))
          snprintf(out->sha256, sizeof(out->sha256), "%s", digest + 7);
        return true;
      }
    }
    from = at + 1;
  }
  return false;
}

/* The line made for this screen, cut at a sentence when it is too long. */
static void read_notes(const char *json, UpdateInfo *out) {
  size_t len = 0;
  if (!json_get_string_len(json, "body", &len))
    return;
  char *body = malloc(len + 1);
  if (!body)
    return;
  if (json_get_string(json, "body", body, len + 1)) {
    const char *start = strstr(body, NOTES_MARK);
    const char *end = start ? strstr(start, " -->") : NULL;
    if (end) {
      start += sizeof(NOTES_MARK) - 1;
      size_t n = end > start ? (size_t)(end - start) : 0;
      if (n >= sizeof(out->notes)) {
        n = sizeof(out->notes) - 1;
        while (n > 0 && start[n - 1] != '.')
          n--;
      }
      memcpy(out->notes, start, n);
      out->notes[n] = '\0';
    }
  }
  free(body);
}

bool update_info_parse(const char *json, UpdateInfo *out) {
  memset(out, 0, sizeof(*out));
  if (!json)
    return false;
  char tag[48];
  if (!json_get_string(json, "tag_name", tag, sizeof(tag)) ||
      strncmp(tag, TAG_HEAD, sizeof(TAG_HEAD) - 1) != 0)
    return false;
  const char *version = tag + sizeof(TAG_HEAD) - 1;
  unsigned numbers[3];
  if (!version_numbers(version, numbers) || strlen(version) >= sizeof(out->version))
    return false;
  snprintf(out->version, sizeof(out->version), "%s", version);
  if (!find_vpk(json, out))
    return false;
  read_notes(json, out);
  return true;
}
