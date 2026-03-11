/*
 * Copyright (c) 2022 ASPEED Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */
#include <string.h>
#include "common.h"

/* 仅保留 hash engine；其余由 COMMON_FULL_IMPLEMENTED 控制，待后续补充 */
struct hash_engine hashEngine;				/**< Hashing engine for validation. */

#if defined(COMMON_FULL_IMPLEMENTED) && (COMMON_FULL_IMPLEMENTED)

struct manifest_flash manifestFlash;
struct signature_verification signatureVerification;	/**< PFM signature verification. */
struct rsa_engine_wrapper rsaEngineWrapper;

// Zephyr Ported structures
struct spi_engine_wrapper spiEngineWrapper;
struct spi_engine_state_wrapper spiEngineStateWrapper;
struct flash_master_wrapper flashEngineWrapper;

static uint8_t hashStorage[RSA_MAX_KEY_LENGTH] __aligned(16);

struct flash *getFlashDeviceInstance(void)
{
	return &spiEngineWrapper.spi.base;
}

struct manifest_flash *getManifestFlashInstance(void)
{
        return &manifestFlash;
}

struct signature_verification *getSignatureVerificationInstance(void)
{
	return &signatureVerification;
}

struct rsa_engine_wrapper *getRsaEngineInstance(void)
{
	return &rsaEngineWrapper;
}

struct spi_engine_wrapper *getSpiEngineWrapper(void)
{
	return &spiEngineWrapper;
}

struct spi_engine_state_wrapper *getSpiEngineStateWrapper(void)
{
	return &spiEngineStateWrapper;
}

struct flash_master_wrapper *getFlashEngineWrapper(void)
{
	return &flashEngineWrapper;
}

uint8_t *getNewHashStorage(void)
{
	memset(hashStorage, 0, RSA_MAX_KEY_LENGTH);

	return hashStorage;
}

#else /* !COMMON_FULL_IMPLEMENTED */

/* 桩实现，待 COMMON_FULL_IMPLEMENTED=1 后由上面实现替代 */

struct flash *getFlashDeviceInstance(void) { return NULL; }
struct manifest_flash *getManifestFlashInstance(void) { return NULL; }
struct signature_verification *getSignatureVerificationInstance(void) { return NULL; }
struct rsa_engine_wrapper *getRsaEngineInstance(void) { return NULL; }
struct spi_engine_wrapper *getSpiEngineWrapper(void) { return NULL; }
struct spi_engine_state_wrapper *getSpiEngineStateWrapper(void) { return NULL; }
struct flash_master_wrapper *getFlashEngineWrapper(void) { return NULL; }
uint8_t *getNewHashStorage(void) { return NULL; }

#endif /* COMMON_FULL_IMPLEMENTED */

struct hash_engine *get_hash_engine_instance(void)
{
	return &hashEngine;
}

