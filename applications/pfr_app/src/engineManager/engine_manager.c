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

#if defined(CONFIG_INTEL_PFR)
struct ufm_default_entry {
	uint32_t offset;
	uint32_t len;
	const uint8_t *data;
};

static const uint8_t g_default_ufm_status[4] = { 0x00 };
static const uint8_t g_default_root_key_hash[48] = {
	0x4d, 0x5b, 0xa2, 0xda, 0x8d, 0xc7, 0x50, 0xf2,
	0x45, 0x45, 0xda, 0x3d, 0x09, 0x13, 0x4a, 0xec,
	0x97, 0x95, 0x5b, 0x6e, 0xf8, 0x32, 0xd1, 0xa2,
	0x75, 0x03, 0x60, 0x5f, 0xb0, 0xf6, 0x77, 0xb6,
	0xd4, 0x44, 0x64, 0x75, 0x05, 0xe9, 0x4e, 0x86,
	0xcf, 0x3c, 0xe8, 0x86, 0x21, 0xe2, 0x82, 0x9d
};
static const uint32_t g_default_pch_active_pfm_offset = 0x40000;
static const uint32_t g_default_pch_recovery_region_offset = 0x44000;
static const uint32_t g_default_pch_staging_region_offset = 0x64000;
static const uint32_t g_default_bmc_active_pfm_offset = 0x40000;
static const uint32_t g_default_bmc_recovery_region_offset = 0x44000;
static const uint32_t g_default_bmc_staging_region_offset = 0x64000;
static const uint8_t g_default_pit_password[8] = { 0 };
static const uint8_t g_default_pit_pch_fw_hash[64] = { 0 };
static const uint8_t g_default_pit_bmc_fw_hash[64] = { 0 };
static const uint8_t g_default_svn_policy_for_cpld_update[8] = { 0 };
static const uint8_t g_default_svn_policy_for_pch_fw_update[8] = { 0 };
static const uint8_t g_default_svn_policy_for_bmc_fw_update[8] = { 0 };
static const uint8_t g_default_key_cancel_sign_pch_pfm[16] = { 0 };
static const uint8_t g_default_key_cancel_sign_pch_update_capsule[16] = { 0 };
static const uint8_t g_default_key_cancel_sign_bmc_pfm[16] = { 0 };
static const uint8_t g_default_key_cancel_sign_bmc_update_capsule[16] = { 0 };
static const uint8_t g_default_key_cancel_sign_cpld_update_capsule[16] = { 0 };

static const struct ufm_default_entry g_provision_ufm_defaults[] = {
	{ UFM_STATUS, 4, g_default_ufm_status },
	{ ROOT_KEY_HASH, 48, g_default_root_key_hash },
	{ PCH_ACTIVE_PFM_OFFSET, 4, (const uint8_t *)&g_default_pch_active_pfm_offset },
	{ PCH_RECOVERY_REGION_OFFSET, 4, (const uint8_t *)&g_default_pch_recovery_region_offset },
	{ PCH_STAGING_REGION_OFFSET, 4, (const uint8_t *)&g_default_pch_staging_region_offset },
	{ BMC_ACTIVE_PFM_OFFSET, 4, (const uint8_t *)&g_default_bmc_active_pfm_offset },
	{ BMC_RECOVERY_REGION_OFFSET, 4, (const uint8_t *)&g_default_bmc_recovery_region_offset },
	{ BMC_STAGING_REGION_OFFSET, 4, (const uint8_t *)&g_default_bmc_staging_region_offset },
	{ PIT_PASSWORD, 8, g_default_pit_password },
	{ PIT_PCH_FW_HASH, 64, g_default_pit_pch_fw_hash },
	{ PIT_BMC_FW_HASH, 64, g_default_pit_bmc_fw_hash },
	{ SVN_POLICY_FOR_CPLD_UPDATE, 8, g_default_svn_policy_for_cpld_update },
	{ SVN_POLICY_FOR_PCH_FW_UPDATE, 8, g_default_svn_policy_for_pch_fw_update },
	{ SVN_POLICY_FOR_BMC_FW_UPDATE, 8, g_default_svn_policy_for_bmc_fw_update },
	{ KEY_CANCELLATION_POLICY_FOR_SIGNING_PCH_PFM, 16, g_default_key_cancel_sign_pch_pfm },
	{ KEY_CANCELLATION_POLICY_FOR_SIGNING_PCH_UPDATE_CAPSULE, 16, g_default_key_cancel_sign_pch_update_capsule },
	{ KEY_CANCELLATION_POLICY_FOR_SIGNING_BMC_PFM, 16, g_default_key_cancel_sign_bmc_pfm },
	{ KEY_CANCELLATION_POLICY_FOR_SIGNING_BMC_UPDATE_CAPSULE, 16, g_default_key_cancel_sign_bmc_update_capsule },
	{ KEY_CANCELLATION_POLICY_FOR_SIGNING_CPLD_UPDATE_CAPSULE, 16, g_default_key_cancel_sign_cpld_update_capsule },
};

