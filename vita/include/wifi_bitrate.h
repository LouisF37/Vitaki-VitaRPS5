// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/**
 * @file wifi_bitrate.h
 * @brief The bitrates kept for each Wi-Fi (VitaPlay 0.1.37, docs/design/streaming.md 22.8)
 *
 * With "Bitrate for each Wi-Fi", the bitrates the player chose on a network come back with it. A
 * network is known by a number made from its name (route_network_id()), never by the name. Pure:
 * tested in test/wifi_bitrate_tests.c. UI thread only.
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WIFI_BITRATES_MAX 8
/** Enough for the text of a full table. */
#define WIFI_BITRATES_TEXT (WIFI_BITRATES_MAX * 24)

typedef struct wifi_bitrate_t {
  uint32_t network;
  int home; /**< VitaChiakiLatencyMode */
  int away; /**< VITA_AWAY_BITRATE_AUTO or a VitaChiakiLatencyMode */
} WifiBitrate;

/** All zeroes is an empty table. */
typedef struct wifi_bitrates_t {
  WifiBitrate kept[WIFI_BITRATES_MAX]; /**< the network used last comes first */
  int count;
  uint32_t here; /**< the network of the last call, 0 none; not kept in the file */
} WifiBitrates;

typedef enum {
  WIFI_BITRATE_SAME = 0,
  WIFI_BITRATE_KEPT,   /**< the table changed: the player's choice for this network */
  WIFI_BITRATE_BROUGHT /**< another network: *home and *away are now what was chosen on it */
} WifiBitrateStep;

/** wifi_bitrates_step() - Call it often with the network (0: none) and the bitrates of the
 * settings. */
WifiBitrateStep wifi_bitrates_step(WifiBitrates *t, uint32_t network, int *home, int *away);

/** wifi_bitrates_begin() - The option was just turned on: what is set now is the choice for this
 * network, whatever was kept before. */
void wifi_bitrates_begin(WifiBitrates *t, uint32_t network, int home, int away);

/** wifi_bitrates_format() / _parse() - The table as a text of the settings file. Format returns
 * false when there is nothing to write; parse drops what it cannot read. */
bool wifi_bitrates_format(const WifiBitrates *t, char *out, size_t size);
void wifi_bitrates_parse(WifiBitrates *t, const char *text);
