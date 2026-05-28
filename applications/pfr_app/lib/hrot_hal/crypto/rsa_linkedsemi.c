/*
 * Copyright (c) 2022 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/errno.h>
#include "mbedtls/rsa.h"
#include "rsa_linkedsemi.h"

LOG_MODULE_REGISTER(rsa_middle_linkedsemi, CONFIG_LOG_DEFAULT_LEVEL);



/* Copy public exponent (uint32_t, e.g. 65537) to big-endian bytes, return length */
static size_t exponent_to_be(const unsigned char *e, uint32_t e_bits, uint8_t *out, size_t out_max)
{
	uint32_t exp;
	size_t len;

	if (e == NULL || e_bits == 0 || out_max < 4)
		return 0;
	exp = *(const uint32_t *)e;
	/* Big-endian: high byte first */
	out[0] = (uint8_t)(exp >> 24);
	out[1] = (uint8_t)(exp >> 16);
	out[2] = (uint8_t)(exp >> 8);
	out[3] = (uint8_t)(exp);
	len = 4;
	while (len > 1 && out[0] == 0) {
		memmove(out, out + 1, len - 1);
		len--;
	}
	return len;
}


int decrypt_linkedsemi(const struct rsa_key *key, const uint8_t *encrypted, size_t in_length,
		    uint8_t *decrypted, size_t out_length)
{
	mbedtls_rsa_context ctx;
	size_t n_len, e_len, d_len;
	uint8_t e_buf[4];
	int ret;

	if (key == NULL || key->m == NULL || key->d == NULL || encrypted == NULL || decrypted == NULL)
		return -EINVAL;

	n_len = (key->m_bits + 7) / 8;
	d_len = (key->d_bits + 7) / 8;
	if (in_length != n_len || out_length < n_len)
		return -EINVAL;

	e_len = exponent_to_be(key->e, key->e_bits, e_buf, sizeof(e_buf));
	if (e_len == 0)
		return -EINVAL;

	mbedtls_rsa_init(&ctx);
	ret = mbedtls_rsa_import_raw(&ctx,
				    key->m, n_len,
				    NULL, 0, NULL, 0,
				    key->d, d_len,
				    e_buf, e_len);
	if (ret != 0)
		goto cleanup;

	ret = mbedtls_rsa_complete(&ctx);
	if (ret != 0)
		goto cleanup;

	/* PKCS#1 v1.5 decrypt (no RNG for private op) */
	ret = mbedtls_rsa_private(&ctx, NULL, NULL, encrypted, decrypted);
cleanup:
	mbedtls_rsa_free(&ctx);
	if (ret != 0)
		LOG_ERR("rsa decrypt fail: -0x%x", (unsigned int)-ret);
	return (ret == 0) ? 0 : -EINVAL;
}

int sig_verify_linkedsemi(const struct rsa_key *key, const uint8_t *signature, int sig_length,
		      const uint8_t *match, size_t match_length)
{
	mbedtls_rsa_context ctx;
	size_t n_len, e_len;
	uint8_t e_buf[4];
	unsigned char *plain_text = NULL;
	int ret;

	if (key == NULL || key->m == NULL || key->e == NULL || signature == NULL || match == NULL)
		return -EINVAL;

	n_len = (key->m_bits + 7) / 8;
	if (sig_length <= 0 || (size_t)sig_length != n_len || match_length > (size_t)sig_length)
		return -EINVAL;

	plain_text = (unsigned char *)k_malloc((size_t)sig_length);
	if (plain_text == NULL)
		return -ENOMEM;

	e_len = exponent_to_be(key->e, key->e_bits, e_buf, sizeof(e_buf));
	if (e_len == 0) {
		ret = -EINVAL;
		goto cleanup;
	}

	mbedtls_rsa_init(&ctx);
	ret = mbedtls_rsa_import_raw(&ctx,
				    key->m, n_len,
				    NULL, 0, NULL, 0, NULL, 0,
				    e_buf, e_len);
	if (ret != 0)
		goto cleanup;

	ret = mbedtls_rsa_complete(&ctx);
	if (ret != 0)
		goto cleanup;

	/* Decrypt signature (public key op) to get PKCS#1 v1.5 padded digest */
	ret = mbedtls_rsa_public(&ctx, signature, plain_text);
	if (ret != 0) {
		LOG_ERR("rsa_public fail: -0x%x", (unsigned int)-ret);
		ret = -EINVAL;
		goto cleanup;
	}

	/* Compare last match_length bytes of padded result with expected digest */
	ret = (memcmp(plain_text + (size_t)sig_length - match_length, match, match_length) != 0)
	      ? -EINVAL : 0;
	if (ret != 0)
		LOG_HEXDUMP_ERR(plain_text, (size_t)sig_length, "result text:");
	else
		LOG_DBG("signature verification successful");

cleanup:
	if (plain_text != NULL)
		k_free(plain_text);
	mbedtls_rsa_free(&ctx);
	return ret;
}
