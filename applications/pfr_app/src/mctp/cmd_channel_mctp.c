/*
 * Copyright (c) 2022 ASPEED Technology Inc.
 * Copyright (c) 2026 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */
#include <string.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include "cmd_channel_mctp.h"

LOG_MODULE_REGISTER(cmd_channel_mctp, LOG_LEVEL_INF);

static int cmd_channel_mctp_receive_packet(struct cmd_channel *channel, struct cmd_packet *packet,
					   int ms_timeout)
{
	mctp *mctp_inst;
	mctp_packet transport_pkt = { 0 };

	ARG_UNUSED(ms_timeout);

	if (!channel || !packet) {
		return CMD_CHANNEL_INVALID_ARGUMENT;
	}

	mctp_inst = CONTAINER_OF(channel, mctp, mctp_cmd_channel);
	if (mctp_recv_msg(mctp_inst, &transport_pkt) != MCTP_SUCCESS) {
		return CMD_CHANNEL_RX_FAILED;
	}

	packet->pkt_size = transport_pkt.pkt_size;
	packet->dest_addr = transport_pkt.dest_addr;
	packet->state = CMD_VALID_PACKET;
	packet->timeout_valid = false;
	memcpy(packet->data, transport_pkt.data, transport_pkt.pkt_size);

	return 0;
}

static int cmd_channel_mctp_send_packet(struct cmd_channel *channel, struct cmd_packet *packet)
{
	mctp *mctp_inst;
	mctp_packet transport_pkt = { 0 };

	if (!channel || !packet) {
		return CMD_CHANNEL_INVALID_ARGUMENT;
	}

	if (packet->pkt_size > sizeof(transport_pkt.data)) {
		return CMD_CHANNEL_INVALID_PKT_SIZE;
	}

	mctp_inst = CONTAINER_OF(channel, mctp, mctp_cmd_channel);
	transport_pkt.pkt_size = packet->pkt_size;
	transport_pkt.dest_addr = packet->dest_addr;
	memcpy(transport_pkt.data, packet->data, packet->pkt_size);

	if (mctp_send_msg(mctp_inst, &transport_pkt) != MCTP_SUCCESS) {
		return CMD_CHANNEL_TX_FAILED;
	}

	return 0;
}

int cmd_channel_mctp_init(struct cmd_channel *channel, int id)
{
	int status;

	if (!channel) {
		return CMD_CHANNEL_INVALID_ARGUMENT;
	}

	status = cmd_channel_init(channel, id);
	if (status != 0) {
		return status;
	}

	channel->receive_packet = cmd_channel_mctp_receive_packet;
	channel->send_packet = cmd_channel_mctp_send_packet;
	return 0;
}
