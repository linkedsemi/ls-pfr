/*
 * Copyright (c) 2022 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 *
 * ECDSA P-384 HAL (OTBN), ported from samples/crypto/otbn/otbn_ecc_p384.
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

/** Verify digest against P-384 signature (48-byte digest, 48-byte r/s). Returns 0 on success. */
int linkedsemi_ecdsa_verify_middlelayer(uint8_t *public_key_x, uint8_t *public_key_y,
	const uint8_t *digest, size_t length, uint8_t *signature_r, uint8_t *signature_s);
