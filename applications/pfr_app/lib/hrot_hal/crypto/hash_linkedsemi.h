/*
 * Copyright (c) 2022 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#define ZEPHYR_HASH_API_MIDLEYER_TEST_SUPPORT 1    // non-zero for support hash functions testing

/**
 * Hash algorithm (values aligned for compatibility with callers).
 */
enum hash_algo {
	CRYPTO_HASH_ALGO_SHA224 = 1,
	CRYPTO_HASH_ALGO_SHA256 = 2,
	CRYPTO_HASH_ALGO_SHA384 = 3,
	CRYPTO_HASH_ALGO_SHA512 = 4,
};

#if ZEPHYR_HASH_API_MIDLEYER_TEST_SUPPORT
void hash_engine_function_test(void);     /* hash functions testing */
#endif

int hash_engine_sha_calculate(enum hash_algo algo, const uint8_t *data, size_t length,
			      uint8_t *hash, size_t hash_length);
int hash_engine_start(enum hash_algo algo);
int hash_engine_update(const uint8_t *data, size_t length);
int hash_engine_finish(uint8_t *hash, size_t hash_length);
void hash_engine_cancel(void);
