// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL

#include <chiaki/gkcrypt.h>
#include <chiaki/session.h>

#include <string.h>
#include <assert.h>

#ifdef CHIAKI_LIB_ENABLE_MBEDTLS
#include "mbedtls/aes.h"
#include "mbedtls/md.h"
#include "mbedtls/gcm.h"
#include "mbedtls/sha256.h"
#else
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/sha.h>
#endif

#include "gkcrypt_neon.h"
#include "utils.h"

#define KEY_BUF_CHUNK_SIZE 0x1000

#if CHIAKI_GKCRYPT_NEON
/** What the NEON code keeps between two packets. Allocated on 16 bytes, freed by chiaki_gkcrypt_fini(). */
typedef struct chiaki_gkcrypt_neon_t
{
	GKCryptNeonStreamKey stream_key;
	GKCryptNeonGmacKey gmac_current; // the expanded form of key_gmac_current
} GKCryptNeon;

static bool gkcrypt_fast = false; // see chiaki_gkcrypt_set_fast()
#endif

static ChiakiErrorCode gkcrypt_gen_key_iv(ChiakiGKCrypt *gkcrypt, uint8_t index, const uint8_t *handshake_key, const uint8_t *ecdh_secret);

static void *gkcrypt_thread_func(void *user);

CHIAKI_EXPORT ChiakiErrorCode chiaki_gkcrypt_init(ChiakiGKCrypt *gkcrypt, ChiakiLog *log, size_t key_buf_chunks, uint8_t index, const uint8_t *handshake_key, const uint8_t *ecdh_secret)
{
	gkcrypt->log = log;
	gkcrypt->index = index;

	gkcrypt->key_buf_size = key_buf_chunks * KEY_BUF_CHUNK_SIZE;
	gkcrypt->key_buf_populated = 0;
	gkcrypt->key_buf_key_pos_min = 0;
	gkcrypt->key_buf_start_offset = 0;
	gkcrypt->last_key_pos = 0;
	gkcrypt->key_buf_thread_stop = false;
	gkcrypt->neon = NULL;
	gkcrypt->fast = false;

	ChiakiErrorCode err;
	if(gkcrypt->key_buf_size)
	{
		gkcrypt->key_buf = chiaki_aligned_alloc(KEY_BUF_CHUNK_SIZE, gkcrypt->key_buf_size);
		if(!gkcrypt->key_buf)
		{
			err = CHIAKI_ERR_MEMORY;
			goto error;
		}

		err = chiaki_mutex_init(&gkcrypt->key_buf_mutex, false);
		if(err != CHIAKI_ERR_SUCCESS)
			goto error_key_buf;

		err = chiaki_cond_init(&gkcrypt->key_buf_cond, &gkcrypt->key_buf_mutex);
		if(err != CHIAKI_ERR_SUCCESS)
			goto error_key_buf_mutex;
	}
	else
	{
		gkcrypt->key_buf = NULL;
	}
	err = gkcrypt_gen_key_iv(gkcrypt, index, handshake_key, ecdh_secret);
	if(err != CHIAKI_ERR_SUCCESS)
	{
		CHIAKI_LOGE(gkcrypt->log, "GKCrypt failed to generate key and IV");
		goto error_key_buf_cond;
	}

	chiaki_gkcrypt_gen_gmac_key(0, gkcrypt->key_base, gkcrypt->iv, gkcrypt->key_gmac_base);
	gkcrypt->key_gmac_index_current = 0;
	memcpy(gkcrypt->key_gmac_current, gkcrypt->key_gmac_base, sizeof(gkcrypt->key_gmac_current));

#if CHIAKI_GKCRYPT_NEON
	if(gkcrypt_fast)
	{
		gkcrypt->neon = chiaki_aligned_alloc(16, (sizeof(GKCryptNeon) + 15) / 16 * 16);
		if(gkcrypt->neon) // without the memory for it, OpenSSL does the work
		{
			gkcrypt_neon_stream_key_init(&gkcrypt->neon->stream_key, gkcrypt->key_base);
			gkcrypt_neon_gmac_key_init(&gkcrypt->neon->gmac_current, gkcrypt->key_gmac_current);
			gkcrypt->fast = true;
		}
	}
#endif

	if(gkcrypt->key_buf)
	{
		err = chiaki_thread_create(&gkcrypt->key_buf_thread, gkcrypt_thread_func, gkcrypt);
		if(err != CHIAKI_ERR_SUCCESS)
			goto error_key_buf_cond;

		chiaki_thread_set_name(&gkcrypt->key_buf_thread, "Chiaki GKCrypt");
	}

	return CHIAKI_ERR_SUCCESS;

error_key_buf_cond:
	chiaki_aligned_free(gkcrypt->neon);
	gkcrypt->neon = NULL;
	if(gkcrypt->key_buf)
		chiaki_cond_fini(&gkcrypt->key_buf_cond);
error_key_buf_mutex:
	if(gkcrypt->key_buf)
		chiaki_mutex_fini(&gkcrypt->key_buf_mutex);
error_key_buf:
	chiaki_aligned_free(gkcrypt->key_buf);
error:
	return err;
}

