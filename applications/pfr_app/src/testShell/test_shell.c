/*
 * Copyright (c) 2026
 *
 * SPDX-License-Identifier: MIT
 */

#include <zephyr/device.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/util.h>
#include <zephyr/logging/log.h>
#include <stdint.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <spi_filter.h>
#include "gpio/gpio_aspeed.h"
#include "AspeedStateMachine/AspeedStateMachine.h"
#include "Smbus_mailbox/Smbus_mailbox.h"
#include "pfr/pfr_ufm.h"
#include "burn_flash/burn_1v8_flash.h"
#if defined(CONFIG_INTEL_PFR)
#include "intel_pfr/intel_pfr_definitions.h"
#include "intel_pfr/intel_pfr_provision.h"
#endif

LOG_MODULE_REGISTER(test_shell, LOG_LEVEL_INF);

/* Shell read_spif_flash 单次最大读取长度（字节），避免栈过大 */
#define TEST_SHELL_READ_SPIF_FLASH_MAX 512U

#define SPIF_DEV_NUM 4

static const char *const g_spif_dev_names[SPIF_DEV_NUM] = {
	"spif@40070000",
	"spif@40072000",
	"spif@40074000",
	"spif@40076000",
};

static const struct device *get_spif_dev_by_index(const struct shell *shell, int idx)
{
	const struct device *dev;

	if ((idx < 0) || (idx >= SPIF_DEV_NUM)) {
		shell_error(shell, "invalid spif index %d, expect 0~%d", idx, SPIF_DEV_NUM - 1);
		return NULL;
	}

	dev = device_get_binding(g_spif_dev_names[idx]);
	if (dev == NULL) {
		shell_error(shell, "cannot get device: %s", g_spif_dev_names[idx]);
		return NULL;
	}

	return dev;
}

static int parse_spif_index_or_all(const char *arg, bool *all, int *idx)
{
	char *endptr = NULL;

	if (strcmp(arg, "all") == 0) {
		*all = true;
		*idx = -1;
		return 0;
	}

	long tmp = strtol(arg, &endptr, 0);
	if ((endptr == NULL) || (*endptr != '\0')) {
		return -EINVAL;
	}

	if ((tmp < 0) || (tmp >= SPIF_DEV_NUM)) {
		return -ERANGE;
	}

	*all = false;
	*idx = (int)tmp;
	return 0;
}

static int cmd_spif_dump_command(const struct shell *shell, size_t argc, char **argv)
{
	bool all = false;
	int idx = -1;
	int rc = parse_spif_index_or_all(argv[1], &all, &idx);

	if (rc == -EINVAL || rc == -ERANGE) {
		shell_error(shell, "invalid spif selector '%s', use 0~%d or all", argv[1], SPIF_DEV_NUM - 1);
		return rc;
	}

	if (all) {
		for (int i = 0; i < SPIF_DEV_NUM; i++) {
			const struct device *dev = get_spif_dev_by_index(shell, i);

			if (dev == NULL) {
				return -ENODEV;
			}

			shell_print(shell, "spif[%d] (%s) allow command table:", i, g_spif_dev_names[i]);
			spim_dump_allow_command_table(dev);
		}
		return 0;
	}

	const struct device *dev = get_spif_dev_by_index(shell, idx);
	if (dev == NULL) {
		return -ENODEV;
	}

	shell_print(shell, "spif[%d] (%s) allow command table:", idx, g_spif_dev_names[idx]);
	spim_dump_allow_command_table(dev);
	return 0;
}

