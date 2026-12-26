// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
/*
 * gkcrypt.c with its NEON code on and off: same MACs, same key stream, same decrypted packets, with the
 * ring of key stream filled by its thread. Needs an OpenSSL for ARM (tools/arm_tests.sh, ARM_LIBCRYPTO).
 */
#include <chiaki/gkcrypt.h>
#include <chiaki/session.h>
#include <chiaki/time.h>

#include <stdio.h>
#include <string.h>

// common.c also starts the FEC library, which is not needed here.
void *chiaki_aligned_alloc(size_t alignment, size_t size) { return aligned_alloc(alignment, size); }
void chiaki_aligned_free(void *ptr) { free(ptr); }

static int failures = 0;

#define CHECK(cond, ...)                          \
	do                                        \
	{                                         \
		if(!(cond))                       \
		{                                 \
			failures++;               \
			printf("FAIL " __VA_ARGS__); \
			printf("\n");             \
		}                                 \
	} while(0)

static void log_cb(ChiakiLogLevel level, const char *msg, void *user)
{
	(void)user;
	printf("  [%c] %s\n", chiaki_log_level_char(level), msg);
}

int main(void)
{
	ChiakiLog log;
	chiaki_log_init(&log, CHIAKI_LOG_INFO | CHIAKI_LOG_ERROR, log_cb, NULL);
	uint8_t handshake[CHIAKI_HANDSHAKE_KEY_SIZE], secret[CHIAKI_ECDH_SECRET_SIZE];
	for(size_t i = 0; i < sizeof(handshake); i++)
		handshake[i] = (uint8_t)(i * 17 + 3);
	for(size_t i = 0; i < sizeof(secret); i++)
		secret[i] = (uint8_t)(i * 91 + 40);

	ChiakiGKCrypt slow, fast;
	CHECK(!chiaki_gkcrypt_set_fast(false, &log), "off is off");
	CHECK(chiaki_gkcrypt_init(&slow, &log, CHIAKI_GKCRYPT_KEY_BUF_BLOCKS_DEFAULT, 3, handshake, secret) == CHIAKI_ERR_SUCCESS, "init");
	CHECK(!slow.fast && !slow.neon, "made without NEON");
	CHECK(chiaki_gkcrypt_set_fast(true, &log), "the NEON code is refused");
	CHECK(chiaki_gkcrypt_init(&fast, &log, CHIAKI_GKCRYPT_KEY_BUF_BLOCKS_DEFAULT, 3, handshake, secret) == CHIAKI_ERR_SUCCESS, "init");
	CHECK(fast.fast && fast.neon, "made with NEON");

	// 40 MB of a stream: packets of all sizes, some lost, some late, sometimes a jump past the ring.
	uint64_t pos = 0;
	uint32_t seed = 7;
	uint8_t a[1500], b[1500];
	unsigned packets = 0;
	while(pos < 40u << 20 && failures < 20)
	{
		seed = seed * 1103515245u + 12345u;
		size_t size = 1 + (seed >> 16) % 1454;
		uint64_t at = pos;
		if((seed >> 8) % 50 == 0 && pos > 60000)
			at = pos - 1 - (seed >> 3) % 50000; // late: another GMAC key, often another place in the ring
		else if((seed >> 8) % 3000 == 1)
			pos = at = pos + 300000; // a cut
		for(size_t i = 0; i < size; i++)
			a[i] = b[i] = (uint8_t)(seed >> (i % 24));
		uint8_t mac_a[4], mac_b[4];
		chiaki_gkcrypt_gmac(&slow, at, a, size, mac_a);
		chiaki_gkcrypt_gmac(&fast, at, b, size, mac_b);
		CHECK(!memcmp(mac_a, mac_b, 4), "mac at %llu size %u", (unsigned long long)at, (unsigned)size);
		chiaki_gkcrypt_decrypt(&slow, at, a, size);
		chiaki_gkcrypt_decrypt(&fast, at, b, size);
		CHECK(!memcmp(a, b, size), "decrypt at %llu size %u", (unsigned long long)at, (unsigned)size);
		pos += size;
		packets++;
		if(packets == 9000)
			chiaki_gkcrypt_use_fast(&fast, false);
		if(packets == 11000)
			chiaki_gkcrypt_use_fast(&fast, true);
	}
	// Past 2^31 blocks (32 GB), where the block number used to be cut to an int.
	uint8_t first[32], second[16];
	const uint64_t far = 0x800000000ull;
	for(int f = 0; f < 2; f++)
	{
		ChiakiGKCrypt *crypt = f ? &fast : &slow;
		chiaki_gkcrypt_gen_key_stream(crypt, far - 16, first, sizeof(first));
		chiaki_gkcrypt_gen_key_stream(crypt, far, second, sizeof(second));
		CHECK(!memcmp(first + 16, second, 16), "key stream cut at 32 GB (%d)", f);
	}
	chiaki_gkcrypt_fini(&slow);
	chiaki_gkcrypt_fini(&fast);
	printf("gkcrypt.c: %u packets, %d failures\n", packets, failures);
	return failures ? 1 : 0;
}
