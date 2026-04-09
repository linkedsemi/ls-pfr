/*
 * Copyright (c) 2026
 *
 * SPDX-License-Identifier: MIT
 */

#include <zephyr/device.h>
#include <zephyr/shell/shell.h>
#include <zephyr/logging/log.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <spi_filter.h>
#include "Smbus_mailbox/Smbus_mailbox.h"

LOG_MODULE_REGISTER(test_shell, LOG_LEVEL_INF);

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
	SHELL_SUBCMD_SET_END
);

SHELL_STATIC_SUBCMD_SET_CREATE(sub_test_cmds,
	SHELL_CMD(spif, &sub_spif_cmds, "SPIF controls", NULL),
	SHELL_CMD_ARG(erase_provision_flash, NULL, "erase provision flash", cmd_erase_provision_flash, 1, 0),
	SHELL_SUBCMD_SET_END
);

SHELL_CMD_REGISTER(test, &sub_test_cmds, "Test shell commands", NULL);
