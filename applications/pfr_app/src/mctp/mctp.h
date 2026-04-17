#pragma once

#include <stddef.h>
#include <stdint.h>
#include <zephyr/device.h>
#include <zephyr/kernel.h>
#include "cmd_interface/cmd_channel.h"
#include "cmd_interface/cmd_interface.h"
#include "cmd_interface/device_manager.h"
#include "mctp/cmd_interface_mctp_control.h"
#include "mctp/mctp_interface.h"

#define MCTP_SUCCESS 0
#define MCTP_ERROR 1

#define MCTP_TX_QUEUE_SIZE 16
#define MCTP_RX_TASK_STACK_SIZE 2048
#define MCTP_TX_TASK_STACK_SIZE 2048
#define MCTP_TASK_NAME_LEN 32
#define MCTP_MAX_PKT_SIZE 256

typedef enum {
	MCTP_MEDIUM_TYPE_UNKNOWN = 0,
	MCTP_MEDIUM_TYPE_SMBUS,
	MCTP_MEDIUM_TYPE_MAX
} MCTP_MEDIUM_TYPE;

typedef struct {
	uint8_t addr;
} mctp_smbus_ext_params;

typedef struct {
	MCTP_MEDIUM_TYPE type;
	union {
		mctp_smbus_ext_params smbus_ext_params;
	};
} mctp_ext_params;

typedef struct {
	uint8_t bus;
	uint8_t rot_addr;
	uint8_t mbx_port;
} mctp_smbus_conf;

typedef union {
	mctp_smbus_conf smbus_conf;
} mctp_medium_conf;

typedef struct {
	uint8_t *buf;
	size_t len;
	mctp_ext_params ext_params;
} mctp_tx_msg;

typedef struct {
	uint8_t data[MCTP_MAX_PKT_SIZE];
	uint16_t pkt_size;
	uint8_t dest_addr;
} mctp_packet;

typedef uint16_t (*medium_tx)(void *mctp_p, void *msg_p);
typedef uint16_t (*medium_rx)(void *mctp_p, void *msg_p);

typedef struct _mctp {
	uint8_t is_servcie_start;
	MCTP_MEDIUM_TYPE medium_type;
	mctp_medium_conf medium_conf;
	medium_rx read_data;
	medium_tx write_data;

	k_tid_t mctp_rx_task_tid;
	k_tid_t mctp_tx_task_tid;
	struct k_thread rx_task_thread_data;
	struct k_thread tx_task_thread_data;
	K_KERNEL_STACK_MEMBER(rx_task_stack_area, MCTP_RX_TASK_STACK_SIZE);
	K_KERNEL_STACK_MEMBER(tx_task_stack_area, MCTP_TX_TASK_STACK_SIZE);
	uint8_t mctp_rx_task_name[MCTP_TASK_NAME_LEN];
	uint8_t mctp_tx_task_name[MCTP_TASK_NAME_LEN];
	struct k_msgq mctp_tx_queue;

	struct k_sem rx_fifo_in_data_sem;
	const struct device *sw_mbx_dev;

	struct cmd_channel mctp_cmd_channel;
	struct cmd_interface_mctp_control cmd_mctp_ctrl;
	struct cmd_interface cmd_vendor_stub;
	struct device_manager device_mgr;
	struct mctp_interface mctp_interface;
} mctp;

void init_pfr_mctp(void);
mctp *mctp_init(void);
uint8_t mctp_deinit(mctp *mctp_inst);
uint8_t mctp_set_medium_configure(mctp *mctp_inst, MCTP_MEDIUM_TYPE medium_type,
				  mctp_medium_conf medium_conf);
uint8_t mctp_get_medium_configure(mctp *mctp_inst, MCTP_MEDIUM_TYPE *medium_type,
				  mctp_medium_conf *medium_conf);
uint8_t mctp_start(mctp *mctp_inst);
uint8_t mctp_stop(mctp *mctp_inst);
uint8_t mctp_send_msg(mctp *mctp_inst, const mctp_packet *packet);
uint8_t mctp_recv_msg(mctp *mctp_inst, mctp_packet *packet);

uint8_t mctp_smbus_init(mctp *mctp_inst, mctp_medium_conf medium_conf);
uint8_t mctp_smbus_deinit(mctp *mctp_inst);
