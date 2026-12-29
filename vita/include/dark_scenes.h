#pragma once

/** VitaPlay 0.1.33 (docs/design/streaming.md 19.11): what is drawn over the dark parts of the
 * picture so that the small squares of a compressed night or smoke show less. The numbers are
 * written in config.toml: add at the end. */
typedef enum {
  VITA_DARK_SCENES_OFF = 0,
  VITA_DARK_SCENES_FINE_GRAIN, /**< a fine moving veil, strong on black, null on white */
  VITA_DARK_SCENES_COUNT
} VitaDarkScenes;
