// SPDX-License-Identifier: MIT

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/init.h>
#include <zephyr/sys/util.h>
#include <zephyr/logging/log.h>
#include <string.h>
#include "Smbus_mailbox.h"

LOG_MODULE_REGISTER(pfr_mailbox_soft, LOG_LEVEL_INF);

/* 由 swmbx_soft.c 提供的软 mailbox 接口 */
void swmbx_soft_reset(void);
void swmbx_send_start(uint8_t port, uint8_t addr);
void swmbx_send_msg(uint8_t port, uint8_t addr, uint8_t *val);
void swmbx_get_msg(uint8_t port, uint8_t addr, uint8_t *val);
void swmbx_send_stop(uint8_t port);

/* 主机写事务结束后一次性打印，避免 ISR 内逐字节 LOG */
#define PFR_MBX_HOST_WR_LOG_MAX 64

struct pfr_mbx_soft_state {
	uint8_t cur_reg;
	bool addr_phase;
	bool in_write_xact;
	uint8_t wr_reg_ptr;
	uint8_t wr_log_len;
	bool wr_log_trunc;
	bool wr_sw_err;
	uint8_t wr_log[PFR_MBX_HOST_WR_LOG_MAX];
};

struct pfr_mbx_target_config {
	struct i2c_target_config target_cfg;
	struct pfr_mbx_soft_state state;
};

static struct pfr_mbx_soft_state *get_state(struct i2c_target_config *config)
{
	struct pfr_mbx_target_config *wrap =
		CONTAINER_OF(config, struct pfr_mbx_target_config, target_cfg);

	return &wrap->state;
}

static bool pfr_mbx_is_valid_reg(uint8_t reg)
{
	/*
	 * 协议严格模式：
	 * 仅允许访问 Smbus_mailbox.h 当前定义的寄存器窗口：
	 *   0x00~0x80, 0xc0~0xc1
	 * 其它地址在写事务中返回错误，由底层 i2c_ls.c 触发 NACK。
	 */
	if (reg <= AcmBiosScratchPad) {
		return true;
	}

	if ((reg >= BmcResetCommunication) && (reg <= BmcScratchPad)) {
		return true;
	}

	return false;
}

/*
 * I2C 从机回调在控制器 ISR 中执行。此处若直接 LOG_INF / UART，
 * 易与控制台驱动锁冲突导致 **整段 log 丢失**（逻分仍能看到 ACK）。
 * 在 STOP 时把快照交给 system workqueue，在线程上下文打印。
 */
struct pfr_mbx_wr_snap {
	uint8_t reg_ptr;
	uint8_t len;
	bool trunc;
	bool sw_err;
	uint8_t data[PFR_MBX_HOST_WR_LOG_MAX];
};

static struct pfr_mbx_wr_snap wr_snap;
static struct k_work wr_log_work;

static void pfr_mbx_wr_log_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);

	LOG_INF("host wr done: reg_ptr=0x%02x data_len=%u%s%s", wr_snap.reg_ptr,
		wr_snap.len, wr_snap.trunc ? " trunc" : "", wr_snap.sw_err ? " sw_wr_err" : "");
	if (wr_snap.len > 0U) {
		LOG_HEXDUMP_INF(wr_snap.data, wr_snap.len, "host wr data");
	}
}

static int pfr_mbx_write_requested(struct i2c_target_config *config)
{
	struct pfr_mbx_soft_state *st = get_state(config);

	st->cur_reg = 0;
	st->addr_phase = true;
	st->in_write_xact = true;
	st->wr_reg_ptr = 0U;
	st->wr_log_len = 0U;
	st->wr_log_trunc = false;
	st->wr_sw_err = false;
	return 0;
}

static int pfr_mbx_read_requested(struct i2c_target_config *config, uint8_t *val)
{
	struct pfr_mbx_soft_state *st = get_state(config);

	st->in_write_xact = false;

	swmbx_get_msg(0, st->cur_reg, val);
	return 0;
}

static int pfr_mbx_write_received(struct i2c_target_config *config, uint8_t val)
{
	struct pfr_mbx_soft_state *st = get_state(config);

	if (st->addr_phase) {
		if (!pfr_mbx_is_valid_reg(val)) {
			st->wr_sw_err = true;
			return -EINVAL;
		}
		st->cur_reg = val;
		st->addr_phase = false;
		st->wr_reg_ptr = val;
		swmbx_send_start(0, st->cur_reg);
		return 0;
	}

	if (!pfr_mbx_is_valid_reg(st->cur_reg)) {
		st->wr_sw_err = true;
		return -EINVAL;
	}

	swmbx_send_msg(0, st->cur_reg, &val);
	if (st->wr_log_len < PFR_MBX_HOST_WR_LOG_MAX) {
		st->wr_log[st->wr_log_len++] = val;
	} else {
		st->wr_log_trunc = true;
	}
	st->cur_reg++;
	return 0;
}

