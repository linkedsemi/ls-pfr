/*
 * Copyright (c) 2022 ASPEED Technology Inc.
 * Copyright (c) 2026 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */
#include <string.h>
#include <zephyr/logging/log.h>

#include "Smbus_mailbox/Smbus_mailbox.h"
#include "i2c/i2c_util.h"
#include "mctp.h"

LOG_MODULE_REGISTER(mctp_smbus, LOG_LEVEL_DBG);

static uint16_t mctp_smbus_read(void *mctp_p, void *msg_p)
{
	mctp *mctp_inst = (mctp *)mctp_p;
	mctp_packet *packet = (mctp_packet *)msg_p;
	uint8_t fifo_data;
	uint16_t data_idx = 1;
	int status;

	if (!mctp_inst || !packet) {
		return MCTP_ERROR;
	}

	status = k_sem_take(&mctp_inst->rx_fifo_in_data_sem, K_FOREVER);
	if (status != 0) {
		return MCTP_ERROR;
	}

	packet->data[0] = MCTPWriteFIFO;
	packet->dest_addr = mctp_inst->medium_conf.smbus_conf.rot_addr;
	packet->pkt_size = 1;

	while (data_idx < MCTP_MAX_PKT_SIZE) {
		status = swmbx_read(mctp_inst->sw_mbx_dev, true, MCTPWriteFIFO, &fifo_data);
		if (status != 0) {
			break;
		}

		packet->data[data_idx++] = fifo_data;
		packet->pkt_size++;
	}

	if (data_idx >= MCTP_MAX_PKT_SIZE) {
		LOG_ERR("mctp packet overflow");
		return MCTP_ERROR;
	}

	LOG_DBG("dest_addr: 0x%02x, pkt_size: %d", packet->dest_addr, packet->pkt_size);
	LOG_HEXDUMP_DBG(packet->data, packet->pkt_size, "data: ");

	return MCTP_SUCCESS;
}

static uint16_t mctp_smbus_write(void *mctp_p, void *msg_p)
{
	mctp *mctp_inst = (mctp *)mctp_p;
	mctp_tx_msg *tx_msg = (mctp_tx_msg *)msg_p;
	I2C_MSG i2c_msg = { 0 };
	int status;

	if (!mctp_inst || !tx_msg || tx_msg->ext_params.type != MCTP_MEDIUM_TYPE_SMBUS) {
		return MCTP_ERROR;
	}

	if (!tx_msg->buf || !tx_msg->len || tx_msg->len > I2C_BUFF_SIZE) {
		return MCTP_ERROR;
	}

	i2c_msg.bus = mctp_inst->medium_conf.smbus_conf.bus;
	i2c_msg.target_addr = tx_msg->ext_params.smbus_ext_params.addr;
	i2c_msg.tx_len = tx_msg->len;
	memcpy(i2c_msg.data, tx_msg->buf, tx_msg->len);
	LOG_DBG("bus: %d, addr: 0x%02x, txlen: %d", i2c_msg.bus, i2c_msg.target_addr, i2c_msg.tx_len);
	LOG_HEXDUMP_DBG(i2c_msg.data, i2c_msg.tx_len, "data: ");

	status = i2c_master_write(&i2c_msg, 5);
	if (status) {
		LOG_ERR("i2c_master_write failed: %d", status);
		return MCTP_ERROR;
	}

	return MCTP_SUCCESS;
}

uint8_t mctp_smbus_init(mctp *mctp_inst, mctp_medium_conf medium_conf)
{
	if (!mctp_inst) {
		return MCTP_ERROR;
	}

	mctp_inst->medium_conf = medium_conf;
	mctp_inst->read_data = mctp_smbus_read;
	mctp_inst->write_data = mctp_smbus_write;
	return MCTP_SUCCESS;
}

uint8_t mctp_smbus_deinit(mctp *mctp_inst)
{
	if (!mctp_inst) {
		return MCTP_ERROR;
	}

	mctp_inst->read_data = NULL;
	mctp_inst->write_data = NULL;
	memset(&mctp_inst->medium_conf, 0, sizeof(mctp_inst->medium_conf));
	return MCTP_SUCCESS;
}
