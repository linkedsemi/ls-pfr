/*
 * Copyright (c) 2022 ASPEED Technology Inc.
 * Copyright (c) 2026 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */
#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/printk.h>

#include <app_version.h>

#include "LinkedsemiStateMachine/LinkedsemiStateMachine.h"
#include "burn_flash/burn_1v8_flash.h"


LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);


int main(void)
{
	LOG_INF("PFR SDK version: %s", APP_VERSION_STRING);
	LOG_INF("SPI test start on %s", CONFIG_BOARD);

	/* Keep original PFR flow available when needed */
	LinkedsemiStateMachine();
	return 0;
}
