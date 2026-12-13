// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

// Native tests for the first-launch import in vita/src/legacy_import.c (VitaPlay). Run with
// ./tools/native_tests.sh, or:
//   cc -std=c99 -Wall -Wextra -I vita/include test/legacy_import_tests.c \
//      vita/src/legacy_import.c -o /tmp/legacy_import_tests

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "legacy_import.h"

static int writer_calls;
static bool writer_fails;

static bool test_writer(const char *path, const char *data, size_t len) {
  writer_calls++;
  if (writer_fails)
    return false;
  FILE *fp = fopen(path, "wb");
  if (!fp)
    return false;
  bool ok = fwrite(data, 1, len, fp) == len;
  return fclose(fp) == 0 && ok;
}

static void write_file(const char *path, const char *text) {
  FILE *fp = fopen(path, "wb");
  assert(fp);
  fputs(text, fp);
  fclose(fp);
}

static char *read_file(const char *path) {
  FILE *fp = fopen(path, "rb");
  if (!fp)
    return NULL;
  static char buf[256];
  size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
  buf[n] = '\0';
  fclose(fp);
  return buf;
}

static char new_path[256];
static char new_backup[256];
static char legacy_path[256];

static void reset(void) {
  unlink(new_path);
  unlink(new_backup);
  unlink(legacy_path);
  writer_calls = 0;
  writer_fails = false;
}

/** The first launch copies the official app's settings byte for byte, and leaves the source as
 * it was: the official app must keep working unchanged. */
static void test_first_launch_copies(void) {
  reset();
  write_file(legacy_path, "[settings]\nresolution = \"540p\"\n");
  size_t bytes = 0;
  assert(legacy_import_config(new_path, legacy_path, test_writer, &bytes) == LEGACY_IMPORT_DONE);
  assert(bytes == strlen("[settings]\nresolution = \"540p\"\n"));
  assert(strcmp(read_file(new_path), "[settings]\nresolution = \"540p\"\n") == 0);
  assert(strcmp(read_file(legacy_path), "[settings]\nresolution = \"540p\"\n") == 0);
}

/** Once VitaPlay has its own file, the import never runs again, or later changes would be lost
 * to the official app's settings. */
static void test_never_overwrites_own_file(void) {
  reset();
  write_file(legacy_path, "old");
  write_file(new_path, "mine");
  assert(legacy_import_config(new_path, legacy_path, test_writer, NULL) ==
         LEGACY_IMPORT_NOT_NEEDED);
  assert(writer_calls == 0);
  assert(strcmp(read_file(new_path), "mine") == 0);
}

/** A backup left by a crashed save is VitaPlay's own data: config_writer_recover_backup() puts it
 * back, so the import must not run over it. */
static void test_backup_counts_as_own_file(void) {
  reset();
  write_file(legacy_path, "old");
  write_file(new_backup, "mine");
  assert(legacy_import_config(new_path, legacy_path, test_writer, NULL) ==
         LEGACY_IMPORT_NOT_NEEDED);
  assert(writer_calls == 0);
}

/** No official app installed: a fresh start, nothing written. */
static void test_no_source(void) {
  reset();
  assert(legacy_import_config(new_path, legacy_path, test_writer, NULL) ==
         LEGACY_IMPORT_NO_SOURCE);
  assert(writer_calls == 0);
  assert(read_file(new_path) == NULL);
}

/** A failed write is reported so the log says why the consoles are missing. */
static void test_write_failure_reported(void) {
  reset();
  write_file(legacy_path, "x");
  writer_fails = true;
  assert(legacy_import_config(new_path, legacy_path, test_writer, NULL) ==
         LEGACY_IMPORT_WRITE_FAILED);
  assert(strcmp(legacy_import_result_name(LEGACY_IMPORT_WRITE_FAILED), "write_failed") == 0);
}

int main(void) {
  const char *dir = getenv("TMPDIR");
  if (!dir || !dir[0])
    dir = "/tmp";
  snprintf(new_path, sizeof(new_path), "%s/vitaplay_import_new_%d.toml", dir, (int)getpid());
  snprintf(new_backup, sizeof(new_backup), "%s.bak", new_path);
  snprintf(legacy_path, sizeof(legacy_path), "%s/vitaplay_import_old_%d.toml", dir,
           (int)getpid());
  test_first_launch_copies();
  test_never_overwrites_own_file();
  test_backup_counts_as_own_file();
  test_no_source();
  test_write_failure_reported();
  reset();
  printf("legacy_import_tests: all passed\n");
  return 0;
}