static int cmd_spif_dump_rw_addr(const struct shell *shell, size_t argc, char **argv)
{
	bool all = false;
	int idx = -1;
	int rc = parse_spif_index_or_all(argv[1], &all, &idx);

	if (rc == -EINVAL || rc == -ERANGE) {
		shell_error(shell, "invalid spif selector '%s', use 0~%d or all", argv[1], SPIF_DEV_NUM - 1);
		return rc;
	}

	if (all) {
		for (int i = 0; i < SPIF_DEV_NUM; i++) {
			const struct device *dev = get_spif_dev_by_index(shell, i);

			if (dev == NULL) {
				return -ENODEV;
			}

			shell_print(shell, "spif[%d] (%s) rw addr privilege table:", i, g_spif_dev_names[i]);
			spim_dump_rw_addr_privilege_table(dev);
		}
		return 0;
	}

	const struct device *dev = get_spif_dev_by_index(shell, idx);
	if (dev == NULL) {
		return -ENODEV;
	}

	shell_print(shell, "spif[%d] (%s) rw addr privilege table:", idx, g_spif_dev_names[idx]);
	spim_dump_rw_addr_privilege_table(dev);
	return 0;
}

static int cmd_spif_whitelist_set(const struct shell *shell, size_t argc, char **argv)
{
	bool all = false;
	int idx = -1;
	int rc = parse_spif_index_or_all(argv[1], &all, &idx);

	if (rc == -EINVAL || rc == -ERANGE) {
		shell_error(shell, "invalid spif selector '%s', use 0~%d or all", argv[1], SPIF_DEV_NUM - 1);
		return rc;
	}

	char *endptr = NULL;
	long num = strtol(argv[2], &endptr, 0);
	if ((endptr == NULL) || (*endptr != '\0') || (num < 0) || (num > 255)) {
		shell_error(shell, "invalid whitelist num '%s', use 0~255", argv[2]);
		return -EINVAL;
	}

	if (all) {
		for (int i = 0; i < SPIF_DEV_NUM; i++) {
			const struct device *dev = get_spif_dev_by_index(shell, i);

			if (dev == NULL) {
				return -ENODEV;
			}

			spif_memset_addr_whitelist(dev, (uint8_t)num);
			shell_print(shell, "spif[%d] (%s): whitelist set to %ld", i, g_spif_dev_names[i], num);
		}
		return 0;
	}

	const struct device *dev = get_spif_dev_by_index(shell, idx);
	if (dev == NULL) {
		return -ENODEV;
	}

	spif_memset_addr_whitelist(dev, (uint8_t)num);
	shell_print(shell, "spif[%d] (%s): whitelist set to %ld", idx, g_spif_dev_names[idx], num);
	return 0;
}

static int cmd_spif_add_allow_command(const struct shell *shell, size_t argc, char **argv)
{
	bool all = false;
	int idx = -1;
	int rc = parse_spif_index_or_all(argv[1], &all, &idx);

	if (rc == -EINVAL || rc == -ERANGE) {
		shell_error(shell, "invalid spif selector '%s', use 0~%d or all", argv[1], SPIF_DEV_NUM - 1);
		return rc;
	}

	char *endptr = NULL;
	long cmd = strtol(argv[2], &endptr, 0);
	if ((endptr == NULL) || (*endptr != '\0') || (cmd < 0) || (cmd > 0xFF)) {
		shell_error(shell, "invalid command '%s', use 0x00~0xFF", argv[2]);
		return -EINVAL;
	}

	if (all) {
		for (int i = 0; i < SPIF_DEV_NUM; i++) {
			const struct device *dev = get_spif_dev_by_index(shell, i);

			if (dev == NULL) {
				return -ENODEV;
			}

			rc = spim_add_allow_command(dev, (uint8_t)cmd, 0);
			if (rc) {
				shell_error(shell, "spif[%d] add cmd 0x%02lx failed: %d", i, cmd, rc);
			} else {
				shell_print(shell, "spif[%d]: add cmd 0x%02lx ok", i, cmd);
			}
		}
		return 0;
	}

	const struct device *dev = get_spif_dev_by_index(shell, idx);
	if (dev == NULL) {
		return -ENODEV;
	}

	rc = spim_add_allow_command(dev, (uint8_t)cmd, 0);
	if (rc) {
		shell_error(shell, "spif[%d] add cmd 0x%02lx failed: %d", idx, cmd, rc);
		return rc;
	}

	shell_print(shell, "spif[%d]: add cmd 0x%02lx ok", idx, cmd);
	return 0;
}

