// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
#pragma once

#include <stdbool.h>

#include "latency_mode.h"

/* Version of the one-time "every saved latency_mode becomes Max" migration (GH #420). A config
 * whose stored marker is below this has the migration applied once; fresh installs start at it. */
#define LATENCY_MODE_MIGRATION_CURRENT 1

/** latency_policy_kbps() - The start bitrate in kbps that a latency mode asks the console for
 *  (the single source of truth for the ladder). Unknown modes get the lowest one. */
unsigned int latency_policy_kbps(VitaChiakiLatencyMode mode);

/** The most steps latency_policy_steps() gives. */
#define LATENCY_POLICY_STEPS_MAX 7

/** latency_policy_steps() - The bitrates offered, lowest first, in @steps (room for
 *  LATENCY_POLICY_STEPS_MAX); @with_25 adds 25 Mbit/s. Returns how many. */
int latency_policy_steps(bool with_25, VitaChiakiLatencyMode *steps);

/** latency_policy_offered() - @mode if it is offered, else the nearest one that is: what a value
 *  saved by an older VitaPlay, or 25 Mbit/s once its switch is off, becomes. */
VitaChiakiLatencyMode latency_policy_offered(VitaChiakiLatencyMode mode, bool with_25);

/** latency_policy_index() - The place of @mode among the steps offered, after
 *  latency_policy_offered(). */
int latency_policy_index(VitaChiakiLatencyMode mode, bool with_25);

/** latency_policy_lower_kbps() - The bitrate to fall back to when a link cannot carry @kbps
 *  (streaming.md 20.1): the highest step of at most half, the lowest step from under 6 Mbit/s, 0
 *  when there is nothing lower. */
unsigned int latency_policy_lower_kbps(unsigned int kbps);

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
 * latency_policy_migrate() - Apply the one-time migration of a settings file whose latency mode
 * never changed anything (GH #420; Max until 0.1.33, the default since).
 * @mode: the loaded latency mode; set to the default, 8 Mbit/s, when the migration fires.
 * @marker: the persisted migration marker; raised to LATENCY_MODE_MIGRATION_CURRENT.
 * Return: true when the migration fired (caller must persist the config), false when the marker
 * was already current and @mode (the user's own choice) was left alone.
 */
bool latency_policy_migrate(VitaChiakiLatencyMode *mode, int *marker);
