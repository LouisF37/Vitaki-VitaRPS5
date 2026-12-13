// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/*
 * First-launch import of the official VitaRPS5 settings file (consoles, pairing keys, PSN sign-in
 * and settings) into VitaPlay's own folder. The source is only read; nothing in VitaRPS5's folder
 * is changed. The copy happens once: as soon as VitaPlay has its own settings file (or the backup
 * a crashed save leaves), the import is not needed any more. The stored tokens and keys stay
 * readable because token_crypto.c derives its key from this Vita's own identity and a salt that
 * VitaPlay keeps unchanged.
 *
 * Pure stdio, no SDK: the caller passes the function that writes the new file (on the Vita,
 * config_writer_replace_file(), which never leaves a half-written file). Native test:
 * test/legacy_import_tests.c.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>

typedef enum {
  LEGACY_IMPORT_NOT_RUN = 0,
  LEGACY_IMPORT_NOT_NEEDED,   /* VitaPlay already has its settings file (or its backup) */
  LEGACY_IMPORT_NO_SOURCE,    /* no VitaRPS5 settings file on this Vita: a fresh start */
  LEGACY_IMPORT_DONE,         /* copied */
  LEGACY_IMPORT_READ_FAILED,  /* the source exists but could not be read in full */
  LEGACY_IMPORT_TOO_BIG,      /* the source is larger than LEGACY_IMPORT_MAX_BYTES */
  LEGACY_IMPORT_WRITE_FAILED, /* the new file could not be written; VitaPlay starts fresh */
} LegacyImportResult;

/* A settings file is a few kilobytes; anything past this is not one. */
#define LEGACY_IMPORT_MAX_BYTES (1024 * 1024)

typedef bool (*LegacyImportWriter)(const char *path, const char *data, size_t len);

/* Copies legacy_path to new_path with writer when new_path and new_path".bak" are both missing.
 * bytes_out (may be NULL) receives the size copied. */
LegacyImportResult legacy_import_config(const char *new_path, const char *legacy_path,
                                        LegacyImportWriter writer, size_t *bytes_out);
const char *legacy_import_result_name(LegacyImportResult result);
