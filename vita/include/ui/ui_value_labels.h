/**
 * @file ui_value_labels.h
 * @brief Words for config values and connection facts, shared by every screen that shows them
 *
 * The Settings and Profile screens and the Home detail panel (SPEC.md C04) show the same
 * values in the same words; the rules for them live here once.
 */

#pragma once

#include "config.h"
#include "host.h"
#include "ui/ui_console_status.h"

/** ui_label_resolution() - "360p", "540p", "720p" or "1080p" ("540p" for an unsupported value). */
const char *ui_label_resolution(ChiakiVideoResolutionPreset preset);

/** ui_label_fps() - "30 FPS" or "60 FPS". */
const char *ui_label_fps(ChiakiVideoFPSPreset preset);

/** ui_label_latency_mode() - The mode name with its bitrate, e.g. "Balanced · 3.5 Mbit/s". */
const char *ui_label_latency_mode(VitaChiakiLatencyMode mode);

/**
 * ui_label_away_bitrate() - The Away Bitrate value: a step's own label, or for Auto the bitrate it
 * gives with @home_mode, e.g. "Auto (~4.5 Mbps)" (a static buffer, UI thread only).
 */
const char *ui_label_away_bitrate(int away_bitrate, VitaChiakiLatencyMode home_mode);

/** ui_label_background() - "Light" or "Legacy VitaRPS5" (Light when out of range). */
const char *ui_label_background(VitaChiakiBackground background);

/** ui_label_stats() - VitaPlay 0.1.27: "Off", "Light" or "Full" (vita_stats_view()). */
const char *ui_label_stats(int view);

/** ui_label_loss_reports() - VitaPlay beta 3: "All", "Sustained only" or "None" (All when out of
 * range), the values of config.loss_reports (ChiakiLossReports). */
const char *ui_label_loss_reports(int loss_reports);

/** ui_label_theme() - "Ocean", "Ember", "Orchid", "Moss" or "Graphite" (Ocean when out of range).
 */
const char *ui_label_theme(VitaChiakiTheme theme);

/**
 * ui_connection_console_ip() - The console's address, or NULL when none is known.
 * @host: May be NULL.
 */
const char *ui_connection_console_ip(const VitaChiakiHost *host);