static int cmd_spif_remove_allow_command(const struct shell *shell, size_t argc, char **argv)
{
	bool all = false;
	int idx = -1;
	int rc = parse_spif_index_or_all(argv[1], &all, &idx);

	if (rc == -EINVAL || rc == -ERANGE) {
		shell_error(shell, "invalid spif selector '%s', use 0~%d or all", argv[1], SPIF_DEV_NUM - 1);
		return rc;
	}

	char *endptr = NULL;
	long cmd = strtol(argv[2], &endptr, 0);
	if ((endptr == NULL) || (*endptr != '\0') || (cmd < 0) || (cmd > 0xFF)) {
		shell_error(shell, "invalid command '%s', use 0x00~0xFF", argv[2]);
		return -EINVAL;
	}

	if (all) {
		for (int i = 0; i < SPIF_DEV_NUM; i++) {
			const struct device *dev = get_spif_dev_by_index(shell, i);

			if (dev == NULL) {
				return -ENODEV;
			}

			rc = spim_remove_allow_command(dev, (uint8_t)cmd);
			if (rc) {
				shell_error(shell, "spif[%d] remove cmd 0x%02lx failed: %d", i, cmd, rc);
			} else {
				shell_print(shell, "spif[%d]: remove cmd 0x%02lx ok", i, cmd);
			}
		}
		return 0;
	}

	const struct device *dev = get_spif_dev_by_index(shell, idx);
	if (dev == NULL) {
		return -ENODEV;
	}

	rc = spim_remove_allow_command(dev, (uint8_t)cmd);
	if (rc) {
		shell_error(shell, "spif[%d] remove cmd 0x%02lx failed: %d", idx, cmd, rc);
		return rc;
	}

	shell_print(shell, "spif[%d]: remove cmd 0x%02lx ok", idx, cmd);
	return 0;
}

static int parse_spim_mux_sel(const char *arg, enum spim_ext_mux_sel *sel)
{
	if (strcmp(arg, "rot") == 0 || strcmp(arg, "master") == 0) {
		*sel = SPIM_EXT_MUX_ROT;
		return 0;
	}
	if (strcmp(arg, "filter") == 0 || strcmp(arg, "bmc_pch") == 0 || strcmp(arg, "bmc") == 0) {
		*sel = SPIM_EXT_MUX_BMC_PCH;
		return 0;
	}
	return -EINVAL;
}

static int cmd_spif_mux(const struct shell *shell, size_t argc, char **argv)
{
	ARG_UNUSED(argc);

	bool all = false;
	int idx = -1;
	int rc = parse_spif_index_or_all(argv[1], &all, &idx);

	if (rc == -EINVAL || rc == -ERANGE) {
		shell_error(shell, "invalid spif selector '%s', use 0~%d or all", argv[1], SPIF_DEV_NUM - 1);
		return rc;
	}

	enum spim_ext_mux_sel mux_sel;

	rc = parse_spim_mux_sel(argv[2], &mux_sel);
	if (rc != 0) {
		shell_error(shell, "invalid mux '%s', use rot|master or filter|bmc_pch|bmc", argv[2]);
		return rc;
	}

	if (all) {
		for (int i = 0; i < SPIF_DEV_NUM; i++) {
			rc = switch_spim_mux(g_spif_dev_names[i], mux_sel);
			if (rc != 0) {
				shell_error(shell, "switch_spim_mux failed: %s rc=%d", g_spif_dev_names[i], rc);
				return rc;
			}
			shell_print(shell, "spif[%d] (%s): switch_spim_mux ok", i, g_spif_dev_names[i]);
		}
		return 0;
	}

	rc = switch_spim_mux(g_spif_dev_names[idx], mux_sel);
	if (rc != 0) {
		shell_error(shell, "switch_spim_mux failed: %s rc=%d", g_spif_dev_names[idx], rc);
		return rc;
	}

	shell_print(shell, "spif[%d] (%s): switch_spim_mux ok", idx, g_spif_dev_names[idx]);
	return 0;
}

static int cmd_erase_provision_flash(const struct shell *shell, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	int rc = erase_provision_flash();

	if (rc) {
		shell_error(shell, "erase_provision_flash failed: %d", rc);
		return rc;
	}

	shell_print(shell, "erase_provision_flash success");
	return 0;
}