CHIAKI_EXPORT void chiaki_gkcrypt_fini(ChiakiGKCrypt *gkcrypt)
{
	if(gkcrypt->key_buf)
	{
		chiaki_mutex_lock(&gkcrypt->key_buf_mutex);
		gkcrypt->key_buf_thread_stop = true;
		chiaki_mutex_unlock(&gkcrypt->key_buf_mutex);
		chiaki_cond_signal(&gkcrypt->key_buf_cond);
		chiaki_thread_join(&gkcrypt->key_buf_thread, NULL);
		chiaki_cond_fini(&gkcrypt->key_buf_cond);
		chiaki_mutex_fini(&gkcrypt->key_buf_mutex);
		chiaki_aligned_free(gkcrypt->key_buf);
	}
	chiaki_aligned_free(gkcrypt->neon);
	gkcrypt->neon = NULL;
	gkcrypt->fast = false;
}

static ChiakiErrorCode gkcrypt_gen_key_iv(ChiakiGKCrypt *gkcrypt, uint8_t index, const uint8_t *handshake_key, const uint8_t *ecdh_secret)
{
	uint8_t data[3 + CHIAKI_HANDSHAKE_KEY_SIZE + 2];
	data[0] = 1;
	data[1] = index;
	data[2] = 0;
	memcpy(data + 3, handshake_key, CHIAKI_HANDSHAKE_KEY_SIZE);
	data[3 + CHIAKI_HANDSHAKE_KEY_SIZE + 0] = 1;
	data[3 + CHIAKI_HANDSHAKE_KEY_SIZE + 1] = 0;

	uint8_t hmac[CHIAKI_GKCRYPT_BLOCK_SIZE*2];
	size_t hmac_size = sizeof(hmac);
#ifdef CHIAKI_LIB_ENABLE_MBEDTLS
	mbedtls_md_context_t ctx;
	mbedtls_md_init(&ctx);

	if(mbedtls_md_setup(&ctx, mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), 1) != 0)
	{
		mbedtls_md_free(&ctx);
		return CHIAKI_ERR_UNKNOWN;
	}

	if(mbedtls_md_hmac_starts(&ctx, ecdh_secret, CHIAKI_ECDH_SECRET_SIZE) != 0)
	{
		mbedtls_md_free(&ctx);
		return CHIAKI_ERR_UNKNOWN;
	}

	if(mbedtls_md_hmac_update(&ctx, data, sizeof(data)) != 0)
	{
		mbedtls_md_free(&ctx);
		return CHIAKI_ERR_UNKNOWN;
	}

	if(mbedtls_md_hmac_finish(&ctx, hmac) != 0)
	{
		mbedtls_md_free(&ctx);
		return CHIAKI_ERR_UNKNOWN;
	}

	mbedtls_md_free(&ctx);

#else
	if(!HMAC(EVP_sha256(), ecdh_secret, CHIAKI_ECDH_SECRET_SIZE, data, sizeof(data), hmac, (unsigned int *)&hmac_size))
		return CHIAKI_ERR_UNKNOWN;

#endif
	assert(hmac_size == sizeof(hmac));

	memcpy(gkcrypt->key_base, hmac, CHIAKI_GKCRYPT_BLOCK_SIZE);
	memcpy(gkcrypt->iv, hmac + CHIAKI_GKCRYPT_BLOCK_SIZE, CHIAKI_GKCRYPT_BLOCK_SIZE);

	return CHIAKI_ERR_SUCCESS;
}

