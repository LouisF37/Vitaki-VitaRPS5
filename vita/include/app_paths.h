// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/*
 * Where VitaPlay keeps its files. VitaPlay installs next to the official VitaRPS5 (its own title
 * ID, VPLY00001) and never writes into VitaRPS5's folder: on the first launch it only reads
 * VitaRPS5's settings file once, to copy it (legacy_import.c). See docs/design/architecture.md,
 * "Identity and files".
 */
#pragma once

/* Must match VITA_TITLEID in vita/CMakeLists.txt. */
#define VITAPLAY_TITLE_ID "VPLY00001"
#define VITAPLAY_DATA_DIR "ux0:data/VitaPlay"
#define VITAPLAY_LOG_DIR "ux0:data/VitaPlay/logs"
/* VitaPlay: one line per stream for Home's Sessions page (session_history.h). */
#define VITAPLAY_SESSIONS_FILE "ux0:data/VitaPlay/sessions.txt"
/* VitaPlay 0.1.31: there while a game runs (stream_marker.h). */
#define VITAPLAY_NETWORK_FILE "ux0:data/VitaPlay/network.txt"
#define VITAPLAY_STREAM_MARKER "ux0:data/VitaPlay/in-game"

/* The official VitaRPS5's settings file, read once by the first-launch import. */
#define VITAPLAY_LEGACY_CFG_FILENAME "ux0:data/vita-chiaki/chiaki.toml"
