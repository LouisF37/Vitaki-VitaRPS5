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

/** ui_label_fps() - "30 fps" or "60 fps". */
const char *ui_label_fps(ChiakiVideoFPSPreset preset);

/** ui_label_latency_mode() - A step of Bitrate at home: "3.5 Mbit/s". */
const char *ui_label_latency_mode(VitaChiakiLatencyMode mode);

/** ui_label_display_mode() - A VitaDisplayMode: "Smooth", "Lowest latency" or "As VitaRPS5" (the
 * mode the settings called Current until 0.1.28). The same words on every screen. */
const char *ui_label_display_mode(int display_mode);

/**
 * ui_label_away_bitrate() - The Bitrate away value: a step's own label, or for Auto the bitrate it
 * gives with @home_mode, e.g. "Auto · 4.5 Mbit/s" (a static buffer, UI thread only).
 */
const char *ui_label_away_bitrate(int away_bitrate, VitaChiakiLatencyMode home_mode);

/** ui_label_background() - "Light" or "Legacy VitaRPS5" (Light when out of range). */
const char *ui_label_background(VitaChiakiBackground background);

/** ui_label_stats() - VitaPlay 0.1.27: "Off", "Light" or "Full" (vita_stats_view()). */
const char *ui_label_stats(int view);

/** ui_label_loss_reports() - VitaPlay beta 3: "All", "Sustained only" or "None" (All when out of
 * range), the values of config.loss_reports (ChiakiLossReports). */
const char *ui_label_loss_reports(int loss_reports);

/** ui_late_draw_choice() / ui_label_late_draw() - VitaPlay 0.1.33: Smooth late draw and the direct
 * display as one choice, 0 "Off", 1 "On" or 2 "Direct". */
int ui_late_draw_choice(const VitaChiakiConfig *cfg);
const char *ui_label_late_draw(int choice);

/** ui_label_dark_scenes() - A VitaDarkScenes: "Off" or "Fine grain". */
const char *ui_label_dark_scenes(int dark_scenes);

/** ui_label_theme() - "Ocean", "Ember", "Orchid", "Moss" or "Graphite" (Ocean when out of range).
 */
const char *ui_label_theme(VitaChiakiTheme theme);