struct ufm_item_info {
	const char *name;
	uint32_t offset;
	uint32_t size;
};

#if defined(CONFIG_INTEL_PFR)
static const struct ufm_item_info g_provision_ufm_items[] = {
	{ "UFM_STATUS", UFM_STATUS, 0x4 },
	{ "ROOT_KEY_HASH", ROOT_KEY_HASH, 0x30 },
	{ "PCH_ACTIVE_PFM_OFFSET", PCH_ACTIVE_PFM_OFFSET, 0x4 },
	{ "PCH_RECOVERY_REGION_OFFSET", PCH_RECOVERY_REGION_OFFSET, 0x4 },
	{ "PCH_STAGING_REGION_OFFSET", PCH_STAGING_REGION_OFFSET, 0x4 },
	{ "BMC_ACTIVE_PFM_OFFSET", BMC_ACTIVE_PFM_OFFSET, 0x4 },
	{ "BMC_RECOVERY_REGION_OFFSET", BMC_RECOVERY_REGION_OFFSET, 0x4 },
	{ "BMC_STAGING_REGION_OFFSET", BMC_STAGING_REGION_OFFSET, 0x4 },
	{ "PIT_PASSWORD", PIT_PASSWORD, 0x8 },
	{ "PIT_PCH_FW_HASH", PIT_PCH_FW_HASH, 0x40 },
	{ "PIT_BMC_FW_HASH", PIT_BMC_FW_HASH, 0x40 },
	{ "SVN_POLICY_FOR_CPLD_UPDATE", SVN_POLICY_FOR_CPLD_UPDATE, 0x8 },
	{ "SVN_POLICY_FOR_PCH_FW_UPDATE", SVN_POLICY_FOR_PCH_FW_UPDATE, 0x8 },
	{ "SVN_POLICY_FOR_BMC_FW_UPDATE", SVN_POLICY_FOR_BMC_FW_UPDATE, 0x8 },
	{ "KEY_CANCELLATION_POLICY_FOR_SIGNING_PCH_PFM",
	  KEY_CANCELLATION_POLICY_FOR_SIGNING_PCH_PFM, 0x10 },
	{ "KEY_CANCELLATION_POLICY_FOR_SIGNING_PCH_UPDATE_CAPSULE",
	  KEY_CANCELLATION_POLICY_FOR_SIGNING_PCH_UPDATE_CAPSULE, 0x10 },
	{ "KEY_CANCELLATION_POLICY_FOR_SIGNING_BMC_PFM",
	  KEY_CANCELLATION_POLICY_FOR_SIGNING_BMC_PFM, 0x10 },
	{ "KEY_CANCELLATION_POLICY_FOR_SIGNING_BMC_UPDATE_CAPSULE",
	  KEY_CANCELLATION_POLICY_FOR_SIGNING_BMC_UPDATE_CAPSULE, 0x10 },
	{ "KEY_CANCELLATION_POLICY_FOR_SIGNING_CPLD_UPDATE_CAPSULE",
	  KEY_CANCELLATION_POLICY_FOR_SIGNING_CPLD_UPDATE_CAPSULE, 0x10 },
#if defined(CONFIG_PFR_SPDM_ATTESTATION)
	{ "KEY_CANCELLATION_POLICY_FOR_AFM", KEY_CANCELLATION_POLICY_FOR_AFM, 0x10 },
	{ "SVN_POLICY_FOR_AFM", SVN_POLICY_FOR_AFM, 0x8 },
	{ "AFM_STAGING_REGION_OFFSET", AFM_STAGING_REGION_OFFSET, 0x4 },
#endif
};
#endif

