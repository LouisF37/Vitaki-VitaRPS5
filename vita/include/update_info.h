// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/*
 * Reads what GitHub says about the newest VitaPlay (VitaPlay 0.1.29). Pure code, tested natively
 * (test/update_info_tests.c); the requests are in update_check.c.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define UPDATE_VERSION_LEN 16
#define UPDATE_URL_LEN 256
#define UPDATE_SHA_HEX_LEN 65
#define UPDATE_NOTES_LEN 480

typedef struct update_info_t {
  char version[UPDATE_VERSION_LEN];  ///< "0.1.30"
  char url[UPDATE_URL_LEN];          ///< of the VPK
  char sha256[UPDATE_SHA_HEX_LEN];   ///< 64 lower-case hexadecimal digits, "" when not given
  uint32_t bytes;
  char notes[UPDATE_NOTES_LEN];  ///< what it brings, in a few plain sentences; may be empty
} UpdateInfo;

/** update_version_compare() - Below, equal to or above 0 as @a is older than, the same as or newer
 * than @b ("0.1.9" is older than "0.1.28"). Text that is not three numbers is the oldest. */
int update_version_compare(const char *a, const char *b);

/** update_url_allowed() - https, and a host of GitHub's: github.com, api.github.com or a
 * subdomain of githubusercontent.com. Redirects are checked with it too. */
bool update_url_allowed(const char *url);

/** update_url_host() - The host of an https address into @host; false when there is none. */
bool update_url_host(const char *url, char *host, size_t size);

/**
 * update_info_parse() - Fill @out from GitHub's list of releases, whose first one is the newest.
 * False when it holds no VitaPlay release with a VPK. @json is not changed.
 */
bool update_info_parse(const char *json, UpdateInfo *out);
