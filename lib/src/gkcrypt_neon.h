// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

/*
 * The two crypto operations a stream repeats for every packet, on NEON: the GMAC of a packet and the
 * AES key stream (VitaPlay 0.1.32, "Light reception"). Measured in an ARM emulator on the 0.1.30 binary:
 * 71 600 instructions for the GMAC of a full packet in OpenSSL's C code, 12 800 here; 227 000 for 4 KB of
 * key stream, 74 000 here.
 *
 * Only this file and gkcrypt_neon_asm.S know about NEON. Self-contained (no OpenSSL call), so
 * tools/arm_tests.sh runs the very same code on a PC through qemu. gkcrypt.c compares it with OpenSSL
 * before it uses it.
 */

#ifndef CHIAKI_GKCRYPT_NEON_H
#define CHIAKI_GKCRYPT_NEON_H

#include <stddef.h>
#include <stdint.h>

#if defined(__arm__) && defined(__ARM_NEON__) && defined(__ARMEL__)
#define CHIAKI_GKCRYPT_NEON 1
#else
#define CHIAKI_GKCRYPT_NEON 0
#endif

#if CHIAKI_GKCRYPT_NEON

#define GKCRYPT_NEON_SLICED_KEY_SIZE (16 + 9 * 128 + 16)

/** The key of the stream cipher, expanded and bit-sliced. */
typedef struct gkcrypt_neon_stream_key_t
{
	uint8_t sliced[GKCRYPT_NEON_SLICED_KEY_SIZE] __attribute__((aligned(16)));
} GKCryptNeonStreamKey;

/** One GMAC key: its AES round keys and its hash key. */
typedef struct gkcrypt_neon_gmac_key_t
{
	uint64_t h[2] __attribute__((aligned(16)));
	uint32_t round_keys[44];
} GKCryptNeonGmacKey;

void gkcrypt_neon_stream_key_init(GKCryptNeonStreamKey *key, const uint8_t aes_key[16]);

/**
 * Writes size bytes of key stream: AES of iv + block, iv + block + 1, ... (the iv is a little-endian
 * number). Fastest when size is a multiple of 128.
 */
void gkcrypt_neon_key_stream(const GKCryptNeonStreamKey *key, const uint8_t iv[16], uint64_t block, uint8_t *out, size_t size);

void gkcrypt_neon_gmac_key_init(GKCryptNeonGmacKey *key, const uint8_t aes_key[16]);

/** The first tag_size (at most 16) bytes of the AES-128-GCM tag of size bytes of additional data, with a 16-byte iv. */
void gkcrypt_neon_gmac(const GKCryptNeonGmacKey *key, const uint8_t iv[16], const uint8_t *data, size_t size, uint8_t *tag, size_t tag_size);

#endif

/** dst ^= src, 16 bytes at a time where the compiler has NEON. */
void gkcrypt_xor(uint8_t *restrict dst, const uint8_t *restrict src, size_t size);

#endif // CHIAKI_GKCRYPT_NEON_H