static int cmd_ufm_read_provision(const struct shell *shell, size_t argc, char **argv)
{
	ARG_UNUSED(argc);

#if defined(CONFIG_INTEL_PFR)
	if ((strcmp(argv[1], "list") == 0) || (strcmp(argv[1], "--list") == 0)) {
		shell_print(shell, "Supported PROVISION_UFM items:");
		for (size_t i = 0; i < ARRAY_SIZE(g_provision_ufm_items); i++) {
			shell_print(shell, "  %-56s off=0x%03x size=0x%x",
				    g_provision_ufm_items[i].name,
				    g_provision_ufm_items[i].offset,
				    g_provision_ufm_items[i].size);
		}
		return 0;
	}

	const struct ufm_item_info *item = NULL;
	for (size_t i = 0; i < ARRAY_SIZE(g_provision_ufm_items); i++) {
		if (strcmp(argv[1], g_provision_ufm_items[i].name) == 0) {
			item = &g_provision_ufm_items[i];
			break;
		}
	}

	if (item == NULL) {
		shell_error(shell, "unknown item '%s'. Use: test ufm_read list", argv[1]);
		return -EINVAL;
	}

	if (item->size > 128U) {
		shell_error(shell, "item size too large: 0x%x", item->size);
		return -EINVAL;
	}

	uint8_t buf[128] = { 0 };
	int rc = ufm_read(PROVISION_UFM, item->offset, buf, item->size);
	if (rc != 0) {
		shell_error(shell, "ufm_read failed: item=%s off=0x%x size=0x%x rc=%d",
			    item->name, item->offset, item->size, rc);
		return rc;
	}

	shell_print(shell, "%s: off=0x%x size=0x%x", item->name, item->offset, item->size);
	shell_hexdump(shell, buf, item->size);
	return 0;
#else
	shell_error(shell, "cmd only available when CONFIG_INTEL_PFR is enabled");
	return -ENOTSUP;
#endif
}

static int cmd_asm_event(const struct shell *shell, size_t argc, char **argv, void *data)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

	enum aspeed_pfr_event evt = (enum aspeed_pfr_event)((uint32_t)data & 0x000000FF);
	uint32_t evt_data = ((uint32_t)data & 0xFFFFFF00) >> 8;

	shell_print(shell, "Sending event[%d] evt_data[%08x]", evt, evt_data);
	GenerateStateMachineEvent(evt, (void *)evt_data);

	return 0;
}

static int cmd_asm_ufm_status(const struct shell *shell, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);

#if defined(CONFIG_INTEL_PFR)
	CPLD_STATUS cpld_update_status;

	ufm_read(UPDATE_STATUS_UFM, UPDATE_STATUS_ADDRESS,
		 (uint8_t *)&cpld_update_status, sizeof(CPLD_STATUS));

	shell_print(shell, "CpldStatus = 0x%02x", cpld_update_status.CpldStatus);
	shell_print(shell, "BmcStatus = 0x%02x", cpld_update_status.BmcStatus);
	shell_print(shell, "PchStatus = 0x%02x", cpld_update_status.PchStatus);
	shell_print(shell, "DecommissionFlag = 0x%02x", cpld_update_status.DecommissionFlag);
	shell_print(shell, "CpldRecovery = 0x%02x", cpld_update_status.CpldRecovery);
	shell_print(shell, "BmcToPchStatus = 0x%02x", cpld_update_status.BmcToPchStatus);
	shell_print(shell, "Region[0].ActiveRegion = %02x", cpld_update_status.Region[0].ActiveRegion);
	shell_print(shell, "Region[0].Recoveryregion = %02x", cpld_update_status.Region[0].Recoveryregion);
	shell_print(shell, "Region[1].ActiveRegion = %02x", cpld_update_status.Region[1].ActiveRegion);
	shell_print(shell, "Region[1].Recoveryregion = %02x", cpld_update_status.Region[1].Recoveryregion);
	shell_print(shell, "Region[2].ActiveRegion = %02x", cpld_update_status.Region[2].ActiveRegion);
	shell_print(shell, "Region[2].Recoveryregion = %02x", cpld_update_status.Region[2].Recoveryregion);
	shell_print(shell, "Attestation = %02x", cpld_update_status.AttestationFlag);
#else
	shell_error(shell, "cmd only available when CONFIG_INTEL_PFR is enabled");
	return -ENOTSUP;
#endif

	return 0;
}

