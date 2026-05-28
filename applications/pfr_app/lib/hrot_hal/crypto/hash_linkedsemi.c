/*
 * Copyright (c) 2022 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */

#include <zephyr/kernel.h>
#include <string.h>
#include <zephyr/sys/printk.h>
#include "mbedtls/sha256.h"
#include "mbedtls/sha512.h"
#include "hash_linkedsemi.h"

/** Internal state: one active context and current algorithm. */
static struct {
	enum hash_algo algo;
	uint8_t session_ready;
	mbedtls_sha256_context sha256;
	mbedtls_sha512_context sha512;
} hash_state;

/**
 * @brief Calculate a hash on a complete set of data.
 */
int hash_engine_sha_calculate(enum hash_algo algo, const uint8_t *data, size_t length,
			      uint8_t *hash, size_t hash_length)
{
	int ret = 0;

	switch (algo) {
	case CRYPTO_HASH_ALGO_SHA224: {
		mbedtls_sha256_context ctx;
		mbedtls_sha256_init(&ctx);
		ret = mbedtls_sha256_starts(&ctx, 1); /* is224 = 1 */
		if (ret == 0)
			ret = mbedtls_sha256_update(&ctx, data, length);
		if (ret == 0)
			ret = mbedtls_sha256_finish(&ctx, hash);
		mbedtls_sha256_free(&ctx);
		break;
	}
	case CRYPTO_HASH_ALGO_SHA256: {
		mbedtls_sha256_context ctx;
		mbedtls_sha256_init(&ctx);
		ret = mbedtls_sha256_starts(&ctx, 0); /* is224 = 0 */
		if (ret == 0)
			ret = mbedtls_sha256_update(&ctx, data, length);
		if (ret == 0)
			ret = mbedtls_sha256_finish(&ctx, hash);
		mbedtls_sha256_free(&ctx);
		break;
	}
	case CRYPTO_HASH_ALGO_SHA384: {
		mbedtls_sha512_context ctx;
		mbedtls_sha512_init(&ctx);
		ret = mbedtls_sha512_starts(&ctx, 1); /* is384 = 1 */
		if (ret == 0)
			ret = mbedtls_sha512_update(&ctx, data, length);
		if (ret == 0)
			ret = mbedtls_sha512_finish(&ctx, hash);
		mbedtls_sha512_free(&ctx);
		break;
	}
	case CRYPTO_HASH_ALGO_SHA512: {
		mbedtls_sha512_context ctx;
		mbedtls_sha512_init(&ctx);
		ret = mbedtls_sha512_starts(&ctx, 0); /* is384 = 0 */
		if (ret == 0)
			ret = mbedtls_sha512_update(&ctx, data, length);
		if (ret == 0)
			ret = mbedtls_sha512_finish(&ctx, hash);
		mbedtls_sha512_free(&ctx);
		break;
	}
	default:
		return -1;
	}

	return ret;
}

/**
 * @brief Configure the hash engine to process independent blocks of data.
 * Every call to start MUST be followed by either finish or cancel.
 */
int hash_engine_start(enum hash_algo algo)
{
	int ret = 0;

	hash_engine_cancel(); /* clear any previous session */

	hash_state.algo = algo;
	hash_state.session_ready = 0;

	switch (algo) {
	case CRYPTO_HASH_ALGO_SHA224:
		mbedtls_sha256_init(&hash_state.sha256);
		ret = mbedtls_sha256_starts(&hash_state.sha256, 1);
		break;
	case CRYPTO_HASH_ALGO_SHA256:
		mbedtls_sha256_init(&hash_state.sha256);
		ret = mbedtls_sha256_starts(&hash_state.sha256, 0);
		break;
	case CRYPTO_HASH_ALGO_SHA384:
		mbedtls_sha512_init(&hash_state.sha512);
		ret = mbedtls_sha512_starts(&hash_state.sha512, 1);
		break;
	case CRYPTO_HASH_ALGO_SHA512:
		mbedtls_sha512_init(&hash_state.sha512);
		ret = mbedtls_sha512_starts(&hash_state.sha512, 0);
		break;
	default:
		return -1;
	}

	if (ret == 0)
		hash_state.session_ready = 1;
	return ret;
}