static int pfr_mbx_read_processed(struct i2c_target_config *config, uint8_t *val)
{
	struct pfr_mbx_soft_state *st = get_state(config);

	st->cur_reg++;
	swmbx_get_msg(0, st->cur_reg, val);
	return 0;
}

static int pfr_mbx_stop(struct i2c_target_config *config)
{
	struct pfr_mbx_soft_state *st = get_state(config);

	if (st->in_write_xact) {
		wr_snap.reg_ptr = st->wr_reg_ptr;
		wr_snap.len = st->wr_log_len;
		wr_snap.trunc = st->wr_log_trunc;
		wr_snap.sw_err = st->wr_sw_err;
		if (st->wr_log_len > 0U) {
			memcpy(wr_snap.data, st->wr_log, st->wr_log_len);
		}
		(void)k_work_submit(&wr_log_work);
		st->in_write_xact = false;
	}
	swmbx_send_stop(0);

	st->cur_reg = 0;
	st->addr_phase = true;
	st->wr_log_len = 0U;
	st->wr_log_trunc = false;
	st->wr_sw_err = false;
	return 0;
}

static const struct i2c_target_callbacks pfr_mbx_callbacks = {
	.write_requested = pfr_mbx_write_requested,
	.read_requested = pfr_mbx_read_requested,
	.write_received = pfr_mbx_write_received,
	.read_processed = pfr_mbx_read_processed,
	.stop = pfr_mbx_stop,
};

static int pfr_mbx_driver_register(const struct device *dev)
{
	/* dev->config 为 const；i2c_target_register 需可写 cfg（会改 node 等） */
	struct pfr_mbx_target_config *cfg = (struct pfr_mbx_target_config *)dev->config;
	const struct device *i2c_parent = DEVICE_DT_GET(DT_BUS(DT_ALIAS(pfrmbx)));

	if (!device_is_ready(i2c_parent)) {
		LOG_ERR("I2C parent not ready");
		return -ENODEV;
	}

	swmbx_soft_reset();

	int ret = i2c_target_register(i2c_parent, &cfg->target_cfg);
	if (ret) {
		LOG_ERR("i2c_target_register failed: %d", ret);
		return ret;
	}

	LOG_INF("PFR soft mailbox registered on addr 0x%02x",
		cfg->target_cfg.address);

	static bool wr_work_inited;

	if (!wr_work_inited) {
		k_work_init(&wr_log_work, pfr_mbx_wr_log_work_handler);
		wr_work_inited = true;
	}

	return 0;
}

static int pfr_mbx_driver_unregister(const struct device *dev)
{
	struct pfr_mbx_target_config *cfg = (struct pfr_mbx_target_config *)dev->config;
	const struct device *i2c_parent = DEVICE_DT_GET(DT_BUS(DT_ALIAS(pfrmbx)));

	return i2c_target_unregister(i2c_parent, &cfg->target_cfg);
}

static const struct i2c_target_driver_api pfr_mbx_api = {
	.driver_register = pfr_mbx_driver_register,
	.driver_unregister = pfr_mbx_driver_unregister,
};

/* 与 samples/drivers/i2c/custom_target 一致：对 I2C 控制器调 i2c_target_register(&target_cfg) */
static struct pfr_mbx_target_config pfr_mbx_cfg = {
	.target_cfg = {
		.flags = 0, /* 7-bit 从地址，勿设 I2C_TARGET_FLAGS_ADDR_10_BITS */
		.address = DT_REG_ADDR(DT_ALIAS(pfrmbx)),
		.callbacks = &pfr_mbx_callbacks,
	},
};

static int pfr_mailbox_soft_register_late(void)
{
	return i2c_target_driver_register(DEVICE_DT_GET(DT_ALIAS(pfrmbx)));
}

SYS_INIT(pfr_mailbox_soft_register_late, POST_KERNEL, CONFIG_APPLICATION_INIT_PRIORITY);

DEVICE_DT_DEFINE(
	DT_ALIAS(pfrmbx),
	NULL,
	NULL,
	NULL,
	&pfr_mbx_cfg,
	POST_KERNEL,
	CONFIG_KERNEL_INIT_PRIORITY_DEVICE,
	&pfr_mbx_api
);