static inline void counter_add(uint8_t *out, const uint8_t *base, uint64_t v)
{
	size_t i=0;
	do
	{
		uint64_t r = base[i] + v;
		out[i] = (uint8_t)(r & 0xff);
		v = r >> 8;
		i++;
	} while(i<CHIAKI_GKCRYPT_BLOCK_SIZE && v);

	if(i < CHIAKI_GKCRYPT_BLOCK_SIZE)
		memcpy(out + i, base + i, CHIAKI_GKCRYPT_BLOCK_SIZE - i);
}

CHIAKI_EXPORT void chiaki_gkcrypt_gen_gmac_key(uint64_t index, const uint8_t *key_base, const uint8_t *iv, uint8_t *key_out)
{
	uint8_t data[0x20];
	memcpy(data, key_base, 0x10);
	counter_add(data + 0x10, iv, index * CHIAKI_GKCRYPT_GMAC_KEY_REFRESH_IV_OFFSET);
	uint8_t md[0x20];
#ifdef CHIAKI_LIB_ENABLE_MBEDTLS
	// last param
	// is224 Determines which function to use.
	// This must be either 0 for SHA-256, or 1 for SHA-224.
	mbedtls_sha256_ret(data, sizeof(data), md, 0);
#else
	SHA256(data, 0x20, md);
#endif
	xor_bytes(md, md + 0x10, 0x10);
	memcpy(key_out, md, CHIAKI_GKCRYPT_BLOCK_SIZE);
}

CHIAKI_EXPORT void chiaki_gkcrypt_gen_new_gmac_key(ChiakiGKCrypt *gkcrypt, uint64_t index)
{
	assert(index > 0);
	chiaki_gkcrypt_gen_gmac_key(index, gkcrypt->key_gmac_base, gkcrypt->iv, gkcrypt->key_gmac_current);
	gkcrypt->key_gmac_index_current = index;
#if CHIAKI_GKCRYPT_NEON
	if(gkcrypt->neon)
		gkcrypt_neon_gmac_key_init(&gkcrypt->neon->gmac_current, gkcrypt->key_gmac_current);
#endif
}