/*
 * Shell 使用的 SPIF 编号与 burn_1v8_flash 一致：1~4 对应设备树 spif1~spif4。
 */
static int parse_spif_idx_1_based(const struct shell *shell, const char *arg, uint8_t *out_idx)
{
	char *endptr = NULL;
	unsigned long v = strtoul(arg, &endptr, 0);

	if ((endptr == NULL) || (*endptr != '\0')) {
		shell_error(shell, "invalid spif index '%s'", arg);
		return -EINVAL;
	}

	if ((v < 1UL) || (v > 4UL)) {
		shell_error(shell, "spif index must be 1~4 (spif1~spif4), got %lu", v);
		return -EINVAL;
	}

	*out_idx = (uint8_t)v;
	return 0;
}

/*
 * test copy_flash <src_spif 1-4> <src_addr> <dst_spif 1-4> <dst_addr> <size>
 * 地址与长度须与 burn 模块擦写粒度对齐（默认 4096 字节）。
 */
static int cmd_copy_flash(const struct shell *shell, size_t argc, char **argv)
{
	ARG_UNUSED(argc);

	uint8_t src_spif;
	uint8_t dst_spif;
	char *endptr = NULL;

	if (parse_spif_idx_1_based(shell, argv[1], &src_spif) != 0) {
		return -EINVAL;
	}

	unsigned long src_addr = strtoul(argv[2], &endptr, 0);
	if ((endptr == NULL) || (*endptr != '\0')) {
		shell_error(shell, "invalid src_addr '%s'", argv[2]);
		return -EINVAL;
	}

	if (parse_spif_idx_1_based(shell, argv[3], &dst_spif) != 0) {
		return -EINVAL;
	}

	endptr = NULL;
	unsigned long dst_addr = strtoul(argv[4], &endptr, 0);
	if ((endptr == NULL) || (*endptr != '\0')) {
		shell_error(shell, "invalid dst_addr '%s'", argv[4]);
		return -EINVAL;
	}

	endptr = NULL;
	unsigned long size = strtoul(argv[5], &endptr, 0);
	if ((endptr == NULL) || (*endptr != '\0')) {
		shell_error(shell, "invalid size '%s'", argv[5]);
		return -EINVAL;
	}

	if (size > UINT32_MAX || src_addr > UINT32_MAX || dst_addr > UINT32_MAX) {
		shell_error(shell, "address or size too large");
		return -EINVAL;
	}

	int rc = burn_1v8_flash_region_copy(src_spif, (uint32_t)src_addr, dst_spif, (uint32_t)dst_addr,
					    (uint32_t)size);

	if (rc != 0) {
		shell_error(shell, "copy_flash failed: %d", rc);
		return rc;
	}

	shell_print(shell, "copy_flash ok: spif%u 0x%08lx -> spif%u 0x%08lx, len 0x%08lx", src_spif,
		    src_addr, dst_spif, dst_addr, size);
	return 0;
}

/*
 * test read_spif_flash <spif 1-4> <addr> <len>
 * len 不超过 TEST_SHELL_READ_SPIF_FLASH_MAX，打印 hex dump。
 */
static int cmd_read_spif_flash(const struct shell *shell, size_t argc, char **argv)
{
	ARG_UNUSED(argc);

	uint8_t spif_idx;
	char *endptr = NULL;

	if (parse_spif_idx_1_based(shell, argv[1], &spif_idx) != 0) {
		return -EINVAL;
	}

	unsigned long addr = strtoul(argv[2], &endptr, 0);
	if ((endptr == NULL) || (*endptr != '\0')) {
		shell_error(shell, "invalid addr '%s'", argv[2]);
		return -EINVAL;
	}

	endptr = NULL;
	unsigned long len = strtoul(argv[3], &endptr, 0);
	if ((endptr == NULL) || (*endptr != '\0')) {
		shell_error(shell, "invalid len '%s'", argv[3]);
		return -EINVAL;
	}

	if ((len == 0UL) || (len > TEST_SHELL_READ_SPIF_FLASH_MAX)) {
		shell_error(shell, "len must be 1~%u", TEST_SHELL_READ_SPIF_FLASH_MAX);
		return -EINVAL;
	}

	uint8_t buf[TEST_SHELL_READ_SPIF_FLASH_MAX];

	int rc = burn_1v8_flash_region_read(spif_idx, (uint32_t)addr, buf, (size_t)len);

	if (rc != 0) {
		shell_error(shell, "read_spif_flash failed: %d", rc);
		return rc;
	}

	shell_print(shell, "spif%u flash @ 0x%08lx, len %lu:", spif_idx, addr, len);
	shell_hexdump(shell, buf, (size_t)len);
	return 0;
}

