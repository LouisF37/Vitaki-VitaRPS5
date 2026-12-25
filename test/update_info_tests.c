// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for vita/src/update_info.c (VitaPlay 0.1.30): what is read from GitHub's list of
// releases, and which addresses are followed. Run with ./tools/native_tests.sh.

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "update_info.h"

#define SHA "db71b8afb85ff6c69dad1478a419bbb1fddb3e5e52f24ef5690fe15793f6fe0d"
#define SHA2 "5153d01e90b57bec88b56e0f97b5282786f4225f4340d2de00e277aed525e31b"
#define BASE "https://github.com/LouisF37/VitaPlay/releases/download/vitaplay-v0.1.31/"

/* The shape of GitHub's answer: the symbols come first, the notes last. */
static const char ANSWER[] =
    "[{\"url\":\"https://api.github.com/x\",\"tag_name\":\"vitaplay-v0.1.31\",\"name\":\"VitaPlay "
    "0.1.31\",\"assets\":[{\"name\":\"VitaPlay-0.1.31-symbols.elf\",\"size\":7674436,\"digest\":"
    "\"sha256:" SHA "\",\"browser_download_url\":\"" BASE "VitaPlay-0.1.31-symbols.elf\"},"
    "{\"name\":\"VitaPlay-0.1.31.vpk\",\"size\":3411605,\"digest\":\"sha256:" SHA2 "\","
    "\"browser_download_url\":\"" BASE "VitaPlay-0.1.31.vpk\"}],"
    "\"body\":\"25 December\\n\\n<!-- vita: Faster \\\"way in\\\". Fewer freezes. -->\\nNotes\"}]";

static void test_versions(void) {
  assert(update_version_compare("0.1.9", "0.1.28") < 0);
  assert(update_version_compare("0.1.31", "0.1.30") > 0);
  assert(update_version_compare("0.2.0", "0.1.99") > 0);
  assert(update_version_compare("0.1.30", "0.1.30") == 0);
  assert(update_version_compare("junk", "0.1.30") < 0);
  assert(update_version_compare("0.1.30x", "0.1.1") < 0);
}

/* catches: a redirect followed out of GitHub, or a look-alike host. */
static void test_addresses(void) {
  assert(update_url_allowed("https://github.com/a/b"));
  assert(update_url_allowed("https://release-assets.githubusercontent.com/x?y=1"));
  static const char *const NO[] = {"http://github.com/a",
                                   "https://github.com.evil.net/a",
                                   "https://evilgithubusercontent.com/a",
                                   "https://.githubusercontent.com/a",
                                   "https://github.com@evil.net/a",
                                   "https://github.com:8443/a",
                                   "https:///a",
                                   "ftp://github.com",
                                   ""};
  for (unsigned i = 0; i < sizeof(NO) / sizeof(NO[0]); i++)
    assert(!update_url_allowed(NO[i]));
  assert(!update_url_allowed(NULL));
}

/* catches: the size or the checksum of the other file taken for the VPK's. */
static void test_answer(void) {
  UpdateInfo info;
  assert(update_info_parse(ANSWER, &info));
  assert(strcmp(info.version, "0.1.31") == 0);
  assert(strcmp(info.url, BASE "VitaPlay-0.1.31.vpk") == 0);
  assert(info.bytes == 3411605 && strcmp(info.sha256, SHA2) == 0);
  assert(strcmp(info.notes, "Faster \"way in\". Fewer freezes.") == 0);

  assert(!update_info_parse("[]", &info));
  assert(!update_info_parse("{\"message\":\"API rate limit exceeded\"}", &info));
  assert(!update_info_parse("[{\"tag_name\":\"v4.2\",\"assets\":[]}]", &info));
  assert(!update_info_parse("[{\"tag_name\":\"vitaplay-v0.1.31\",\"assets\":[]}]", &info));
  assert(!update_info_parse("[{\"tag_name\":\"vitaplay-v0.1.31\",\"assets\":[{\"browser_download_"
                            "url\":\"https://evil.net/VitaPlay-0.1.31.vpk\"}]}]",
                            &info));
  assert(!update_info_parse(NULL, &info));
  /* No checksum, no notes: still an update. */
  assert(update_info_parse("[{\"tag_name\":\"vitaplay-v0.1.31\",\"assets\":[{\"size\":10,"
                           "\"browser_download_url\":\"" BASE "a.vpk\"}],\"body\":null}]",
                           &info));
  assert(info.bytes == 10 && !info.sha256[0] && !info.notes[0]);
}

/* Notes too long are cut at the end of a sentence. */
static void test_long_notes(void) {
  static char json[4096];
  int n = snprintf(json, sizeof(json),
                   "[{\"tag_name\":\"vitaplay-v0.1.31\",\"assets\":[{\"browser_download_url\":\"" BASE
                   "a.vpk\"}],\"body\":\"<!-- vita: ");
  for (int i = 0; i < 60; i++)
    n += snprintf(json + n, sizeof(json) - (size_t)n, "A sentence %02d. ", i);
  snprintf(json + n, sizeof(json) - (size_t)n, "-->\"}]");
  UpdateInfo info;
  assert(update_info_parse(json, &info));
  const size_t len = strlen(info.notes);
  assert(len > 400 && len < UPDATE_NOTES_LEN && info.notes[len - 1] == '.');
}

int main(void) {
  test_versions();
  test_addresses();
  test_answer();
  test_long_notes();
  printf("update_info_tests: all passed\n");
  return 0;
}
