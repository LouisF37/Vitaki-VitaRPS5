// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

#include <stdbool.h>

#include "latency_mode.h"

/* Version of the one-time "every saved latency_mode becomes Max" migration (GH #420). A config
 * whose stored marker is below this has the migration applied once; fresh installs start at it. */
#define LATENCY_MODE_MIGRATION_CURRENT 1

/** latency_policy_kbps() - The start bitrate in kbps that a latency mode asks the console for
 *  (the single source of truth for the ladder). Unknown modes get the Balanced value. */
unsigned int latency_policy_kbps(VitaChiakiLatencyMode mode);

/**
 * latency_policy_away_kbps() - The bitrate a connection over the Internet (the PSN path) starts
 * at: the step @away_bitrate names, or with VITA_AWAY_BITRATE_AUTO (or any value outside the
 * steps) three quarters of @mode's bitrate, rounded to the nearest 100 kbps, at most 10 Mbps: the
 * 15 and 20 Mbps steps are for the home network only.
 */
unsigned int latency_policy_away_kbps(VitaChiakiLatencyMode mode, int away_bitrate);

/**
 * latency_policy_start_kbps() - The bitrate a connection actually starts at: the mode's kbps on
 * the local network, latency_policy_away_kbps() on the Internet/PSN path.
 * @home_kbps: if not NULL, receives the mode's kbps on the PSN path (for the log), else 0.
 */
unsigned int latency_policy_start_kbps(VitaChiakiLatencyMode mode, bool psn_remote,
                                       int away_bitrate, unsigned int *home_kbps);

/**
 * latency_policy_migrate() - Apply the one-time Max migration.
 * @mode: the loaded latency mode; set to Max when the migration fires.
 * @marker: the persisted migration marker; raised to LATENCY_MODE_MIGRATION_CURRENT.
 * Return: true when the migration fired (caller must persist the config), false when the marker
 * was already current and @mode (the user's own choice) was left alone.
 */
bool latency_policy_migrate(VitaChiakiLatencyMode *mode, int *marker);
