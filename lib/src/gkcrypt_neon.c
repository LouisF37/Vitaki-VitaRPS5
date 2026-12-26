// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include "gkcrypt_neon.h"

#include <string.h>

#if CHIAKI_GKCRYPT_NEON

#include <arm_neon.h>

// gkcrypt_neon_asm.S
extern void chiaki_neon_gcm_init(uint64_t table[2], const uint64_t h[2]);
extern void chiaki_neon_gcm_ghash(uint64_t xi[2], const uint64_t table[2], const uint8_t *data, size_t size);
extern void chiaki_neon_bsaes_key(uint8_t *sliced, const uint32_t round_keys[44]);
extern void chiaki_neon_bsaes_encrypt(uint8_t *blocks, size_t groups, const uint8_t *sliced);

#define BLOCK_SIZE 16
#define GROUP_SIZE 128 // the bit-sliced cipher works on 8 blocks at once

static const uint8_t aes_sbox[256] = {
	0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76,
	0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0,
	0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
	0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75,
	0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84,
	0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
	0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
	0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2,
	0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
	0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb,
	0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
	0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
	0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a,
	0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
	0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
	0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16,
};

static inline uint32_t load_be32(const uint8_t *p)
{
	uint32_t v;
	memcpy(&v, p, sizeof(v));
	return __builtin_bswap32(v);
}

static inline uint64_t load_be64(const uint8_t *p)
{
	uint64_t v;
	memcpy(&v, p, sizeof(v));
	return __builtin_bswap64(v);
}

static inline uint32_t rotr(uint32_t v, unsigned n)
{
	return (v >> n) | (v << (32 - n));
}

/** The four bytes of a column after ShiftRows and SubBytes, taken from the columns a, b, c, d (big-endian words). */
static inline uint32_t sub_shift(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
	return ((uint32_t)aes_sbox[a >> 24] << 24) | ((uint32_t)aes_sbox[(b >> 16) & 0xff] << 16)
		| ((uint32_t)aes_sbox[(c >> 8) & 0xff] << 8) | aes_sbox[d & 0xff];
}

/** MixColumns of one column. */
static inline uint32_t mix_column(uint32_t w)
{
	uint32_t twice = ((w & 0x7f7f7f7fu) << 1) ^ (((w >> 7) & 0x01010101u) * 0x1b);
	uint32_t with_next = rotr(w ^ twice, 24); // the next byte, three times: 2 * b ^ b
	return twice ^ with_next ^ rotr(w, 16) ^ rotr(w, 8);
}

/** AES-128 key schedule as big-endian words, the form OpenSSL's bit-sliced code takes. */
static void aes128_expand(uint32_t rk[44], const uint8_t key[16])
{
	uint32_t rcon = 0x01000000u;
	for(int i = 0; i < 4; i++)
		rk[i] = load_be32(key + 4 * i);
	for(int i = 4; i < 44; i++)
	{
		uint32_t t = rk[i - 1];
		if(i % 4 == 0)
		{
			t = rotr(t, 24); // RotWord
			t = sub_shift(t, t, t, t) ^ rcon; // SubWord, Rcon
			rcon = (rcon << 1) ^ ((rcon >> 31) * 0x1b000000u);
		}
		rk[i] = rk[i - 4] ^ t;
	}
}

/** One block, in plain C: a packet needs a single one (the bit-sliced code always does eight). */
static void aes128_block(const uint32_t rk[44], const uint8_t in[16], uint8_t out[16])
{
	uint32_t a = load_be32(in) ^ rk[0], b = load_be32(in + 4) ^ rk[1];
	uint32_t c = load_be32(in + 8) ^ rk[2], d = load_be32(in + 12) ^ rk[3];
	for(int round = 1; round < 10; round++)
	{
		const uint32_t *k = rk + 4 * round;
		uint32_t na = mix_column(sub_shift(a, b, c, d)) ^ k[0];
		uint32_t nb = mix_column(sub_shift(b, c, d, a)) ^ k[1];
		uint32_t nc = mix_column(sub_shift(c, d, a, b)) ^ k[2];
		uint32_t nd = mix_column(sub_shift(d, a, b, c)) ^ k[3];
		a = na;
		b = nb;
		c = nc;
		d = nd;
	}
	uint32_t last[4] = {
		__builtin_bswap32(sub_shift(a, b, c, d) ^ rk[40]), __builtin_bswap32(sub_shift(b, c, d, a) ^ rk[41]),
		__builtin_bswap32(sub_shift(c, d, a, b) ^ rk[42]), __builtin_bswap32(sub_shift(d, a, b, c) ^ rk[43]),
	};
	memcpy(out, last, sizeof(last));
}