SHELL_SUBCMD_DICT_SET_CREATE(sub_asm_event, cmd_asm_event,
	(INIT_DONE, INIT_DONE, "INIT_DONE"),
	(VERIFY_UNPROVISIONED, VERIFY_UNPROVISIONED, "VERIFY_UNPROVISIONED"),
	(VERIFY_FAILED, VERIFY_FAILED, "VERIFY_FAILED"),
	(VERIFY_DONE, VERIFY_DONE, "VERIFY_DONE"),
	(RECOVERY_DONE, RECOVERY_DONE, "RECOVERY_DONE"),
	(RECOVERY_FAILED, RECOVERY_FAILED, "RECOVERY_FAILED"),
	(RESET_DETECTED, RESET_DETECTED, "RESET_DETECTED"),
	(UPDATE_DONE, UPDATE_DONE, "UPDATE_DONE"),
	(UPDATE_FAILED, UPDATE_FAILED, "UPDATE_FAILED"),
	(PROVISION_CMD, PROVISION_CMD, "PROVISION_CMD"),
	(BMC_CHECKPOINT_COMPLETE, (WDT_CHECKPOINT | (BmcCheckpoint << 8) | (CompletingExecutionBlock << 16)),
	 "BMC boot complete"),
	(UPDATE_REQUESTED_BMC_BMC_ACT, (UPDATE_REQUESTED | ((BmcUpdateIntent << 8) | (BmcActiveUpdate << 16))),
	 "UPDATE_REQUESTED_BMC_BMC_ACT"),
	(UPDATE_REQUESTED_BMC_BMC_RCV, (UPDATE_REQUESTED | ((BmcUpdateIntent << 8) | (BmcRecoveryUpdate << 16))),
	 "UPDATE_REQUESTED_BMC_BMC_RCV"),
	(UPDATE_REQUESTED_BMC_PCH_ACT, (UPDATE_REQUESTED | ((BmcUpdateIntent << 8) | (PchActiveUpdate << 16))),
	 "UPDATE_REQUESTED_BMC_PCH_ACT"),
	(UPDATE_REQUESTED_BMC_PCH_RCV, (UPDATE_REQUESTED | ((BmcUpdateIntent << 8) | (PchRecoveryUpdate << 16))),
	 "UPDATE_REQUESTED_BMC_PCH_RCV"),
	(UPDATE_REQUESTED_BMC_PFR_ACT, (UPDATE_REQUESTED | ((BmcUpdateIntent << 8) | (HROTActiveUpdate << 16))),
	 "UPDATE_REQUESTED_BMC_PFR_ACT"),
	(UPDATE_REQUESTED_BMC_PFR_RCV, (UPDATE_REQUESTED | ((BmcUpdateIntent << 8) | (HROTRecoveryUpdate << 16))),
	 "UPDATE_REQUESTED_BMC_PFR_RCV"),
	(UPDATE_REQUESTED_BMC_PFR_ACTRCV,
	 (UPDATE_REQUESTED | ((BmcUpdateIntent << 8) | (HROTActiveAndRecoveryUpdate << 16))),
	 "UPDATE_REQUESTED_BMC_PFR_ACTRCV"),
	(UPDATE_REQUESTED_PCH_PCH_ACT, (UPDATE_REQUESTED | ((PchUpdateIntent << 8) | (PchActiveUpdate << 16))),
	 "UPDATE_REQUESTED_PCH_PCH_ACT"),
	(UPDATE_REQUESTED_PCH_PCH_RCV, (UPDATE_REQUESTED | ((PchUpdateIntent << 8) | (PchRecoveryUpdate << 16))),
	 "UPDATE_REQUESTED_PCH_PCH_RCV")
#if defined(CONFIG_PFR_SPDM_ATTESTATION)
	,(ATTESTATION_FAILED, ATTESTATION_FAILED, "ATTESTATION_FAILED")
#endif
);

