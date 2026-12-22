#pragma once

#include <tomlc99/toml.h>

#include "config.h"

typedef enum migration_source_t {
  MIGRATION_SOURCE_NONE = 0,
  MIGRATION_SOURCE_LEGACY_SECTION,
  MIGRATION_SOURCE_ROOT
} MigrationSource;

ChiakiVideoResolutionPreset parse_resolution_preset(const char *preset);
VitaChiakiLatencyMode parse_latency_mode(const char *mode);
const char *serialize_latency_mode(VitaChiakiLatencyMode mode);
/** "light" or "legacy"; anything else (the removed "halo", "swell", "crest") -> Light. */
VitaChiakiBackground parse_background_scene(const char *value);
const char *serialize_background_scene(VitaChiakiBackground background);
/** "auto" -> VITA_AWAY_BITRATE_AUTO, a Latency Mode key -> that step; anything else -> Auto. */
int parse_away_bitrate_value(const char *value);
/** VITA_AWAY_BITRATE_AUTO -> "auto", a step -> its Latency Mode key (Auto when out of range). */
const char *serialize_away_bitrate(int away_bitrate);
bool get_circle_btn_confirm_default(void);
const char *serialize_resolution_preset(ChiakiVideoResolutionPreset preset);

bool config_fix_legacy_queue_depth(void);
bool parse_bool_setting_with_migration(toml_table_t *settings, toml_table_t *parsed,
                                       const char *key, bool default_value, bool *out_value,
                                       MigrationSource *out_source);
void apply_migration_source(MigrationSource source, bool *migrated_legacy_settings,
                            bool *migrated_root_settings);
void parse_resolution_with_migration(VitaChiakiConfig *cfg, toml_table_t *settings,
                                     toml_table_t *parsed, bool *migrated_legacy_settings,
                                     bool *migrated_root_settings);
void parse_fps_with_migration(VitaChiakiConfig *cfg, toml_table_t *settings, toml_table_t *parsed,
                              bool *migrated_legacy_settings, bool *migrated_root_settings);
void parse_latency_mode_with_migration(VitaChiakiConfig *cfg, toml_table_t *settings,
                                       toml_table_t *parsed, bool *migrated_legacy_settings,
                                       bool *migrated_root_settings);