void gkcrypt_neon_stream_key_init(GKCryptNeonStreamKey *key, const uint8_t aes_key[16])
{
	uint32_t round_keys[44];
	aes128_expand(round_keys, aes_key);
	chiaki_neon_bsaes_key(key->sliced, round_keys);
}

/** Writes the counter blocks iv + block, iv + block + 1, ... */
static void write_counters(const uint8_t iv[16], uint64_t block, uint8_t *out, size_t count)
{
	uint64_t base[2];
	memcpy(base, iv, sizeof(base));
	for(size_t i = 0; i < count; i++)
	{
		uint64_t counter[2];
		counter[0] = base[0] + (block + i);
		counter[1] = base[1] + (counter[0] < base[0]); // the carry
		memcpy(out + i * BLOCK_SIZE, counter, sizeof(counter));
	}
}

void gkcrypt_neon_key_stream(const GKCryptNeonStreamKey *key, const uint8_t iv[16], uint64_t block, uint8_t *out, size_t size)
{
	size_t whole = size - size % GROUP_SIZE;
	if(whole)
	{
		write_counters(iv, block, out, whole / BLOCK_SIZE);
		chiaki_neon_bsaes_encrypt(out, whole / GROUP_SIZE, key->sliced);
	}
	if(size > whole)
	{
		uint8_t group[GROUP_SIZE];
		write_counters(iv, block + whole / BLOCK_SIZE, group, GROUP_SIZE / BLOCK_SIZE);
		chiaki_neon_bsaes_encrypt(group, 1, key->sliced);
		memcpy(out + whole, group, size - whole);
	}
}

void gkcrypt_neon_gmac_key_init(GKCryptNeonGmacKey *key, const uint8_t aes_key[16])
{
	static const uint8_t zero[BLOCK_SIZE] = { 0 };
	uint8_t h[BLOCK_SIZE];
	aes128_expand(key->round_keys, aes_key);
	aes128_block(key->round_keys, zero, h);
	uint64_t h_words[2] = { load_be64(h), load_be64(h + 8) };
	chiaki_neon_gcm_init(key->h, h_words);
}

/** GHASH of size bytes padded to a whole block, then of the two lengths in bits (first, second). */
static void ghash_padded(const GKCryptNeonGmacKey *key, const uint8_t *data, size_t size, uint64_t first_bits, uint64_t second_bits, uint64_t xi[2])
{
	uint8_t tail[2 * BLOCK_SIZE];
	size_t whole = size & ~(size_t)(BLOCK_SIZE - 1);
	size_t rest = size - whole;
	size_t at = 0;
	if(whole)
		chiaki_neon_gcm_ghash(xi, key->h, data, whole);
	if(rest)
	{
		memset(tail, 0, BLOCK_SIZE);
		memcpy(tail, data + whole, rest);
		at = BLOCK_SIZE;
	}
	first_bits = __builtin_bswap64(first_bits);
	second_bits = __builtin_bswap64(second_bits);
	memcpy(tail + at, &first_bits, 8);
	memcpy(tail + at + 8, &second_bits, 8);
	chiaki_neon_gcm_ghash(xi, key->h, tail, at + BLOCK_SIZE);
}

void gkcrypt_neon_gmac(const GKCryptNeonGmacKey *key, const uint8_t iv[16], const uint8_t *data, size_t size, uint8_t *tag, size_t tag_size)
{
	// An iv that is not 12 bytes long is hashed into the first counter block (NIST SP 800-38D, 7.1).
	uint64_t j0[2] = { 0, 0 };
	ghash_padded(key, iv, BLOCK_SIZE, 0, BLOCK_SIZE * 8, j0);
	uint8_t mask[BLOCK_SIZE];
	aes128_block(key->round_keys, (const uint8_t *)j0, mask);

	uint64_t hash[2] = { 0, 0 };
	ghash_padded(key, data, size, (uint64_t)size * 8, 0, hash);
	const uint8_t *hash_bytes = (const uint8_t *)hash;
	for(size_t i = 0; i < tag_size; i++)
		tag[i] = hash_bytes[i] ^ mask[i];
}

#endif

void gkcrypt_xor(uint8_t *restrict dst, const uint8_t *restrict src, size_t size)
{
#if CHIAKI_GKCRYPT_NEON
	for(; size >= 16; size -= 16, dst += 16, src += 16)
		vst1q_u8(dst, veorq_u8(vld1q_u8(dst), vld1q_u8(src)));
#else
	for(; size >= 8; size -= 8, dst += 8, src += 8)
	{
		uint64_t a, b;
		memcpy(&a, dst, 8);
		memcpy(&b, src, 8);
		a ^= b;
		memcpy(dst, &a, 8);
	}
#endif
	while(size--)
		*dst++ ^= *src++;
}
