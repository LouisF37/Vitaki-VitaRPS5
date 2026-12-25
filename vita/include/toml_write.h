/**
 * @file toml_write.h
 * @brief Write a text value of config.toml so that it can always be read back (VitaPlay 0.1.31)
 *
 * A console's name goes in the file as the console gives it. One quote or backslash in it made the
 * whole file unreadable: the app started again from its defaults, and its next save lost every
 * pairing. No SDK dependency (test/config_vita_tests.c).
 */

#pragma once

#include <stdio.h>

/** toml_write_string() - Write `key = "value"` and a line end, with what TOML asks to escape. */
static inline void toml_write_string(FILE *fp, const char *key, const char *value) {
  fprintf(fp, "%s = \"", key);
  for (const unsigned char *p = (const unsigned char *)value; p && *p; p++) {
    if (*p == '"' || *p == '\\')
      fprintf(fp, "\\%c", *p);
    else if (*p < 0x20 || *p == 0x7f)
      fprintf(fp, "\\u%04X", *p);
    else
      fputc(*p, fp);
  }
  fputs("\"\n", fp);
}
