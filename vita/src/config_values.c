#include <string.h>
#include <psp2/registrymgr.h>

#include "config_internal.h"

ChiakiVideoResolutionPreset parse_resolution_preset(const char *preset) {
  if (!preset)
    return CHIAKI_VIDEO_RESOLUTION_PRESET_540p;
  if (strcmp(preset, "360p") == 0)
    return CHIAKI_VIDEO_RESOLUTION_PRESET_360p;
  if (strcmp(preset, "720p") == 0)
    return CHIAKI_VIDEO_RESOLUTION_PRESET_720p;
  if (strcmp(preset, "1080p") == 0)
    return CHIAKI_VIDEO_RESOLUTION_PRESET_1080p;
  return CHIAKI_VIDEO_RESOLUTION_PRESET_540p;
}

VitaChiakiLatencyMode parse_latency_mode(const char *mode) {
  if (!mode)
    return VITA_LATENCY_MODE_MAX_PLUS;
  if (strcmp(mode, "ultra_low") == 0)
    return VITA_LATENCY_MODE_ULTRA_LOW;
  if (strcmp(mode, "low") == 0)
    return VITA_LATENCY_MODE_LOW;
  if (strcmp(mode, "high") == 0)
    return VITA_LATENCY_MODE_HIGH;
  if (strcmp(mode, "max") == 0)
    return VITA_LATENCY_MODE_MAX;
  if (strcmp(mode, "max_plus") == 0)
    return VITA_LATENCY_MODE_MAX_PLUS;
  if (strcmp(mode, "extreme") == 0)
    return VITA_LATENCY_MODE_EXTREME;
  if (strcmp(mode, "extreme_15") == 0)
    return VITA_LATENCY_MODE_EXTREME_15;
  if (strcmp(mode, "extreme_20") == 0)
    return VITA_LATENCY_MODE_EXTREME_20;
  if (strcmp(mode, "extreme_25") == 0)
    return VITA_LATENCY_MODE_EXTREME_25;
  if (strcmp(mode, "balanced") == 0)
    return VITA_LATENCY_MODE_BALANCED;
  return VITA_LATENCY_MODE_MAX_PLUS;
}

const char *serialize_latency_mode(VitaChiakiLatencyMode mode) {
  switch (mode) {
    case VITA_LATENCY_MODE_ULTRA_LOW:
      return "ultra_low";
    case VITA_LATENCY_MODE_LOW:
      return "low";
    case VITA_LATENCY_MODE_HIGH:
      return "high";
    case VITA_LATENCY_MODE_MAX:
      return "max";
    case VITA_LATENCY_MODE_MAX_PLUS:
      return "max_plus";
    case VITA_LATENCY_MODE_EXTREME:
      return "extreme";
    case VITA_LATENCY_MODE_EXTREME_15:
      return "extreme_15";
    case VITA_LATENCY_MODE_EXTREME_20:
      return "extreme_20";
    case VITA_LATENCY_MODE_EXTREME_25:
      return "extreme_25";
    case VITA_LATENCY_MODE_BALANCED:
    default:
      return "balanced";
  }
}

#define AWAY_BITRATE_AUTO_KEY "auto"

int parse_away_bitrate_value(const char *value) {
  if (!value || strcmp(value, AWAY_BITRATE_AUTO_KEY) == 0)
    return VITA_AWAY_BITRATE_AUTO;
  /* parse_latency_mode() maps unknown text to the default: accept only a key that round-trips. */
  VitaChiakiLatencyMode mode = parse_latency_mode(value);
  if (strcmp(serialize_latency_mode(mode), value) != 0 || mode >= VITA_AWAY_BITRATE_COUNT)
    return VITA_AWAY_BITRATE_AUTO;
  return (int)mode;
}

const char *serialize_away_bitrate(int away_bitrate) {
  if (away_bitrate < 0 || away_bitrate >= VITA_AWAY_BITRATE_COUNT)
    return AWAY_BITRATE_AUTO_KEY;
  return serialize_latency_mode((VitaChiakiLatencyMode)away_bitrate);
}

bool get_circle_btn_confirm_default(void) {
  // Check system settings to see if circle should be select instead of cross.
  int button_assign = -1;
  int ret = sceRegMgrGetKeyInt("/CONFIG/SYSTEM", "button_assign", &button_assign);
  if (ret < 0)
    return false;
  // 0 => circle select; 1 => cross select.
  return (button_assign == 0);
}

const char *serialize_resolution_preset(ChiakiVideoResolutionPreset preset) {
  switch (preset) {
    case CHIAKI_VIDEO_RESOLUTION_PRESET_360p:
      return "360p";
    case CHIAKI_VIDEO_RESOLUTION_PRESET_720p:
      return "720p";
    case CHIAKI_VIDEO_RESOLUTION_PRESET_1080p:
      return "1080p";
    case CHIAKI_VIDEO_RESOLUTION_PRESET_540p:
    default:
      return "540p";
  }
}

static const char *const BACKGROUND_SCENE_KEYS[VITA_BACKGROUND_COUNT] = {
    [VITA_BACKGROUND_LUMIERE] = "light",
    [VITA_BACKGROUND_LEGACY] = "legacy",
};

VitaChiakiBackground parse_background_scene(const char *value) {
  if (value) {
    for (int i = 0; i < VITA_BACKGROUND_COUNT; i++)
      if (strcmp(value, BACKGROUND_SCENE_KEYS[i]) == 0)
        return (VitaChiakiBackground)i;
  }
  return VITA_BACKGROUND_LUMIERE;
}

const char *serialize_background_scene(VitaChiakiBackground background) {
  if ((int)background < 0 || background >= VITA_BACKGROUND_COUNT)
    background = VITA_BACKGROUND_LUMIERE;
  return BACKGROUND_SCENE_KEYS[background];
}
