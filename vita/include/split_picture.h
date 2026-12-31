// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/**
 * @file split_picture.h
 * @brief Where to cut a picture in two for the "Split picture" trial (VitaPlay 0.1.37,
 *        docs/design/streaming.md 22.5)
 *
 * Pure: no Vita call, tested in test/split_picture_tests.c.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

/** split_picture_at() - The offset of the slice nearest the middle of the H.264 access unit @buf
 * (Annex B), start code included; 0 when the picture is a single slice. @slices: how many it has,
 * may be NULL. */
size_t split_picture_at(const uint8_t *buf, size_t size, uint32_t *slices);