/**
 * @brief Update the current hash operation with a block of data.
 */
int hash_engine_update(const uint8_t *data, size_t length)
{
	if (!hash_state.session_ready || data == NULL)
		return -1;

	switch (hash_state.algo) {
	case CRYPTO_HASH_ALGO_SHA224:
	case CRYPTO_HASH_ALGO_SHA256:
		return mbedtls_sha256_update(&hash_state.sha256, data, length);
	case CRYPTO_HASH_ALGO_SHA384:
	case CRYPTO_HASH_ALGO_SHA512:
		return mbedtls_sha512_update(&hash_state.sha512, data, length);
	default:
		return -1;
	}
}

/**
 * @brief Complete the current hash operation and get the digest.
 */
int hash_engine_finish(uint8_t *hash, size_t hash_length)
{
	int ret = 0;

	if (!hash_state.session_ready || hash == NULL)
		return -1;

	switch (hash_state.algo) {
	case CRYPTO_HASH_ALGO_SHA224:
	case CRYPTO_HASH_ALGO_SHA256:
		ret = mbedtls_sha256_finish(&hash_state.sha256, hash);
		mbedtls_sha256_free(&hash_state.sha256);
		break;
	case CRYPTO_HASH_ALGO_SHA384:
	case CRYPTO_HASH_ALGO_SHA512:
		ret = mbedtls_sha512_finish(&hash_state.sha512, hash);
		mbedtls_sha512_free(&hash_state.sha512);
		break;
	default:
		return -1;
	}

	hash_state.session_ready = 0;
	return ret;
}

/**
 * @brief Cancel an in-progress hash operation.
 */
void hash_engine_cancel(void)
{
	if (!hash_state.session_ready)
		return;

	switch (hash_state.algo) {
	case CRYPTO_HASH_ALGO_SHA224:
	case CRYPTO_HASH_ALGO_SHA256:
		mbedtls_sha256_free(&hash_state.sha256);
		break;
	case CRYPTO_HASH_ALGO_SHA384:
	case CRYPTO_HASH_ALGO_SHA512:
		mbedtls_sha512_free(&hash_state.sha512);
		break;
	default:
		break;
	}
	hash_state.session_ready = 0;
}

#if ZEPHYR_HASH_API_MIDLEYER_TEST_SUPPORT

static const char *const SHA_DISPLAY_MSG[] = {
	"SHA1",
	"SHA256",
	"SHA384",
	"SHA512",
};

struct hash_test_hmac_info {
	enum hash_algo shaAlgo;
	uint32_t hmacLength;
	const uint8_t *message;
	uint32_t messageSize;
	const uint8_t *key;
	uint32_t keySize;
	uint8_t *expected;
};

const struct hash_test_hmac_info HASH_TEST_CAL_SHA_INFO[] = {
	{
		.shaAlgo = CRYPTO_HASH_ALGO_SHA256,
		.hmacLength = (256 / 8),
		.message = (const uint8_t *)"Test",
		.messageSize = sizeof("Test") - 1,
		.expected = (uint8_t *)"\x53\x2e\xaa\xbd\x95\x74\x88\x0d\xbf\x76\xb9\xb8\xcc\x00\x83\x2c"
			"\x20\xa6\xec\x11\x3d\x68\x22\x99\x55\x0d\x7a\x6e\x0f\x34\x5e\x25",
	},
#ifdef HASH_ENABLE_SHA384
	{
		.shaAlgo = CRYPTO_HASH_ALGO_SHA384,
		.hmacLength = (384 / 8),
		.message = (const uint8_t *)"Test",
		.messageSize = sizeof("Test") - 1,
		.expected = (uint8_t *)"\x7b\x8f\x46\x54\x07\x6b\x80\xeb\x96\x39\x11\xf1\x9c\xfa\xd1\xaa"
			"\xf4\x28\x5e\xd4\x8e\x82\x6f\x6c\xde\x1b\x01\xa7\x9a\xa7\x3f\xad"
			"\xb5\x44\x6e\x66\x7f\xc4\xf9\x04\x17\x78\x2c\x91\x27\x05\x40\xf3",
	},
#endif
#ifdef HASH_ENABLE_SHA512
	{
		.shaAlgo = CRYPTO_HASH_ALGO_SHA512,
		.hmacLength = (512 / 8),
		.message = (const uint8_t *)"Test",
		.messageSize = sizeof("Test") - 1,
		.expected = (uint8_t *)"\xc6\xee\x9e\x33\xcf\x5c\x67\x15\xa1\xd1\x48\xfd\x73\xf7\x31\x88"
			"\x84\xb4\x1a\xdc\xb9\x16\x02\x1e\x2b\xc0\xe8\x00\xa5\xc5\xdd\x97"
			"\xf5\x14\x21\x78\xf6\xae\x88\xc8\xfd\xd9\x8e\x1a\xfb\x0c\xe4\xc8"
			"\xd2\xc5\x4b\x5f\x37\xb3\x0b\x7d\xa1\x99\x7b\xb3\x3b\x0b\x8a\x31",
	},
#endif
};