SHELL_STATIC_SUBCMD_SET_CREATE(sub_spif_dump_cmds,
	SHELL_CMD_ARG(command, NULL, "<idx|all>: dump allow command table", cmd_spif_dump_command, 2, 0),
	SHELL_CMD_ARG(rw_addr, NULL, "<idx|all>: dump rw addr privilege table", cmd_spif_dump_rw_addr, 2, 0),
	SHELL_SUBCMD_SET_END
);

SHELL_STATIC_SUBCMD_SET_CREATE(sub_spif_whitelist_cmds,
	SHELL_CMD_ARG(set, NULL, "<idx|all> <num>: set addr whitelist num", cmd_spif_whitelist_set, 3, 0),
	SHELL_SUBCMD_SET_END
);

SHELL_STATIC_SUBCMD_SET_CREATE(sub_spif_command_cmds,
	SHELL_CMD_ARG(add, NULL, "<idx|all> <cmd_hex>: add allow command", cmd_spif_add_allow_command, 3, 0),
	SHELL_CMD_ARG(remove, NULL, "<idx|all> <cmd_hex>: remove allow command", cmd_spif_remove_allow_command, 3, 0),
	SHELL_SUBCMD_SET_END
);

SHELL_STATIC_SUBCMD_SET_CREATE(sub_spif_cmds,
	SHELL_CMD(dump, &sub_spif_dump_cmds, "dump tables", NULL),
	SHELL_CMD(command, &sub_spif_command_cmds, "allow command operations", NULL),
	SHELL_CMD(whitelist, &sub_spif_whitelist_cmds, "addr whitelist operations", NULL),
	SHELL_CMD_ARG(mux, NULL,
		      "<idx|all> <rot|master|filter|bmc_pch|bmc>: SPI monitor GPIO mux (switch_spim_mux)",
		      cmd_spif_mux, 3, 0),
	SHELL_SUBCMD_SET_END
);

SHELL_STATIC_SUBCMD_SET_CREATE(sub_asm_cmds,
	SHELL_CMD(event, &sub_asm_event, "State machine event injection", NULL),
	SHELL_CMD(ufm_status, NULL, "Dump UFM status flag for update flow", cmd_asm_ufm_status),
	SHELL_SUBCMD_SET_END
);

SHELL_STATIC_SUBCMD_SET_CREATE(sub_test_cmds,
	SHELL_CMD(asm, &sub_asm_cmds, "Aspeed state machine test commands", NULL),
	SHELL_CMD(spif, &sub_spif_cmds, "SPIF controls", NULL),
	SHELL_CMD_ARG(copy_flash, NULL,
		      "Copy NOR via SPIF master: copy_flash <src_spif 1-4> <src_addr> "
		      "<dst_spif 1-4> <dst_addr> <size> (align to burn chunk, default 4096)",
		      cmd_copy_flash, 6, 0),
	SHELL_CMD_ARG(read_spif_flash, NULL,
		      "Read NOR via SPIF master: read_spif_flash <spif 1-4> <addr> <len> (len<="
		      STRINGIFY(TEST_SHELL_READ_SPIF_FLASH_MAX) ")",
		      cmd_read_spif_flash, 4, 0),
	SHELL_CMD_ARG(ufm_read, NULL,
		      "Read PROVISION_UFM by item name. Usage: test ufm_read <ITEM|list>",
		      cmd_ufm_read_provision, 2, 0),
	SHELL_CMD_ARG(erase_provision_flash, NULL, "erase provision flash", cmd_erase_provision_flash, 1, 0),
	SHELL_SUBCMD_SET_END
);

SHELL_CMD_REGISTER(test, &sub_test_cmds, "Test shell commands", NULL);