static int normalize_provision_ufm_default_values(void)
{
	int status = 0;
	bool needs_reinit = false;
	uint8_t data[64];
	uint8_t merged[PROVISION_UFM_SIZE];

	for (size_t i = 0; i < ARRAY_SIZE(g_provision_ufm_defaults); i++) {
		const uint32_t offset = g_provision_ufm_defaults[i].offset;
		const uint32_t len = g_provision_ufm_defaults[i].len;
		const uint8_t *expected = g_provision_ufm_defaults[i].data;
		status = ufm_read(PROVISION_UFM, offset, data, len);
		if (status) {
			LOG_ERR("ufm_read failed at 0x%x, status=%d", offset, status);
			return status;
		}
		if (memcmp(data, expected, len) != 0) {
			needs_reinit = true;
			break;
		}
	}

	if (!needs_reinit) {
		return 0;
	}

	/*
	 * set_provision_data_in_flash() 每次都会：读整区 -> 整区擦除 -> 合并 -> 写整区。
	 * 循环多次 ufm_write 会反复擦除，易导致中间状态丢失或最终与预期不一致。
	 * 在内存中拼好 PROVISION_UFM_SIZE 镜像后，只写一次。
	 */
	memset(merged, 0xFF, sizeof(merged));
	for (size_t i = 0; i < ARRAY_SIZE(g_provision_ufm_defaults); i++) {
		const uint32_t offset = g_provision_ufm_defaults[i].offset;
		const uint32_t len = g_provision_ufm_defaults[i].len;
		const uint8_t *expected = g_provision_ufm_defaults[i].data;

		if (offset + len > sizeof(merged)) {
			LOG_ERR("default entry %zu overflows merged buffer", i);
			return -EINVAL;
		}
		memcpy(merged + offset, expected, len);
	}

	status = ufm_write(PROVISION_UFM, 0, merged, sizeof(merged));
	if (status) {
		LOG_ERR("ufm_write full image failed, status=%d", status);
		return status;
	}

	status = ufm_read(PROVISION_UFM, UFM_STATUS, data, 4);
	if (status) {
		LOG_ERR("ufm_read verify UFM_STATUS failed, status=%d", status);
		return status;
	}
	LOG_HEXDUMP_INF(data, 4, "UFM_STATUS after normalize (verify)");
	if (data[0] != g_default_ufm_status[0]) {
		LOG_ERR("UFM_STATUS verify mismatch: got 0x%02x expect 0x%02x", data[0],
			g_default_ufm_status[0]);
		return -EIO;
	}

	return 0;
}
#endif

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

#if defined(CONFIG_INTEL_PFR)
	// status = normalize_provision_ufm_default_values();
	// if (status)
	// 	return status;
#endif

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