static int hash_test_start_new_hash_sha(void)
{
	int status, failure;
	uint8_t hash[512 / 8];

	printk("\n%s :\n", __func__);
	failure = 0;
	for (size_t i = 0; i < ARRAY_SIZE(HASH_TEST_CAL_SHA_INFO); i++) {
		status = hash_engine_start(HASH_TEST_CAL_SHA_INFO[i].shaAlgo);
		if (status) {
			printk(" X hash_engine_start failed !\n");
			failure = 1;
			continue;
		}
		status = hash_engine_update(HASH_TEST_CAL_SHA_INFO[i].message,
					   HASH_TEST_CAL_SHA_INFO[i].messageSize);
		if (status) {
			printk(" X engine.base.update failed ! index : %d status : %x\n", i, status);
			failure = 1;
			continue;
		}
		status = hash_engine_finish(hash, HASH_TEST_CAL_SHA_INFO[i].hmacLength);
		if (status) {
			printk(" X engine.base.finish failed ! index : %d status : %x\n", i, status);
			failure = 1;
			continue;
		}
		status = memcmp(HASH_TEST_CAL_SHA_INFO[i].expected, hash, HASH_TEST_CAL_SHA_INFO[i].hmacLength);
		if (status) {
			printk(" X not match ! index : %d status : %x\n", i, status);
			failure = 1;
			continue;
		}
		printk("index : %d %s PASS\n", i, SHA_DISPLAY_MSG[HASH_TEST_CAL_SHA_INFO[i].shaAlgo - 1]);
	}
	return failure;
}

static int hash_test_calculate_sha(void)
{
	int status, failure;
	uint8_t hash[512 / 8];

	failure = 0;
	printk("\n%s :\n", __func__);

	for (size_t i = 0; i < ARRAY_SIZE(HASH_TEST_CAL_SHA_INFO); i++) {
		status = hash_engine_sha_calculate(HASH_TEST_CAL_SHA_INFO[i].shaAlgo,
						   HASH_TEST_CAL_SHA_INFO[i].message,
						   HASH_TEST_CAL_SHA_INFO[i].messageSize,
						   hash, HASH_TEST_CAL_SHA_INFO[i].hmacLength);
		if (status) {
			printk(" X hash_calculate failed ! index : %d status : %x\n", i, status);
			failure = 1;
			continue;
		}
		status = memcmp(HASH_TEST_CAL_SHA_INFO[i].expected, hash, HASH_TEST_CAL_SHA_INFO[i].hmacLength);
		if (status) {
			printk(" X not match ! index : %d status : %x\n", i, status);
			failure = 1;
			continue;
		}
		printk("index : %d %s PASS\n", i, SHA_DISPLAY_MSG[HASH_TEST_CAL_SHA_INFO[i].shaAlgo - 1]);
	}
	return failure;
}

void hash_engine_function_test(void)
{
	uint8_t *status_string;

	status_string = (hash_test_calculate_sha()) ? ("FAIL") : ("PASS");
	printk("hash_test_calculate_sha : %s\n", status_string);
	status_string = (hash_test_start_new_hash_sha()) ? ("FAIL") : ("PASS");
	printk("hash_test_start_new_hash_sha : %s\n", status_string);
}

#endif /* ZEPHYR_HASH_API_MIDLEYER_TEST_SUPPORT */
