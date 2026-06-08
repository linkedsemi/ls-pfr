/*
 * Copyright (c) 2022 ASPEED Technology Inc.
 * Copyright (c) 2026 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */
#include <stdio.h>
#include <string.h>
#include <zephyr/logging/log.h>

#include "mctp.h"

LOG_MODULE_DECLARE(mctp, LOG_LEVEL_DBG);

static uint8_t set_thread_name(mctp *mctp_inst)
{
	int status;

	if (!mctp_inst) {
		return MCTP_ERROR;
	}

	if (mctp_inst->medium_type != MCTP_MEDIUM_TYPE_SMBUS) {
		return MCTP_ERROR;
	}

	mctp_smbus_conf *smbus_conf = &mctp_inst->medium_conf.smbus_conf;
	status = snprintf((char *)mctp_inst->mctp_rx_task_name, sizeof(mctp_inst->mctp_rx_task_name),
			  "mctprx_%02x_%02x", smbus_conf->bus, smbus_conf->rot_addr);
	if (status < 0) {
		return MCTP_ERROR;
	}

	status = snprintf((char *)mctp_inst->mctp_tx_task_name, sizeof(mctp_inst->mctp_tx_task_name),
			  "mctptx_%02x_%02x", smbus_conf->bus, smbus_conf->rot_addr);
	return (status < 0) ? MCTP_ERROR : MCTP_SUCCESS;
}

static uint8_t mctp_medium_init(mctp *mctp_inst, mctp_medium_conf medium_conf)
{
	if (!mctp_inst) {
		return MCTP_ERROR;
	}

	if (mctp_inst->medium_type == MCTP_MEDIUM_TYPE_SMBUS) {
		return mctp_smbus_init(mctp_inst, medium_conf);
	}

	return MCTP_ERROR;
}

static uint8_t mctp_medium_deinit(mctp *mctp_inst)
{
	if (!mctp_inst) {
		return MCTP_ERROR;
	}

	if (mctp_inst->medium_type == MCTP_MEDIUM_TYPE_SMBUS) {
		return mctp_smbus_deinit(mctp_inst);
	}

	return MCTP_SUCCESS;
}

static void mctp_rx_task(void *arg, void *dummy0, void *dummy1)
{
	ARG_UNUSED(dummy0);
	ARG_UNUSED(dummy1);

	mctp *mctp_inst = (mctp *)arg;
	if (!mctp_inst || !mctp_inst->read_data) {
		return;
	}

	LOG_INF("%s start %p", __func__, mctp_inst);

	while (1) {
		(void)cmd_channel_receive_and_process(&mctp_inst->mctp_cmd_channel,
						      &mctp_inst->mctp_interface, -1);
	}
}

static void mctp_tx_task(void *arg, void *dummy0, void *dummy1)
{
	ARG_UNUSED(dummy0);
	ARG_UNUSED(dummy1);

	mctp *mctp_inst = (mctp *)arg;
	if (!mctp_inst || !mctp_inst->write_data) {
		return;
	}

	LOG_INF("%s start %p", __func__, mctp_inst);

	while (1) {
		mctp_tx_msg mctp_msg = { 0 };
		int ret = k_msgq_get(&mctp_inst->mctp_tx_queue, &mctp_msg, K_FOREVER);
		uint16_t write_ret;
		if (ret || !mctp_msg.buf || !mctp_msg.len) {
			if (mctp_msg.buf) {
				k_free(mctp_msg.buf);
			}
			continue;
		}

		write_ret = mctp_inst->write_data(mctp_inst, &mctp_msg);
		if (write_ret != MCTP_SUCCESS) {
			LOG_ERR("mctp tx failed: addr=0x%02x len=%d ret=0x%x",
				mctp_msg.ext_params.smbus_ext_params.addr, mctp_msg.len, write_ret);
		}
		k_free(mctp_msg.buf);
	}
}

mctp *mctp_init(void)
{
	mctp *mctp_inst = (mctp *)k_malloc(sizeof(*mctp_inst));
	if (!mctp_inst) {
		return NULL;
	}

	memset(mctp_inst, 0, sizeof(*mctp_inst));
	mctp_inst->medium_type = MCTP_MEDIUM_TYPE_UNKNOWN;
	return mctp_inst;
}

uint8_t mctp_deinit(mctp *mctp_inst)
{
	if (!mctp_inst) {
		return MCTP_ERROR;
	}

	mctp_stop(mctp_inst);
	(void)mctp_medium_deinit(mctp_inst);
	k_free(mctp_inst);
	return MCTP_SUCCESS;
}

uint8_t mctp_set_medium_configure(mctp *mctp_inst, MCTP_MEDIUM_TYPE medium_type,
				  mctp_medium_conf medium_conf)
{
	if (!mctp_inst) {
		return MCTP_ERROR;
	}

	if (medium_type <= MCTP_MEDIUM_TYPE_UNKNOWN || medium_type >= MCTP_MEDIUM_TYPE_MAX) {
		return MCTP_ERROR;
	}

	mctp_inst->medium_type = medium_type;
	if (mctp_medium_init(mctp_inst, medium_conf) == MCTP_SUCCESS) {
		return MCTP_SUCCESS;
	}

	(void)mctp_medium_deinit(mctp_inst);
	mctp_inst->medium_type = MCTP_MEDIUM_TYPE_UNKNOWN;
	return MCTP_ERROR;
}

