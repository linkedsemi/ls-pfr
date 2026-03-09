/*
 * Copyright (c) 2022 ASPEED Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 *
 * Set WAIT_FOR_DO_CRYPTO=1 / WAIT_FOR_DO_FLASH=1 to enable full crypto/flash init.
 * When 0 (default), stub implementations are used.
 */
#ifndef WAIT_FOR_DO_CRYPTO
#define WAIT_FOR_DO_CRYPTO 0
#endif
#ifndef WAIT_FOR_DO_FLASH
#define WAIT_FOR_DO_FLASH 0
#endif

#include <assert.h>
#include <zephyr/logging/log.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>

#include "engine_manager.h"

#if WAIT_FOR_DO_CRYPTO || WAIT_FOR_DO_FLASH
#include <zephyr/drivers/i2c/pfr/i2c_filter.h>
#include "Smbus_mailbox/Smbus_mailbox.h"
#include "common/common.h"
#if defined(CONFIG_INTEL_PFR)
#include "intel_pfr/intel_pfr_verification.h"
#include "intel_pfr/intel_pfr_pfm_manifest.h"
#include "intel_pfr/intel_pfr_provision.h"
#include "intel_pfr/intel_pfr_definitions.h"
#endif
#if defined(CONFIG_CERBERUS_PFR)
#include "cerberus_pfr/cerberus_pfr_verification.h"
#include "cerberus_pfr/cerberus_pfr_provision.h"
#include "cerberus_pfr/cerberus_pfr_definitions.h"
#endif
#include "manifestProcessor/manifestProcessor.h"
#include "gpio/gpio_aspeed.h"
#include "pfr/pfr_util.h"
#endif
#if WAIT_FOR_DO_CRYPTO
#include "crypto/hash_wrapper.h"
#endif
#if WAIT_FOR_DO_FLASH
#include "flash/flash_wrapper.h"
#endif

LOG_MODULE_REGISTER(engine, CONFIG_LOG_DEFAULT_LEVEL);

static int initialize_crypto(void)
{
#if WAIT_FOR_DO_CRYPTO
	int status = 0;

	status = hash_wrapper_init(get_hash_engine_instance());
	if (status)
		return status;
#if defined(CONFIG_CERBERUS_PFR)
	status = rsa_wrapper_init(getRsaEngineInstance());
#endif

	return status;
#else
	LOG_DBG("WAIT_FOR_DO: initialize_crypto (stub)");
	return 0;
#endif
}

static int initialize_flash(void)
{
#if WAIT_FOR_DO_FLASH
	int status = flash_master_wrapper_init(getFlashEngineWrapper());
	if (status)
		return status;

	status = flash_wrapper_init(getSpiEngineWrapper(), getFlashEngineWrapper(), getSpiEngineStateWrapper());

	return status;
#else
	LOG_DBG("WAIT_FOR_DO: initialize_flash (stub)");
	return 0;
#endif
}

int initializeEngines(void)
{
	int status = 0;

	status = initialize_flash();
	assert(status == 0);
	status = initialize_crypto();
	assert(status == 0);

	return status;
}

