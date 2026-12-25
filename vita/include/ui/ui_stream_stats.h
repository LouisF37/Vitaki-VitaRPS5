/**
 * @file ui_stream_stats.h
 * @brief What the stream stats panel says: the FPS value rule (SPEC.md C25)
 *
 * Pure: plain numbers in, a string out, no SDK dependency, so the rule can be checked natively.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

/** Text shown when a value is missing. */
#define UI_STREAM_STATS_NA "N/A"

/**
 * ui_stream_stats_format() - Write the FPS value string of the panel.
 * @incoming_fps:   Frames per second measured coming in; 0 when none.
 * @target_fps:     Requested frame rate; 0 when none.
 * @negotiated_fps: Frame rate agreed with the console; used when @target_fps is 0.
 * @fps:            Out: "in / target", "in" alone with no target, or "N/A" with no incoming.
 * @fps_size:       Size of @fps in bytes.
 * @fps is always NUL-terminated (when its size is not 0).
 */
void ui_stream_stats_format(uint32_t incoming_fps, uint32_t target_fps, uint32_t negotiated_fps,
                            char *fps, size_t fps_size);

/**
 * ui_stream_stats_delay() - VitaPlay: the Vita delay value, "72 ms", or "N/A" for 0 (no sample).
 */
void ui_stream_stats_delay(uint32_t delay_ms, char *out, size_t out_size);

/**
 * ui_stream_stats_round_trip() - VitaPlay: the network round trip, rounded to the nearest ms
 * ("5 ms"), "<1 ms" under half a millisecond, "N/A" for 0 (no sample yet).
 */
void ui_stream_stats_round_trip(uint32_t round_trip_us, char *out, size_t out_size);

/**
 * ui_stream_stats_bitrate() - VitaPlay: "received / console target Mbit/s" with one decimal,
 * rounded ("4.6 / 5.8 Mbit/s"); "received Mbit/s" when the target is not known (0); "N/A" when
 * nothing is received.
 */
void ui_stream_stats_bitrate(uint32_t received_kbps, uint32_t target_kbps, char *out,
                             size_t out_size);

/**
 * ui_stream_stats_damaged() - VitaPlay beta 3: pictures FEC could not repair over the last minute,
 * "0 / min", "3 / min"; "N/A" while less than a minute of the stream is known (@seconds_known).
 */
void ui_stream_stats_damaged(uint32_t per_minute, uint32_t seconds_known, char *out,
                             size_t out_size);

/**
 * ui_stream_stats_wifi() - VitaPlay beta 3: the Vita's Wi-Fi signal and channel, "72 % · ch 6",
 * "72 %" when the channel is unknown (0), "N/A" when the signal is (negative). The Vita has no 5
 * GHz Wi-Fi, so the band is not said.
 */
void ui_stream_stats_wifi(int rssi_pct, uint32_t channel, char *out, size_t out_size);
