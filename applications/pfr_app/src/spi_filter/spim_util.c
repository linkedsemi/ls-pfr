/*
 * Copyright (c) 2024 ASPEED Technology Inc.
 * Copyright (c) 2026 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */

#include "zephyr/logging/log.h"
#include <stdbool.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/drivers/spi_nor.h>
#include <spi_filter/spim_util.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>

#include <zephyr/logging/log_core.h>

LOG_MODULE_REGISTER(spim_util, LOG_LEVEL_WRN);

void SPI_Monitor_Enable(const char *dev_name, bool enabled)
{
	const struct device *dev_m = NULL;

	dev_m = device_get_binding(dev_name);
	if (dev_m == NULL) {
		printk("%s: unable to bind %s\n", __FUNCTION__, dev_name);
		return ;
	}
	if (enabled) {
		/* 过滤并且监控 */
		spif_switch_to_filter(dev_m);
		spif_operation_mode_config(dev_m, true);
		spif_passthrough_analog_mux_enable(dev_m, true);
	} else {
		/* 单监控，不过滤 */
		spif_switch_to_filter(dev_m);
		spif_operation_mode_config(dev_m, false);
		spif_passthrough_analog_mux_enable(dev_m, true);
	}
}

int Set_SPI_Filter_RW_Region(const char *dev_name, enum addr_priv_rw_select rw_select, enum addr_priv_op op, mm_reg_t addr, uint32_t len)
{
	int ret = 0;
	const struct device *dev_m = NULL;

	dev_m = device_get_binding(dev_name);
	if (dev_m == NULL) {
		printk("%s: unable to bind %s\n", __FUNCTION__, dev_name);
		return -1;
	}
	LOG_INF("rw_select: %d, op: %d, addr: %lx, len: %x", rw_select, op, (unsigned long)addr, len);
	ret = spim_address_privilege_config(dev_m, rw_select, op, addr, len);
	return ret;
}
