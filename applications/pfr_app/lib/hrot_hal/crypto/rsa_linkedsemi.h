/*
 * Copyright (c) 2022 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

/**
 * RSA key layout used by the wrapper to pass public/private key material.
 * Compatible with the previous Zephyr driver key format.
 */
struct rsa_key {
	const unsigned char *m;   /**< Modulus (big-endian) */
	uint32_t m_bits;          /**< Modulus length in bits */
	const unsigned char *e;   /**< Public exponent (big-endian or host byte order) */
	uint32_t e_bits;          /**< Public exponent length in bits */
	const unsigned char *d;   /**< Private exponent (optional, for decrypt) */
	uint32_t d_bits;          /**< Private exponent length in bits */
};

int decrypt_linkedsemi(const struct rsa_key *key, const uint8_t *encrypted, size_t in_length,
		  uint8_t *decrypted, size_t out_length);
int sig_verify_linkedsemi(const struct rsa_key *key, const uint8_t *signature, int sig_length,
		      const uint8_t *match, size_t match_length);
