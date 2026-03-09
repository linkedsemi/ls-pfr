/*
 * Copyright (c) 2022 ASPEED Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 *
 * ECDSA P-384 HAL using Linkedsemi OTBN (ported from samples/crypto/otbn/otbn_ecc_p384).
 */

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/logging/log.h>

#include <zephyr/crypto/ls_otbn_ecc_p384.h>

#include "ecdsa_aspeed.h"

LOG_MODULE_REGISTER(ecdsa_aspeed, CONFIG_LOG_DEFAULT_LEVEL);

/* P-384 curve: 384 bits = 48 bytes for scalar/field elements and digest */
#define P384_BYTE_SIZE 48

#if DT_NODE_EXISTS(DT_NODELABEL(ecc_p384))
#define ECC_P384_DEV DEVICE_DT_GET(DT_NODELABEL(ecc_p384))
#else
#define ECC_P384_DEV NULL
#endif

/**
 * Verify SHA384 digest against EC signature (secp384r1).
 * Uses OTBN ecc_p384 API (same as otbn_ecc_p384 sample).
 *
 * @return 0 on success, non-zero on failure.
 */
static const struct device *get_ecc_p384_dev(void)
{
	if (ECC_P384_DEV != NULL && device_is_ready(ECC_P384_DEV)) {
		return ECC_P384_DEV;
	}
	return device_get_binding("ecc_p384");
}

int aspeed_ecdsa_verify_middlelayer(uint8_t *public_key_x, uint8_t *public_key_y,
	const uint8_t *digest, size_t length, uint8_t *signature_r, uint8_t *signature_s)
{
	int ret = 1;
	const struct device *dev = get_ecc_p384_dev();
	if (dev == NULL) {
		LOG_ERR("ecc_p384 device not found");
		return ret;
	}

	if (length != P384_BYTE_SIZE) {
		LOG_ERR("digest length not supported: %zu (expect %d)", length, P384_BYTE_SIZE);
		return ret;
	}

	struct ecc_p384_pkt pkt_p384 = {
		.m = (uint8_t *)digest,
		.m_len = length,
		.r = signature_r,
		.r_len = length,
		.s = signature_s,
		.s_len = length,
	};

	static struct ecc_p384_ctx ctx_p384;
	struct ecc_p384_key key_p384 = {
		.qx = (char *)public_key_x,
		.qy = (char *)public_key_y,
		.d = NULL,
	};

	ret = ecc_p384_begin_session(dev, &ctx_p384, &key_p384);
	if (ret) {
		LOG_ERR("ecc_p384_begin_session failed: %d", ret);
		return ret;
	}

	ret = ecc_p384_verify(&ctx_p384, &key_p384, &pkt_p384);
	ecc_p384_free_session(dev, &ctx_p384);

	if (ret) {
		LOG_ERR("ecc_p384_verify failed: %d", ret);
	}
	return ret;
}
