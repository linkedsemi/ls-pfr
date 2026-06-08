/*
 * Copyright (c) 2022 ASPEED Technology Inc.
 * Copyright (c) 2026 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */
#include <zephyr/logging/log.h>

#include "Smbus_mailbox/Smbus_mailbox.h"
#include "mctp.h"
#include "plat_mctp.h"
#include "mctp/port/mctp_port.h"

LOG_MODULE_REGISTER(plat_mctp, LOG_LEVEL_DBG);

#define I2C_ADDR_ROT_FOR_BMC 0x40
#define I2C_ADDR_ROT_FOR_PCH 0x48
#define MCTP_EID_BMC 0x0a
#define MCTP_EID_PCH 0x0b

extern const struct device *gSwMbxDev;

static mctp_smbus_port smbus_port[] = {
	{
		.conf.smbus_conf.bus = I2C_BUS_BMC,
		.conf.smbus_conf.rot_addr = I2C_ADDR_ROT_FOR_BMC,
		.conf.smbus_conf.mbx_port = 0,
	},
	{
		.conf.smbus_conf.bus = I2C_BUS_PCH,
		.conf.smbus_conf.rot_addr = I2C_ADDR_ROT_FOR_PCH,
		.conf.smbus_conf.mbx_port = 1,
	},
};

K_SEM_DEFINE(mctp_fifo_state_sem, 0, 1);

mctp *find_mctp_by_smbus(uint8_t bus)
{
	for (size_t i = 0; i < ARRAY_SIZE(smbus_port); ++i) {
		if (smbus_port[i].conf.smbus_conf.bus == bus) {
			return smbus_port[i].mctp_inst;
		}
	}

	return NULL;
}

void plat_mctp_init(void)
{
	LOG_INF("plat_mctp_init");
	int rc;

	// if (!gSwMbxDev) {
	// 	LOG_ERR("SW mailbox device is not ready");
	// 	return;
	// }

	swmbx_update_fifo(gSwMbxDev, &mctp_fifo_state_sem, 2, MCTPWriteFIFO, 0xF0,
			  SWMBX_FIFO_NOTIFY_STOP, true);
	swmbx_flush_fifo(gSwMbxDev, MCTPWriteFIFO);

	for (size_t i = 0; i < ARRAY_SIZE(smbus_port); ++i) {
		mctp_smbus_port *port = &smbus_port[i];

		LOG_DBG("smbus port %d", i);
		LOG_DBG("bus = %x, rot_addr = %x", port->conf.smbus_conf.bus, port->conf.smbus_conf.rot_addr);

		port->mctp_inst = mctp_init();
		if (!port->mctp_inst) {
			LOG_ERR("mctp_init failed at port %d", (int)i);
			continue;
		}

		k_sem_init(&port->mctp_inst->rx_fifo_in_data_sem, 0, 1);
		swmbx_update_notify(gSwMbxDev, port->conf.smbus_conf.mbx_port,
				    &port->mctp_inst->rx_fifo_in_data_sem, MCTPWriteFIFO, true);
		port->mctp_inst->sw_mbx_dev = gSwMbxDev;

		rc = mctp_set_medium_configure(port->mctp_inst, MCTP_MEDIUM_TYPE_SMBUS, port->conf);
		if (rc != MCTP_SUCCESS) {
			LOG_ERR("mctp_set_medium_configure failed at port %d", (int)i);
			continue;
		}

		rc = mctp_protocol_stack_init(port->mctp_inst, port->conf.smbus_conf.bus,
					      (i == 0) ? MCTP_EID_BMC : MCTP_EID_PCH);
		if (rc != 0) {
			LOG_ERR("mctp protocol stack init failed at port %d: %d", (int)i, rc);
			continue;
		}

		rc = mctp_start(port->mctp_inst);
		if (rc != MCTP_SUCCESS) {
			LOG_ERR("mctp_start failed at port %d", (int)i);
		}
	}
}