CHIAKI_EXPORT void chiaki_gkcrypt_gen_tmp_gmac_key(ChiakiGKCrypt *gkcrypt, uint64_t index, uint8_t *key_out)
{
	if(index)
		chiaki_gkcrypt_gen_gmac_key(index, gkcrypt->key_gmac_base, gkcrypt->iv, key_out);
	else
		memcpy(key_out, gkcrypt->key_gmac_base, sizeof(gkcrypt->key_gmac_base));
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_gkcrypt_gen_key_stream(ChiakiGKCrypt *gkcrypt, uint64_t key_pos, uint8_t *buf, size_t buf_size)
{
	assert(key_pos % CHIAKI_GKCRYPT_BLOCK_SIZE == 0);
	assert(buf_size % CHIAKI_GKCRYPT_BLOCK_SIZE == 0);

	uint64_t block = key_pos / CHIAKI_GKCRYPT_BLOCK_SIZE;

#if CHIAKI_GKCRYPT_NEON
	if(gkcrypt->fast)
	{
		gkcrypt_neon_key_stream(&gkcrypt->neon->stream_key, gkcrypt->iv, block, buf, buf_size);
		return CHIAKI_ERR_SUCCESS;
	}
#endif

#ifdef CHIAKI_LIB_ENABLE_MBEDTLS
	// build mbedtls aes context
	mbedtls_aes_context ctx;
	mbedtls_aes_init(&ctx);

	if(mbedtls_aes_setkey_enc(&ctx, gkcrypt->key_base, 128) != 0)
	{
		mbedtls_aes_free(&ctx);
		return CHIAKI_ERR_UNKNOWN;
	}

#else
	EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
	if(!ctx)
		return CHIAKI_ERR_UNKNOWN;

	if(!EVP_EncryptInit_ex(ctx, EVP_aes_128_ecb(), NULL, gkcrypt->key_base, NULL))
	{
		EVP_CIPHER_CTX_free(ctx);
		return CHIAKI_ERR_UNKNOWN;
	}

	if(!EVP_CIPHER_CTX_set_padding(ctx, 0))
	{
		EVP_CIPHER_CTX_free(ctx);
		return CHIAKI_ERR_UNKNOWN;
	}
#endif
	// 64 bits, as in chiaki_gkcrypt_gmac(): this was an int, which turned negative after 32 GB of stream.
	for(uint8_t *cur = buf, *end = buf + buf_size; cur < end; cur += CHIAKI_GKCRYPT_BLOCK_SIZE)
		counter_add(cur, gkcrypt->iv, block++);

#ifdef CHIAKI_LIB_ENABLE_MBEDTLS
	for(int i = 0; i < buf_size; i = i + 16)
	{
		// loop over all blocks of 16 bytes (128 bits)
		if(mbedtls_aes_crypt_ecb(&ctx, MBEDTLS_AES_ENCRYPT, buf + i, buf + i) != 0)
		{
			mbedtls_aes_free(&ctx);
			return CHIAKI_ERR_UNKNOWN;
		}
	}

	mbedtls_aes_free(&ctx);
#else
	int outl;
	EVP_EncryptUpdate(ctx, buf, &outl, buf, (int)buf_size);
	if(outl != buf_size)
	{
		EVP_CIPHER_CTX_free(ctx);
		return CHIAKI_ERR_UNKNOWN;
	}

	EVP_CIPHER_CTX_free(ctx);
#endif
	return CHIAKI_ERR_SUCCESS;
}

static bool gkcrypt_key_buf_should_generate(ChiakiGKCrypt *gkcrypt)
{
	return gkcrypt->last_key_pos > gkcrypt->key_buf_key_pos_min + gkcrypt->key_buf_populated / 2;
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_gkcrypt_get_key_stream(ChiakiGKCrypt *gkcrypt, uint64_t key_pos, uint8_t *buf, size_t buf_size)
{
	if(!gkcrypt->key_buf)
		return chiaki_gkcrypt_gen_key_stream(gkcrypt, key_pos, buf, buf_size);

	chiaki_mutex_lock(&gkcrypt->key_buf_mutex);

	if(key_pos + buf_size > gkcrypt->last_key_pos)
		gkcrypt->last_key_pos = key_pos + buf_size;
	bool signal = gkcrypt_key_buf_should_generate(gkcrypt);

	ChiakiErrorCode err;
	if(key_pos < gkcrypt->key_buf_key_pos_min
		|| key_pos + buf_size >= gkcrypt->key_buf_key_pos_min + gkcrypt->key_buf_populated)
	{
		CHIAKI_LOGW(gkcrypt->log, "Requested key stream for key pos %#llx on GKCrypt %d, but it's not in the buffer:"
				" key buf size %#llx, start offset: %#llx, populated: %#llx, min key pos: %#llx, last key pos: %#llx",
				(unsigned long long)key_pos,
				gkcrypt->index,
				(unsigned long long)gkcrypt->key_buf_size,
				(unsigned long long)gkcrypt->key_buf_start_offset,
				(unsigned long long)gkcrypt->key_buf_populated,
				(unsigned long long)gkcrypt->key_buf_key_pos_min,
				(unsigned long long)gkcrypt->last_key_pos);
		chiaki_mutex_unlock(&gkcrypt->key_buf_mutex);
		err = chiaki_gkcrypt_gen_key_stream(gkcrypt, key_pos, buf, buf_size);
	}
	else
	{
		size_t offset_in_buf = key_pos - gkcrypt->key_buf_key_pos_min + gkcrypt->key_buf_start_offset;
		offset_in_buf %= gkcrypt->key_buf_size;
		size_t end = offset_in_buf + buf_size;
		if(end > gkcrypt->key_buf_size)
		{
			size_t excess = end - gkcrypt->key_buf_size;
			memcpy(buf, gkcrypt->key_buf + offset_in_buf, buf_size - excess);
			memcpy(buf + (buf_size - excess), gkcrypt->key_buf, excess);
		}
		else
			memcpy(buf, gkcrypt->key_buf + offset_in_buf, buf_size);
		err = CHIAKI_ERR_SUCCESS;
		chiaki_mutex_unlock(&gkcrypt->key_buf_mutex);
	}

	if(signal)
		chiaki_cond_signal(&gkcrypt->key_buf_cond);

	return err;
}

/**
 * Decrypts straight from the ring of key stream, without the copy and the allocation of
 * chiaki_gkcrypt_get_key_stream(). The mutex is held during the xor: about 2 us for a full packet.
 *
 * @return false when the ring does not hold this part of the key stream: nothing was decrypted
 */
static bool gkcrypt_decrypt_from_ring(ChiakiGKCrypt *gkcrypt, uint64_t key_pos, uint8_t *buf, size_t buf_size)
{
	uint64_t end = key_pos + buf_size;
	chiaki_mutex_lock(&gkcrypt->key_buf_mutex);
	if(key_pos < gkcrypt->key_buf_key_pos_min || end >= gkcrypt->key_buf_key_pos_min + gkcrypt->key_buf_populated)
	{
		chiaki_mutex_unlock(&gkcrypt->key_buf_mutex);
		return false;
	}
	if(end > gkcrypt->last_key_pos)
		gkcrypt->last_key_pos = end;
	bool signal = gkcrypt_key_buf_should_generate(gkcrypt);

	size_t offset = (key_pos - gkcrypt->key_buf_key_pos_min + gkcrypt->key_buf_start_offset) % gkcrypt->key_buf_size;
	size_t first = gkcrypt->key_buf_size - offset;
	if(first > buf_size)
		first = buf_size;
	gkcrypt_xor(buf, gkcrypt->key_buf + offset, first);
	gkcrypt_xor(buf + first, gkcrypt->key_buf, buf_size - first);
	chiaki_mutex_unlock(&gkcrypt->key_buf_mutex);

	if(signal)
		chiaki_cond_signal(&gkcrypt->key_buf_cond);
	return true;
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_gkcrypt_decrypt(ChiakiGKCrypt *gkcrypt, uint64_t key_pos, uint8_t *buf, size_t buf_size)
{
	if(gkcrypt->fast && gkcrypt->key_buf && gkcrypt_decrypt_from_ring(gkcrypt, key_pos, buf, buf_size))
		return CHIAKI_ERR_SUCCESS;

	uint64_t padding_pre = key_pos % CHIAKI_GKCRYPT_BLOCK_SIZE;
	size_t full_size = ((padding_pre + buf_size + CHIAKI_GKCRYPT_BLOCK_SIZE - 1) / CHIAKI_GKCRYPT_BLOCK_SIZE) * CHIAKI_GKCRYPT_BLOCK_SIZE;

	uint8_t *key_stream = malloc(full_size);
	if(!key_stream)
		return CHIAKI_ERR_MEMORY;

	ChiakiErrorCode err = chiaki_gkcrypt_get_key_stream(gkcrypt, key_pos - padding_pre, key_stream, full_size);
	if(err != CHIAKI_ERR_SUCCESS)
	{
		free(key_stream);
		return err;
	}

	xor_bytes(buf, key_stream + padding_pre, buf_size);
	free(key_stream);

	return CHIAKI_ERR_SUCCESS;
}

CHIAKI_EXPORT ChiakiErrorCode chiaki_gkcrypt_gmac(ChiakiGKCrypt *gkcrypt, uint64_t key_pos, const uint8_t *buf, size_t buf_size, uint8_t *gmac_out)
{
	uint8_t iv[CHIAKI_GKCRYPT_BLOCK_SIZE];
	counter_add(iv, gkcrypt->iv, key_pos / 0x10);

	uint8_t *gmac_key = gkcrypt->key_gmac_current;
	uint8_t gmac_key_tmp[CHIAKI_GKCRYPT_BLOCK_SIZE];
	uint64_t key_index = (key_pos > 0 ? key_pos - 1 : 0) / CHIAKI_GKCRYPT_GMAC_KEY_REFRESH_KEY_POS;

	if(key_index > gkcrypt->key_gmac_index_current)
	{
		chiaki_gkcrypt_gen_new_gmac_key(gkcrypt, key_index);
	}
	else if(key_index < gkcrypt->key_gmac_index_current)
	{
		chiaki_gkcrypt_gen_tmp_gmac_key(gkcrypt, key_index, gmac_key_tmp);
		gmac_key = gmac_key_tmp;
	}

#if CHIAKI_GKCRYPT_NEON
	if(gkcrypt->fast)
	{
		GKCryptNeonGmacKey tmp;
		const GKCryptNeonGmacKey *key = &gkcrypt->neon->gmac_current;
		if(gmac_key == gmac_key_tmp)
		{
			gkcrypt_neon_gmac_key_init(&tmp, gmac_key_tmp);
			key = &tmp;
		}
		gkcrypt_neon_gmac(key, iv, buf, buf_size, gmac_out, CHIAKI_GKCRYPT_GMAC_SIZE);
		return CHIAKI_ERR_SUCCESS;
	}
#endif

#ifdef CHIAKI_LIB_ENABLE_MBEDTLS
	// build mbedtls gcm context AES_128_GCM
	// Encryption
	mbedtls_gcm_context actx;
	mbedtls_gcm_init(&actx);
	// set gmac_key 128 bits key
	if(mbedtls_gcm_setkey(&actx, MBEDTLS_CIPHER_ID_AES, gmac_key, CHIAKI_GKCRYPT_BLOCK_SIZE * 8) != 0)
	{
		mbedtls_gcm_free(&actx);
		return CHIAKI_ERR_UNKNOWN;
	}

	// encrypt without additional data
	if(mbedtls_gcm_starts(&actx, MBEDTLS_GCM_ENCRYPT, iv, CHIAKI_GKCRYPT_BLOCK_SIZE, NULL, 0) != 0)
	{
		mbedtls_gcm_free(&actx);
		return CHIAKI_ERR_UNKNOWN;
	}
	// set "additional data" only whitout input nor output
	// to get the same result as:
	// EVP_EncryptUpdate(ctx, NULL, &len, buf, (int)buf_size)
	if(mbedtls_gcm_crypt_and_tag(&actx, MBEDTLS_GCM_ENCRYPT,
		   0, iv, CHIAKI_GKCRYPT_BLOCK_SIZE,
		   buf, buf_size, NULL, NULL,
		   CHIAKI_GKCRYPT_GMAC_SIZE, gmac_out) != 0)
	{

		mbedtls_gcm_free(&actx);
		return CHIAKI_ERR_UNKNOWN;
	}

	mbedtls_gcm_free(&actx);

	return CHIAKI_ERR_SUCCESS;
#else
	ChiakiErrorCode ret = CHIAKI_ERR_SUCCESS;

	EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
	if(!ctx)
	{
		ret = CHIAKI_ERR_MEMORY;
		goto fail;
	}

	if(!EVP_CipherInit_ex(ctx, EVP_aes_128_gcm(), NULL, NULL, NULL, 1))
	{
		ret = CHIAKI_ERR_UNKNOWN;
		goto fail_cipher;
	}

	if(!EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, CHIAKI_GKCRYPT_BLOCK_SIZE, NULL))
	{
		ret = CHIAKI_ERR_UNKNOWN;
		goto fail_cipher;
	}

	if(!EVP_CipherInit_ex(ctx, NULL, NULL, gmac_key, iv, 1))
	{
		ret = CHIAKI_ERR_UNKNOWN;
		goto fail_cipher;
	}

	int len;
	if(!EVP_EncryptUpdate(ctx, NULL, &len, buf, (int)buf_size))
	{
		ret = CHIAKI_ERR_UNKNOWN;
		goto fail_cipher;
	}

	if(!EVP_EncryptFinal_ex(ctx, NULL, &len))
	{
		ret = CHIAKI_ERR_UNKNOWN;
		goto fail_cipher;
	}

	if(!EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, CHIAKI_GKCRYPT_GMAC_SIZE, gmac_out))
	{
		ret = CHIAKI_ERR_UNKNOWN;
		goto fail_cipher;
	}

fail_cipher:
	EVP_CIPHER_CTX_free(ctx);
fail:
	return ret;
#endif
}

#if CHIAKI_GKCRYPT_NEON
/** Whether the NEON code and OpenSSL give the same bytes, on packets and key streams of a real stream's sizes. */
static bool gkcrypt_neon_agrees(ChiakiLog *log)
{
	static const uint16_t sizes[] = { 29, 48, 449, 1100, 1454 };
	static const uint64_t key_poses[] = { 0, 4096, 45001, 0x7fffffff0ull, 0x800000000ull };
	uint8_t handshake_key[CHIAKI_HANDSHAKE_KEY_SIZE];
	uint8_t secret[CHIAKI_ECDH_SECRET_SIZE];
	for(size_t i = 0; i < sizeof(handshake_key); i++)
		handshake_key[i] = (uint8_t)(i * 29 + 7);
	for(size_t i = 0; i < sizeof(secret); i++)
		secret[i] = (uint8_t)(i * 53 + 11);

	ChiakiGKCrypt crypt;
	if(chiaki_gkcrypt_init(&crypt, log, 0, 2, handshake_key, secret) != CHIAKI_ERR_SUCCESS)
		return false;
	uint8_t *room = malloc(3 * 1536);
	bool same = room && crypt.fast;
	for(size_t p = 0; same && p < sizeof(key_poses) / sizeof(key_poses[0]); p++)
	{
		for(size_t s = 0; same && s < sizeof(sizes) / sizeof(sizes[0]); s++)
		{
			uint8_t *data = room + 1; // packets are not aligned
			for(size_t i = 0; i < sizes[s]; i++)
				data[i] = (uint8_t)(i * 7 + s + p);
			uint8_t neon[CHIAKI_GKCRYPT_GMAC_SIZE] = { 0 }, openssl[CHIAKI_GKCRYPT_GMAC_SIZE] = { 1 };
			chiaki_gkcrypt_use_fast(&crypt, true);
			chiaki_gkcrypt_gmac(&crypt, key_poses[p], data, sizes[s], neon);
			chiaki_gkcrypt_use_fast(&crypt, false);
			chiaki_gkcrypt_gmac(&crypt, key_poses[p], data, sizes[s], openssl);
			same = memcmp(neon, openssl, sizeof(neon)) == 0;
		}
		if(!same)
			break;
		uint64_t start = key_poses[p] / CHIAKI_GKCRYPT_BLOCK_SIZE * CHIAKI_GKCRYPT_BLOCK_SIZE;
		uint8_t *by_neon = room, *by_openssl = room + 1536;
		chiaki_gkcrypt_use_fast(&crypt, true);
		chiaki_gkcrypt_gen_key_stream(&crypt, start, by_neon, 1520);
		chiaki_gkcrypt_use_fast(&crypt, false);
		chiaki_gkcrypt_gen_key_stream(&crypt, start, by_openssl, 1520);
		same = memcmp(by_neon, by_openssl, 1520) == 0;
	}
	free(room);
	chiaki_gkcrypt_fini(&crypt);
	return same;
}
#endif

CHIAKI_EXPORT bool chiaki_gkcrypt_set_fast(bool fast, ChiakiLog *log)
{
#if CHIAKI_GKCRYPT_NEON
	static bool checked = false, agrees = false;
	gkcrypt_fast = fast;
	if(!fast)
		return false;
	if(!checked)
	{
		agrees = gkcrypt_neon_agrees(log);
		checked = true;
		if(agrees)
			CHIAKI_LOGI(log, "GKCrypt: the NEON code gives OpenSSL's answers");
		else
			CHIAKI_LOGE(log, "GKCrypt: the NEON code differs from OpenSSL, it will not be used");
	}
	gkcrypt_fast = agrees;
	return agrees;
#else
	(void)fast;
	(void)log;
	return false;
#endif
}

static bool key_buf_mutex_pred(void *user)
{
	ChiakiGKCrypt *gkcrypt = user;
	if(gkcrypt->key_buf_thread_stop)
		return true;

	if(gkcrypt->key_buf_populated < gkcrypt->key_buf_size)
		return true;

	if(gkcrypt_key_buf_should_generate(gkcrypt))
		return true;

	return false;
}

static ChiakiErrorCode gkcrypt_generate_next_chunk(ChiakiGKCrypt *gkcrypt)
{
	assert(gkcrypt->key_buf_populated + KEY_BUF_CHUNK_SIZE <= gkcrypt->key_buf_size);
	size_t buf_offset = (gkcrypt->key_buf_start_offset + gkcrypt->key_buf_populated) % gkcrypt->key_buf_size;
	uint64_t key_pos = gkcrypt->key_buf_key_pos_min + gkcrypt->key_buf_populated;
	uint8_t *buf_start = gkcrypt->key_buf + buf_offset;

	chiaki_mutex_unlock(&gkcrypt->key_buf_mutex);

	ChiakiErrorCode err = chiaki_gkcrypt_gen_key_stream(gkcrypt, key_pos, buf_start, KEY_BUF_CHUNK_SIZE);
	if(err != CHIAKI_ERR_SUCCESS)
		CHIAKI_LOGE(gkcrypt->log, "GKCrypt failed to generate key stream chunk");

	chiaki_mutex_lock(&gkcrypt->key_buf_mutex);

	if(err == CHIAKI_ERR_SUCCESS)
		gkcrypt->key_buf_populated += KEY_BUF_CHUNK_SIZE;

	return err;
}

static void *gkcrypt_thread_func(void *user)
{
	ChiakiGKCrypt *gkcrypt = user;
	CHIAKI_LOGV(gkcrypt->log, "GKCrypt %d thread starting", (int)gkcrypt->index);

	ChiakiErrorCode err = chiaki_mutex_lock(&gkcrypt->key_buf_mutex);
	assert(err == CHIAKI_ERR_SUCCESS);
	while(1)
	{
		err = chiaki_cond_wait_pred(&gkcrypt->key_buf_cond, &gkcrypt->key_buf_mutex, key_buf_mutex_pred, gkcrypt);

		if(gkcrypt->key_buf_thread_stop || err != CHIAKI_ERR_SUCCESS)
			break;

		/*
		CHIAKI_LOGV(gkcrypt->log, "GKCrypt %d key buf size %#llx, start offset: %#llx, populated: %#llx, min key pos: %#llx, last key pos: %#llx, generating next chunk",
					(int)gkcrypt->index,
					(unsigned long long)gkcrypt->key_buf_size,
					(unsigned long long)gkcrypt->key_buf_start_offset,
					(unsigned long long)gkcrypt->key_buf_populated,
					(unsigned long long)gkcrypt->key_buf_key_pos_min,
					(unsigned long long)gkcrypt->last_key_pos);
		*/

		if(gkcrypt->last_key_pos > gkcrypt->key_buf_key_pos_min + gkcrypt->key_buf_populated)
		{
			// skip ahead if the last key pos is already beyond our buffer
			uint64_t key_pos = (gkcrypt->last_key_pos / KEY_BUF_CHUNK_SIZE) * KEY_BUF_CHUNK_SIZE;
			CHIAKI_LOGW(gkcrypt->log, "Already requested a higher key pos than in the buffer, skipping ahead from min %#llx to %#llx",
						(unsigned long long)gkcrypt->key_buf_key_pos_min,
						(unsigned long long)key_pos);
			gkcrypt->key_buf_key_pos_min = key_pos;
			gkcrypt->key_buf_start_offset = 0;
			gkcrypt->key_buf_populated = 0;
		}
		else if(gkcrypt->key_buf_populated == gkcrypt->key_buf_size)
		{
			gkcrypt->key_buf_start_offset = (gkcrypt->key_buf_start_offset + KEY_BUF_CHUNK_SIZE) % gkcrypt->key_buf_size;
			gkcrypt->key_buf_key_pos_min += KEY_BUF_CHUNK_SIZE;
			gkcrypt->key_buf_populated -= KEY_BUF_CHUNK_SIZE;
		}
		err = gkcrypt_generate_next_chunk(gkcrypt);
		if(err != CHIAKI_ERR_SUCCESS)
			break;
	}

	chiaki_mutex_unlock(&gkcrypt->key_buf_mutex);
	return NULL;
}

CHIAKI_EXPORT void chiaki_key_state_init(ChiakiKeyState *state)
{
	state->prev = 0;
}

CHIAKI_EXPORT uint64_t chiaki_key_state_request_pos(ChiakiKeyState *state, uint32_t low, bool commit)
{
	uint32_t prev_low = (uint32_t)state->prev;
	uint32_t high = (uint32_t)(state->prev >> 32);
	if(chiaki_seq_num_32_gt(low, prev_low) && low < prev_low)
		high++;
	else if(chiaki_seq_num_32_lt(low, prev_low) && low > prev_low && high)
		high--;
	uint64_t res = (((uint64_t)high) << 32) | ((uint64_t)low);
	if(commit)
		state->prev = res;
	return res;
}

CHIAKI_EXPORT void chiaki_key_state_commit(ChiakiKeyState *state, uint64_t prev)
{
	state->prev = prev;
}
