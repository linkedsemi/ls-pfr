/*
 * Copyright (c) 2022 ASPEED Technology Inc.
 * Copyright (c) 2026 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 *
 * Set WAIT_FOR_DO_CRYPTO=1 / WAIT_FOR_DO_FLASH=1 to enable full crypto/flash init.
 * When 0 (default), stub implementations are used.
 */

#include <zephyr/logging/log.h>
#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <errno.h>
#include <string.h>

#include "engine_manager.h"
#include "common/common.h"
#include "pfr/pfr_ufm.h"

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
