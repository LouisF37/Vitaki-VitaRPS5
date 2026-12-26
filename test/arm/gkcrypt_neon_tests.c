// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/*
 * The NEON code of "Light reception" (lib/src/gkcrypt_neon.c and the OpenSSL assembly it uses) against
 * OpenSSL's answers. It only exists on ARM: tools/arm_tests.sh builds this for ARM Linux, in Thumb-2 (what
 * the VitaSDK compiles) and in ARM code, and runs it through qemu.
 */
#include <stdio.h>
#include <string.h>

#include "gkcrypt_neon.h"
#include "gkcrypt_vectors.h"

#if !CHIAKI_GKCRYPT_NEON
#error "built without NEON: nothing would be tested"
#endif

static int failures = 0;

static void check(const char *what, unsigned which, const uint8_t *got, const uint8_t *expected, size_t size)
{
	if(memcmp(got, expected, size) == 0)
		return;
	failures++;
	printf("FAIL %s %u\n", what, which);
}

static void test_gmac(void)
{
	static uint8_t room[1600] __attribute__((aligned(16)));
	for(unsigned v = 0; v < sizeof(gmac_vectors) / sizeof(gmac_vectors[0]); v++)
	{
		const GmacVector *vec = &gmac_vectors[v];
		GKCryptNeonGmacKey key;
		gkcrypt_neon_gmac_key_init(&key, vec->key);
		for(unsigned shift = 0; shift < 5; shift++) // packets are read at any address
		{
			uint8_t *data = room + shift;
			for(uint32_t i = 0; i < vec->size; i++)
				data[i] = (uint8_t)(i * 7 + vec->size);
			uint8_t tag[16] = { 0 };
			gkcrypt_neon_gmac(&key, vec->iv, data, vec->size, tag, sizeof(tag));
			check("gmac", vec->size, tag, vec->tag, sizeof(tag));
		}
		uint8_t short_tag[8] = { 0 };
		static const uint8_t zero[4] = { 0 };
		gkcrypt_neon_gmac(&key, vec->iv, room + 4, vec->size, short_tag, 4);
		check("gmac, 4 bytes", vec->size, short_tag, vec->tag, 4);
		check("nothing written after a short tag", vec->size, short_tag + 4, zero, 4);
	}
}

static void test_stream(void)
{
	static uint8_t whole[4096] __attribute__((aligned(16)));
	static uint8_t part[4096 + 16] __attribute__((aligned(16)));
	for(unsigned v = 0; v < sizeof(stream_vectors) / sizeof(stream_vectors[0]); v++)
	{
		const StreamVector *vec = &stream_vectors[v];
		GKCryptNeonStreamKey key;
		gkcrypt_neon_stream_key_init(&key, vec->key);
		gkcrypt_neon_key_stream(&key, vec->iv, vec->block, whole, sizeof(whole));
		check("first block of", v, whole, vec->first, 16);
		check("last block of", v, whole + sizeof(whole) - 16, vec->last, 16);
		// Any start and any length give the same bytes, at any address.
		for(unsigned from = 0; from < 9; from++)
			for(unsigned blocks = 1; blocks < 25; blocks++)
			{
				memset(part, 0xa5, sizeof(part));
				gkcrypt_neon_key_stream(&key, vec->iv, vec->block + from, part + 3, blocks * 16);
				check("part of", v, part + 3, whole + from * 16, blocks * 16);
				if(part[2] != 0xa5 || part[3 + blocks * 16] != 0xa5)
				{
					failures++;
					printf("FAIL written outside, %u blocks from %u\n", blocks, from);
				}
			}
	}
}

static void test_xor(void)
{
	uint8_t a[80], b[80], c[80];
	for(unsigned size = 0; size < 70; size++)
	{
		for(unsigned i = 0; i < sizeof(a); i++)
		{
			a[i] = c[i] = (uint8_t)(i * 13);
			b[i] = (uint8_t)(i * 31 + 5);
		}
		gkcrypt_xor(a + 1, b + 2, size);
		for(unsigned i = 0; i < size; i++)
			c[i + 1] ^= b[i + 2];
		check("xor", size, a, c, sizeof(a));
	}
}

int main(void)
{
	test_gmac();
	test_stream();
	test_xor();
	printf(failures ? "%d failures\n" : "NEON code: all answers equal to OpenSSL's\n", failures);
	return failures ? 1 : 0;
}
