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

#include <zephyr/logging/log.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <errno.h>
#include <string.h>

#include "engine_manager.h"
#include "common/common.h"
#include "pfr/pfr_ufm.h"

#if WAIT_FOR_DO_CRYPTO || WAIT_FOR_DO_FLASH
#include <zephyr/drivers/i2c/pfr/i2c_filter.h>
#include "Smbus_mailbox/Smbus_mailbox.h"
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

#include "crypto/hash_wrapper.h"

#include "flash/flash_wrapper.h"
#if defined(CONFIG_INTEL_PFR)
#include "intel_pfr/intel_pfr_provision.h"
#include "intel_pfr/intel_pfr_definitions.h"
#endif

LOG_MODULE_REGISTER(engine_manager, LOG_LEVEL_INF);


static int initialize_crypto(void)
{

	int status = 0;

	// status = hash_wrapper_init(get_hash_engine_instance());
	status = hash_wrapper_init(get_hash_engine_instance());
	if (status)
		return status;
#if defined(CONFIG_CERBERUS_PFR)
	status = rsa_wrapper_init(getRsaEngineInstance());
#endif

	return status;
}

static int initialize_flash(void)
{
	int status = flash_master_wrapper_init(getFlashEngineWrapper());
	if (status)
		return status;

#if defined(CONFIG_SPI_DMA_SUPPORT_ASPEED) || defined(CONFIG_SPI_WRITE_DMA_SUPPORT_ASPEED)
	init_flash_rw_buf_mutex();
#endif

	status = flash_wrapper_init(getSpiEngineWrapper(), getFlashEngineWrapper(), getSpiEngineStateWrapper());
	if (status)
		return status;

	return 0;
}

int initializeEngines(void)
{
	int status = 0;

	status = initialize_flash();
	LOG_INF("initialize_flash status: %d", status);
	// assert(status == 0);
	status = initialize_crypto();
	// assert(status == 0);

	return status;
}
