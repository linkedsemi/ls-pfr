#include <string.h>

#include "cmd_interface/cmd_channel.h"
#include "cmd_interface/cerberus_protocol.h"
#include "cmd_interface/cmd_interface.h"
#include "cmd_interface/device_manager.h"
#include "mctp/cmd_interface_mctp_control.h"
#include "mctp/mctp_control_protocol.h"
#include "mctp/mctp_interface.h"
#include "mctp/port/mctp_port.h"
#include "mctp/cmd_channel_mctp.h"

static int mctp_vendor_stub_process_request(struct cmd_interface *intf, struct cmd_interface_msg *req)
{
	ARG_UNUSED(intf);
	if (!req) {
		return CMD_HANDLER_INVALID_ARGUMENT;
	}

	/* Minimal vendor hook: no response payload yet. */
	req->length = 0;
	return 0;
}

static int mctp_vendor_stub_generate_error_packet(struct cmd_interface *intf,
						  struct cmd_interface_msg *request, uint8_t error_code,
						  uint32_t error_data, uint8_t cmd_set)
{
	ARG_UNUSED(intf);
	ARG_UNUSED(request);
	ARG_UNUSED(error_code);
	ARG_UNUSED(error_data);
	ARG_UNUSED(cmd_set);
	return 0;
}

int mctp_protocol_stack_init(mctp *mctp_inst, uint8_t bus, uint8_t eid)
{
	int status;

	if (!mctp_inst) {
		return MCTP_BASE_PROTOCOL_INVALID_ARGUMENT;
	}

	status = cmd_channel_mctp_init(&mctp_inst->mctp_cmd_channel, bus);
	if (status != 0) {
		return status;
	}

	status = device_manager_init_ac_rot(&mctp_inst->device_mgr, 2, DEVICE_MANAGER_SLAVE_BUS_ROLE);
	if (status != 0) {
		return status;
	}

	status = device_manager_update_device_eid(&mctp_inst->device_mgr, DEVICE_MANAGER_SELF_DEVICE_NUM,
						  eid);
	if (status != 0) {
		return status;
	}

	status = cmd_interface_mctp_control_init(&mctp_inst->cmd_mctp_ctrl, &mctp_inst->device_mgr,
						 CERBERUS_PROTOCOL_MSFT_PCI_VID,
						 CERBERUS_PROTOCOL_PROTOCOL_VERSION);
	if (status != 0) {
		return status;
	}

	memset(&mctp_inst->cmd_vendor_stub, 0, sizeof(mctp_inst->cmd_vendor_stub));
	mctp_inst->cmd_vendor_stub.process_request = mctp_vendor_stub_process_request;
	mctp_inst->cmd_vendor_stub.generate_error_packet =
		mctp_vendor_stub_generate_error_packet;

	status = mctp_interface_init(&mctp_inst->mctp_interface, &mctp_inst->cmd_vendor_stub,
				     &mctp_inst->cmd_mctp_ctrl.base, NULL, &mctp_inst->device_mgr);
	if (status != 0) {
		return status;
	}

	return mctp_interface_set_channel_id(&mctp_inst->mctp_interface, bus);
}
