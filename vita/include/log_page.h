// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/*
 * The page a phone sees when the Vita sends its logs (VitaPlay 0.1.30): the pure parts, without
 * sockets or files, so they are tested natively (test/log_page_tests.c). The server is
 * log_server.c.
 *
 * Every address starts with a code of six characters drawn when the page opens, shown on the
 * Vita's screen and in its QR code: another device of the same network cannot list the logs without
 * it.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LOG_PAGE_CODE_LEN 6
#define LOG_PAGE_NAME_MAX 96
#define LOG_PAGE_ENTRIES 60 /* logs on one page; the others are behind "Older" */

typedef enum log_request_t {
  LOG_REQUEST_BAD = 0,  ///< not a GET, or cut
  LOG_REQUEST_UNKNOWN,  ///< a GET, but without the code, or for something that is not served
  LOG_REQUEST_LIST,     ///< the list of logs
  LOG_REQUEST_FILE,     ///< one log, its name in @name
} LogRequest;

/** log_page_name_ok() - Whether @name is a log's name ("vitaplay-....txt", letters, digits, dots,
 * dashes and underscores): never a path. */
bool log_page_name_ok(const char *name);

/** log_page_code() - Write LOG_PAGE_CODE_LEN characters drawn from @random into @out. */
void log_page_code(const uint8_t random[LOG_PAGE_CODE_LEN], char out[LOG_PAGE_CODE_LEN + 1]);

/** log_page_request() - What the first line of @request asks for. @page: for the list, the page
 * asked for ("?p=2"), from 0; may be NULL. */
LogRequest log_page_request(const char *request, const char *code, char *name, size_t name_size,
                            int *page);

/** log_page_count() - Pages for @logs logs, at least one. */
int log_page_count(int logs);

/** log_page_title() - "24 Dec, 19:26 · version 0.1.28" from a log's name; the name itself when it
 * has another shape. */
void log_page_title(const char *name, char *out, size_t out_size);

/** The page: its head, one entry per log, its foot. Each returns the bytes written (0 when they do
 * not fit). */
size_t log_page_head(char *out, size_t size, const char *version, int count);
size_t log_page_entry(char *out, size_t size, const char *code, const char *name, uint64_t bytes);
/** The foot leads to the @page before and after, when there is one. */
size_t log_page_foot(char *out, size_t size, const char *code, int page, int logs);
