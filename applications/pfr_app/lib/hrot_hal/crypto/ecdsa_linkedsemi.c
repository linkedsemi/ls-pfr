/*
 * Copyright (c) 2022 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 *
 * ECDSA P-384 HAL using mbedtls (replaces Linkedsemi OTBN).
 */

#include <zephyr/logging/log.h>
#include "mbedtls/ecdsa.h"
#include "mbedtls/ecp.h"
#include "mbedtls/error.h"
#include "mbedtls/bignum.h"
#include "ecdsa_linkedsemi.h"

LOG_MODULE_REGISTER(ecdsa_linkedsemi, LOG_LEVEL_INF);

/* P-384: 384 bits = 48 bytes for scalar/field elements and digest */
#define P384_BYTE_SIZE 48

/**
 * Verify SHA384 digest against EC signature (secp384r1) using mbedtls.
 *
 * @return 0 on success, non-zero on failure.
 */
int linkedsemi_ecdsa_verify_middlelayer(uint8_t *public_key_x, uint8_t *public_key_y,
				    const uint8_t *digest, size_t length,
				    uint8_t *signature_r, uint8_t *signature_s)
{
	mbedtls_ecdsa_context ctx_verify;
	mbedtls_mpi r;
	mbedtls_mpi s;
	uint8_t z = 1;
	int ret = 1;

	if (public_key_x == NULL || public_key_y == NULL || digest == NULL ||
	    signature_r == NULL || signature_s == NULL)
		return ret;

	if (length != P384_BYTE_SIZE) {
		LOG_ERR("digest length not supported: %zu (expect %d)", length, P384_BYTE_SIZE);
		return ret;
	}

	mbedtls_ecdsa_init(&ctx_verify);
	mbedtls_mpi_init(&r);
	mbedtls_mpi_init(&s);

	ret = mbedtls_ecp_group_load(&ctx_verify.MBEDTLS_PRIVATE(grp), MBEDTLS_ECP_DP_SECP384R1);
	if (ret != 0) {
		LOG_ERR("mbedtls_ecp_group_load failed: -0x%x", (unsigned int)-ret);
		goto cleanup;
	}

	ret = mbedtls_mpi_read_binary(&ctx_verify.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(X),
				      public_key_x, length);
	if (ret != 0)
		goto cleanup;
	ret = mbedtls_mpi_read_binary(&ctx_verify.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Y),
				      public_key_y, length);
	if (ret != 0)
		goto cleanup;
	ret = mbedtls_mpi_read_binary(&ctx_verify.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Z), &z, 1);
	if (ret != 0)
		goto cleanup;

	ret = mbedtls_mpi_read_binary(&r, signature_r, length);
	if (ret != 0)
		goto cleanup;
	ret = mbedtls_mpi_read_binary(&s, signature_s, length);
	if (ret != 0)
		goto cleanup;

	ret = mbedtls_ecdsa_verify(&ctx_verify.MBEDTLS_PRIVATE(grp), digest, length,
				   &ctx_verify.MBEDTLS_PRIVATE(Q), &r, &s);
	if (ret != 0)
		LOG_ERR("mbedtls_ecdsa_verify failed: -0x%x", (unsigned int)-ret);

cleanup:
	mbedtls_mpi_free(&s);
	mbedtls_mpi_free(&r);
	mbedtls_ecdsa_free(&ctx_verify);

	// char err_str[128];
	// mbedtls_strerror(ret, err_str, sizeof(err_str));
	// LOG_ERR("mbedtls_ecdsa_verify ret = %d (%s)", ret, err_str);

	return ret;
}