uint8_t mctp_get_medium_configure(mctp *mctp_inst, MCTP_MEDIUM_TYPE *medium_type,
				  mctp_medium_conf *medium_conf)
{
	if (!mctp_inst || !medium_type || !medium_conf) {
		return MCTP_ERROR;
	}

	*medium_type = mctp_inst->medium_type;
	*medium_conf = mctp_inst->medium_conf;
	return MCTP_SUCCESS;
}

uint8_t mctp_stop(mctp *mctp_inst)
{
	if (!mctp_inst) {
		return MCTP_ERROR;
	}

	if (mctp_inst->mctp_rx_task_tid) {
		k_thread_abort(mctp_inst->mctp_rx_task_tid);
		mctp_inst->mctp_rx_task_tid = NULL;
	}

	if (mctp_inst->mctp_tx_task_tid) {
		k_thread_abort(mctp_inst->mctp_tx_task_tid);
		mctp_inst->mctp_tx_task_tid = NULL;
	}

	if (mctp_inst->mctp_tx_queue.buffer_start) {
		k_free(mctp_inst->mctp_tx_queue.buffer_start);
		mctp_inst->mctp_tx_queue.buffer_start = NULL;
	}

	mctp_inst->is_servcie_start = 0;
	return MCTP_SUCCESS;
}

uint8_t mctp_start(mctp *mctp_inst)
{
	uint8_t *tx_msgq_buf;

	if (!mctp_inst) {
		return MCTP_ERROR;
	}

	if (mctp_inst->is_servcie_start) {
		return MCTP_SUCCESS;
	}

	if (set_thread_name(mctp_inst) != MCTP_SUCCESS) {
		return MCTP_ERROR;
	}

	tx_msgq_buf = (uint8_t *)k_malloc(MCTP_TX_QUEUE_SIZE * sizeof(mctp_tx_msg));
	if (!tx_msgq_buf) {
		return MCTP_ERROR;
	}

	k_msgq_init(&mctp_inst->mctp_tx_queue, (char *)tx_msgq_buf, sizeof(mctp_tx_msg),
		    MCTP_TX_QUEUE_SIZE);

	mctp_inst->mctp_rx_task_tid =
		k_thread_create(&mctp_inst->rx_task_thread_data, mctp_inst->rx_task_stack_area,
				K_KERNEL_STACK_SIZEOF(mctp_inst->rx_task_stack_area), mctp_rx_task,
				mctp_inst, NULL, NULL, K_PRIO_PREEMPT(10), 0, K_NO_WAIT);
	if (!mctp_inst->mctp_rx_task_tid) {
		goto error;
	}
	k_thread_name_set(mctp_inst->mctp_rx_task_tid, (char *)mctp_inst->mctp_rx_task_name);

	mctp_inst->mctp_tx_task_tid =
		k_thread_create(&mctp_inst->tx_task_thread_data, mctp_inst->tx_task_stack_area,
				K_KERNEL_STACK_SIZEOF(mctp_inst->tx_task_stack_area), mctp_tx_task,
				mctp_inst, NULL, NULL, K_PRIO_PREEMPT(10), 0, K_NO_WAIT);
	if (!mctp_inst->mctp_tx_task_tid) {
		goto error;
	}
	k_thread_name_set(mctp_inst->mctp_tx_task_tid, (char *)mctp_inst->mctp_tx_task_name);

	mctp_inst->is_servcie_start = 1;
	return MCTP_SUCCESS;

error:
	LOG_ERR("%s failed!!", __func__);
	mctp_stop(mctp_inst);
	return MCTP_ERROR;
}

uint8_t mctp_send_msg(mctp *mctp_inst, const mctp_packet *packet)
{
	mctp_tx_msg mctp_msg = { 0 };
	int ret;

	if (!mctp_inst || !packet || !packet->pkt_size || packet->pkt_size > MCTP_MAX_PKT_SIZE) {
		return MCTP_ERROR;
	}

	if (!mctp_inst->is_servcie_start) {
		return MCTP_ERROR;
	}

	mctp_msg.len = packet->pkt_size;
	mctp_msg.buf = (uint8_t *)k_malloc(mctp_msg.len);
	if (!mctp_msg.buf) {
		return MCTP_ERROR;
	}

	memcpy(mctp_msg.buf, packet->data, mctp_msg.len);
	mctp_msg.ext_params.type = mctp_inst->medium_type;
	mctp_msg.ext_params.smbus_ext_params.addr = packet->dest_addr;

	ret = k_msgq_put(&mctp_inst->mctp_tx_queue, &mctp_msg, K_NO_WAIT);
	if (ret) {
		k_free(mctp_msg.buf);
		return MCTP_ERROR;
	}

	return MCTP_SUCCESS;
}

uint8_t mctp_recv_msg(mctp *mctp_inst, mctp_packet *packet)
{
	if (!mctp_inst || !packet || !mctp_inst->is_servcie_start) {
		return MCTP_ERROR;
	}

	return mctp_inst->read_data(mctp_inst, packet);
}
