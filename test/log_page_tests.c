// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for vita/src/log_page.c (VitaPlay 0.1.30): what the log page serves, and to whom.
// Run with ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "log_page.h"

#define LOG "vitaplay-2026-01-02_03-04-05-v0.1.30.txt"

/* catches: anything but a session log served (the settings file holds the pairing keys and the
 * PlayStation sign-in), whatever the path is made of. */
static void test_names(void) {
  assert(log_page_name_ok(LOG));
  assert(log_page_name_ok("vitaplay-2026-01-02_03-04-05-v0.1.30-part2.txt"));
  static const char *const NO[] = {"",
                                   "chiaki.toml",
                                   "sessions.txt",
                                   "vitaplay-.txt",
                                   "vitaplay-../chiaki.txt",
                                   "vitaplay-..%2fx.txt",
                                   "vitaplay-a\\b.txt",
                                   "vitaplay-x.txt/",
                                   "../vitaplay-x.txt",
                                   "vitaplay-x.toml"};
  for (unsigned i = 0; i < sizeof(NO) / sizeof(NO[0]); i++)
    assert(!log_page_name_ok(NO[i]));
  char longest[300];
  memset(longest, 'a', sizeof(longest) - 1);
  memcpy(longest, "vitaplay-", 9);
  memcpy(longest + sizeof(longest) - 5, ".txt", 5);
  assert(!log_page_name_ok(longest));
}

/* catches: a page given without the code of the Vita's screen. */
static void test_requests(void) {
  char name[LOG_PAGE_NAME_MAX];
  const char *code = "k7f3mp";
  assert(log_page_request("GET /k7f3mp HTTP/1.1\r\n\r\n", code, name, sizeof(name), NULL) ==
         LOG_REQUEST_LIST);
  assert(log_page_request("GET /k7f3mp/ HTTP/1.1\r\n\r\n", code, name, sizeof(name), NULL) ==
         LOG_REQUEST_LIST);
  assert(log_page_request("GET /k7f3mp?x=1 HTTP/1.1\r\n\r\n", code, name, sizeof(name), NULL) ==
         LOG_REQUEST_LIST);
  assert(log_page_request("GET /k7f3mp/" LOG " HTTP/1.1\r\n\r\n", code, name, sizeof(name), NULL) ==
         LOG_REQUEST_FILE);
  assert(strcmp(name, LOG) == 0);
  static const char *const NO[] = {"GET / HTTP/1.1\r\n\r\n",
                                   "GET /" LOG " HTTP/1.1\r\n\r\n",
                                   "GET /k7f3m HTTP/1.1\r\n\r\n",
                                   "GET /k7f3mpx HTTP/1.1\r\n\r\n",
                                   "GET /k7f3mp/chiaki.toml HTTP/1.1\r\n\r\n",
                                   "GET /k7f3mp/../chiaki.toml HTTP/1.1\r\n\r\n"};
  for (unsigned i = 0; i < sizeof(NO) / sizeof(NO[0]); i++) {
    assert(log_page_request(NO[i], code, name, sizeof(name), NULL) == LOG_REQUEST_UNKNOWN);
    assert(name[0] == '\0');
  }
  assert(log_page_request("POST /k7f3mp HTTP/1.1", code, name, sizeof(name), NULL) == LOG_REQUEST_BAD);
  assert(log_page_request("GET /k7f3mp", code, name, sizeof(name), NULL) == LOG_REQUEST_BAD);
  assert(log_page_request("", code, name, sizeof(name), NULL) == LOG_REQUEST_BAD);
  assert(log_page_request("GET / HTTP/1.1", "", name, sizeof(name), NULL) == LOG_REQUEST_BAD);
}

/* catches: a log past the eightieth never listed (until 0.1.32), a page past the last one. */
static void test_pages(void) {
  char name[LOG_PAGE_NAME_MAX], out[1024];
  const char *code = "k7f3mp";
  int page = -1;
  assert(log_page_request("GET /k7f3mp HTTP/1.1\r\n\r\n", code, name, sizeof(name), &page) ==
             LOG_REQUEST_LIST &&
         page == 0);
  assert(log_page_request("GET /k7f3mp?p=3 HTTP/1.1\r\n\r\n", code, name, sizeof(name), &page) ==
             LOG_REQUEST_LIST &&
         page == 2);
  assert(log_page_request("GET /k7f3mp?p=x HTTP/1.1\r\n\r\n", code, name, sizeof(name), &page) ==
             LOG_REQUEST_LIST &&
         page == 0);
  assert(log_page_count(0) == 1 && log_page_count(LOG_PAGE_ENTRIES) == 1);
  assert(log_page_count(LOG_PAGE_ENTRIES + 1) == 2);
  assert(log_page_foot(out, sizeof(out), code, 0, 10) == strlen(out) && !strstr(out, "href"));
  log_page_foot(out, sizeof(out), code, 0, LOG_PAGE_ENTRIES * 3);
  assert(strstr(out, "?p=2\">Older") && !strstr(out, "Newer"));
  log_page_foot(out, sizeof(out), code, 1, LOG_PAGE_ENTRIES * 3);
  assert(strstr(out, "?p=3\">Older") && strstr(out, "?p=1\">Newer"));
  log_page_foot(out, sizeof(out), code, 2, LOG_PAGE_ENTRIES * 3);
  assert(strstr(out, "?p=2\">Newer") && !strstr(out, "Older"));
}

static void test_page(void) {
  char out[4096], title[128];
  log_page_title(LOG, title, sizeof(title));
  assert(strcmp(title, "2 Jan, 03:04 \xC2\xB7 version 0.1.30") == 0);
  log_page_title("vitaplay-2026-12-24_19-26-00-v0.1.28-part2.txt", title, sizeof(title));
  assert(strcmp(title, "24 Dec, 19:26 \xC2\xB7 version 0.1.28 \xC2\xB7 part 2") == 0);
  log_page_title("vitaplay-odd.txt", title, sizeof(title));
  assert(strcmp(title, "vitaplay-odd.txt") == 0);
  assert(log_page_head(out, sizeof(out), "0.1.30", 3) == strlen(out) && strstr(out, "<h1>"));
  assert(log_page_entry(out, sizeof(out), "k7f3mp", LOG, 2621440) == strlen(out));
  assert(strstr(out, "href=\"/k7f3mp/" LOG "\"") && strstr(out, "2.5 MB"));
  /* No room: nothing counted as written. */
  assert(log_page_head(out, 100, "0.1.30", 3) == 0);
  assert(log_page_entry(out, 20, "k7f3mp", LOG, 1) == 0);
  const uint8_t random[LOG_PAGE_CODE_LEN] = {0, 1, 100, 200, 254, 255};
  char code[LOG_PAGE_CODE_LEN + 1];
  log_page_code(random, code);
  assert(strlen(code) == LOG_PAGE_CODE_LEN && !strpbrk(code, "0O1Il"));
}

int main(void) {
  test_names();
  test_requests();
  test_page();
  test_pages();
  printf("log_page_tests: all passed\n");
  return 0;
}
