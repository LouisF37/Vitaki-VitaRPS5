// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/* First-launch import of the VitaRPS5 settings file. See vita/include/legacy_import.h. */

#include "legacy_import.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool file_exists(const char *path) {
  FILE *fp = fopen(path, "rb");
  if (!fp)
    return false;
  fclose(fp);
  return true;
}

LegacyImportResult legacy_import_config(const char *new_path, const char *legacy_path,
                                        LegacyImportWriter writer, size_t *bytes_out) {
  if (bytes_out)
    *bytes_out = 0;
  if (!new_path || !legacy_path || !writer)
    return LEGACY_IMPORT_NOT_RUN;

  char backup[512];
  int n = snprintf(backup, sizeof(backup), "%s.bak", new_path);
  if (file_exists(new_path) || (n > 0 && (size_t)n < sizeof(backup) && file_exists(backup)))
    return LEGACY_IMPORT_NOT_NEEDED;

  FILE *fp = fopen(legacy_path, "rb");
  if (!fp)
    return LEGACY_IMPORT_NO_SOURCE;

  char *data = malloc(LEGACY_IMPORT_MAX_BYTES + 1);
  if (!data) {
    fclose(fp);
    return LEGACY_IMPORT_READ_FAILED;
  }
  size_t len = fread(data, 1, LEGACY_IMPORT_MAX_BYTES + 1, fp);
  bool read_error = ferror(fp) != 0;
  fclose(fp);
  if (read_error) {
    free(data);
    return LEGACY_IMPORT_READ_FAILED;
  }
  if (len > LEGACY_IMPORT_MAX_BYTES) {
    free(data);
    return LEGACY_IMPORT_TOO_BIG;
  }

  bool written = writer(new_path, data, len);
  free(data);
  if (!written)
    return LEGACY_IMPORT_WRITE_FAILED;
  if (bytes_out)
    *bytes_out = len;
  return LEGACY_IMPORT_DONE;
}

const char *legacy_import_result_name(LegacyImportResult result) {
  switch (result) {
    case LEGACY_IMPORT_NOT_NEEDED:
      return "not_needed";
    case LEGACY_IMPORT_NO_SOURCE:
      return "no_source";
    case LEGACY_IMPORT_DONE:
      return "done";
    case LEGACY_IMPORT_READ_FAILED:
      return "read_failed";
    case LEGACY_IMPORT_TOO_BIG:
      return "too_big";
    case LEGACY_IMPORT_WRITE_FAILED:
      return "write_failed";
    case LEGACY_IMPORT_NOT_RUN:
    default:
      return "not_run";
  }
}
