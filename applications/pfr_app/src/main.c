/*
 * SPI test entry for Linkedsemi QSH
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/printk.h>

#include "LinkedsemiStateMachine/LinkedsemiStateMachine.h"
#include "burn_flash/burn_1v8_flash.h"


LOG_MODULE_REGISTER(main, LOG_LEVEL_INF);


int main(void)
{
	LOG_INF("SPI test start on %s", CONFIG_BOARD);

	// ret = burn_1v8_flash_copy_run();
	// if (ret != 0) {
	// 	LOG_ERR("burn_1v8_flash_copy_run failed: %d", ret);
	// }

	/* Keep original PFR flow available when needed */
	LinkedsemiStateMachine();
	return 0;
}
