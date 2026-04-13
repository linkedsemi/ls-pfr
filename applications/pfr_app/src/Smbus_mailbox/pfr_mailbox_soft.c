// SPDX-License-Identifier: MIT

#define DT_DRV_COMPAT linkedsemi_pfr_mailbox_soft

#include <zephyr/kernel.h>
#include <zephyr/device.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/init.h>
#include <zephyr/sys/util.h>
#include <zephyr/logging/log.h>
#include <string.h>
#include "Smbus_mailbox.h"

LOG_MODULE_REGISTER(pfr_mailbox_soft, LOG_LEVEL_WRN);

/* 由 swmbx_soft.c 提供的软 mailbox 接口 */
void swmbx_soft_reset(void);
void swmbx_send_start(uint8_t port, uint8_t addr);
void swmbx_send_msg(uint8_t port, uint8_t addr, uint8_t *val);
void swmbx_get_msg(uint8_t port, uint8_t addr, uint8_t *val);
void swmbx_send_stop(uint8_t port);

/* 主机写事务结束后一次性打印，避免 ISR 内逐字节 LOG */
#define PFR_MBX_HOST_WR_LOG_MAX 64
/* STOP 阶段是否打印本次写事务数据：1=开启，0=关闭 */
#define PFR_MBX_STOP_LOG_ENABLE 1

struct pfr_mbx_soft_state {
	uint8_t cur_reg;                          /* 当前访问的 mailbox 寄存器地址 */
	bool addr_phase;                          /* 当前是否处于地址阶段（首字节） */
	bool in_write_xact;                       /* 当前事务是否为写事务 */
	uint8_t wr_reg_ptr;                       /* 本次写事务起始寄存器地址 */
	uint8_t wr_log_len;                       /* 写日志缓存长度 */
	bool wr_log_trunc;                        /* 写日志是否被截断 */
	bool wr_sw_err;                           /* 写事务中是否出现软件处理错误 */
	uint8_t wr_log[PFR_MBX_HOST_WR_LOG_MAX];  /* 写事务数据快照（用于 STOP 后打印） */
};

struct pfr_mbx_wr_snap {
	uint8_t reg_ptr;                          /* 本次写事务起始寄存器地址 */
	uint8_t len;                              /* 已抓取的数据长度 */
	bool trunc;                               /* 数据是否因缓存上限被截断 */
	bool sw_err;                              /* 写事务期间是否出现软件错误 */
	uint8_t data[PFR_MBX_HOST_WR_LOG_MAX];    /* STOP 后用于打印的写数据快照 */
};

struct pfr_mbx_target_data {
	struct i2c_target_config target_cfg;     /* Zephyr I2C target cfg（运行期） */
	struct pfr_mbx_soft_state state;         /* 本 target 的 mailbox 事务状态 */
	struct pfr_mbx_wr_snap wr_snap;          /* STOP 时日志快照 */
	struct k_work wr_log_work;               /* 线程上下文日志输出任务 */
	uint8_t port;                            /* mailbox 逻辑 port（0:BMC, 1:PCH） */
	uint32_t buffer_size;                    /* mailbox 地址空间大小（用于地址回绕） */
};

struct pfr_mbx_target_config {
	struct i2c_dt_spec bus;                  /* 父 I2C 控制器 */
	uint8_t address;                         /* I2C 7-bit 从地址 */
	uint8_t port;                            /* mailbox 逻辑 port（可 DT 配置） */
	uint32_t buffer_size;                    /* mailbox 地址空间大小（DT: size） */
};

static struct pfr_mbx_target_data *get_data(struct i2c_target_config *config)
{
	return CONTAINER_OF(config, struct pfr_mbx_target_data, target_cfg);
}

static struct pfr_mbx_soft_state *get_state(struct i2c_target_config *config)
{
	return &get_data(config)->state;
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
static void pfr_mbx_wr_log_work_handler(struct k_work *work)
{
	struct pfr_mbx_target_data *data =
		CONTAINER_OF(work, struct pfr_mbx_target_data, wr_log_work);

#if PFR_MBX_STOP_LOG_ENABLE
	LOG_INF("port%u host wr done: reg_ptr=0x%02x data_len=%u%s%s",
		data->port, data->wr_snap.reg_ptr, data->wr_snap.len,
		data->wr_snap.trunc ? " trunc" : "",
		data->wr_snap.sw_err ? " sw_wr_err" : "");
	if (data->wr_snap.len > 0U) {
		LOG_HEXDUMP_INF(data->wr_snap.data, data->wr_snap.len, "host wr data");
	}
#endif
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
	struct pfr_mbx_target_data *data = get_data(config);
	struct pfr_mbx_soft_state *st = get_state(config);

	st->in_write_xact = false;

	swmbx_get_msg(data->port, st->cur_reg, val);
	return 0;
}

static int pfr_mbx_write_received(struct i2c_target_config *config, uint8_t val)
{
	struct pfr_mbx_target_data *data = get_data(config);
	struct pfr_mbx_soft_state *st = get_state(config);

	if (st->addr_phase) {
		// 检查寄存器指针合法性
		if (!pfr_mbx_is_valid_reg(val)) {
			st->wr_sw_err = true;
			return -EINVAL;
		}
		// 地址阶段结束，记录寄存器指针
		st->cur_reg = val;
		st->addr_phase = false;
		st->wr_reg_ptr = val;
		swmbx_send_start(data->port, st->cur_reg);
		return 0;
	}

	if (!pfr_mbx_is_valid_reg(st->cur_reg)) {
		st->wr_sw_err = true;
		return -EINVAL;
	}

	swmbx_send_msg(data->port, st->cur_reg, &val);

	// 日志空间未满则记录，否则标记截断
	if (st->wr_log_len < PFR_MBX_HOST_WR_LOG_MAX) {
		st->wr_log[st->wr_log_len++] = val;
	} else {
		st->wr_log_trunc = true;
	}

	st->cur_reg = (st->cur_reg + 1U) % data->buffer_size; // auto-increment with wrap
	return 0;
}

static int pfr_mbx_read_processed(struct i2c_target_config *config, uint8_t *val)
{
	struct pfr_mbx_target_data *data = get_data(config);
	struct pfr_mbx_soft_state *st = get_state(config);

	st->cur_reg = (st->cur_reg + 1U) % data->buffer_size;
	swmbx_get_msg(data->port, st->cur_reg, val);
	return 0;
}

static int pfr_mbx_stop(struct i2c_target_config *config)
{
	struct pfr_mbx_target_data *data = get_data(config);
	struct pfr_mbx_soft_state *st = get_state(config);

	if (st->in_write_xact) {
#if PFR_MBX_STOP_LOG_ENABLE
		data->wr_snap.reg_ptr = st->wr_reg_ptr;
		data->wr_snap.len = st->wr_log_len;
		data->wr_snap.trunc = st->wr_log_trunc;
		data->wr_snap.sw_err = st->wr_sw_err;
		if (st->wr_log_len > 0U) {
			memcpy(data->wr_snap.data, st->wr_log, st->wr_log_len);
		}
		(void)k_work_submit(&data->wr_log_work);
#endif
		st->in_write_xact = false;
	}
	swmbx_send_stop(data->port);

	st->cur_reg = 0;
	st->addr_phase = true;
	st->wr_log_len = 0U;
	st->wr_log_trunc = false;
	st->wr_sw_err = false;
	return 0;
}

/*
 * I2C target 回调触发时机：
 * - write_requested : 主机发起写事务后，开始接收第一个字节前触发
 * - read_requested  : 主机发起读事务时，准备首个返回字节前触发
 * - write_received  : 每收到一个写入字节触发一次（首字节通常为寄存器地址）
 * - read_processed  : 每发送完一个读取字节后触发，用于准备下一个字节
 * - stop            : 收到 STOP（事务结束）时触发
 */
static const struct i2c_target_callbacks pfr_mbx_callbacks = {
	.write_requested = pfr_mbx_write_requested,
	.read_requested = pfr_mbx_read_requested,
	.write_received = pfr_mbx_write_received,
	.read_processed = pfr_mbx_read_processed,
	.stop = pfr_mbx_stop,
};

static int pfr_mbx_driver_register(const struct device *dev)
{
	const struct pfr_mbx_target_config *cfg = dev->config;
	struct pfr_mbx_target_data *data = dev->data;
	static bool swmbx_reset_once;

	if (!device_is_ready(cfg->bus.bus)) {
		LOG_ERR("I2C parent not ready");
		return -ENODEV;
	}

	if (!swmbx_reset_once) {
		swmbx_soft_reset();
		swmbx_reset_once = true;
	}

	int ret = i2c_target_register(cfg->bus.bus, &data->target_cfg);
	if (ret) {
		LOG_ERR("i2c_target_register failed: %d", ret);
		return ret;
	}

	LOG_INF("PFR soft mailbox registered on addr 0x%02x port%u",
		data->target_cfg.address, data->port);

	return 0;
}

static int pfr_mbx_driver_unregister(const struct device *dev)
{
	const struct pfr_mbx_target_config *cfg = dev->config;
	struct pfr_mbx_target_data *data = dev->data;

	return i2c_target_unregister(cfg->bus.bus, &data->target_cfg);
}

static const struct i2c_target_driver_api pfr_mbx_api = {
	.driver_register = pfr_mbx_driver_register,
	.driver_unregister = pfr_mbx_driver_unregister,
};

#define PFR_MBX_INIT(inst) \
	static struct pfr_mbx_target_data pfr_mbx_data_##inst; \
	static const struct pfr_mbx_target_config pfr_mbx_cfg_##inst = { \
		.bus = I2C_DT_SPEC_INST_GET(inst), \
		.address = DT_INST_REG_ADDR(inst), \
		.port = DT_INST_PROP_OR(inst, port, inst), \
		.buffer_size = DT_INST_PROP_OR(inst, size, 256), \
	}; \
	static int pfr_mbx_init_##inst(const struct device *dev) \
	{ \
		const struct pfr_mbx_target_config *cfg = dev->config; \
		struct pfr_mbx_target_data *data = dev->data; \
		data->target_cfg.flags = 0; \
		data->target_cfg.address = cfg->address; \
		data->target_cfg.callbacks = &pfr_mbx_callbacks; \
		data->port = cfg->port; \
		data->buffer_size = (cfg->buffer_size > 0U) ? cfg->buffer_size : 1U; \
		k_work_init(&data->wr_log_work, pfr_mbx_wr_log_work_handler); \
		return 0; \
	} \
	DEVICE_DT_INST_DEFINE(inst, pfr_mbx_init_##inst, NULL, \
			      &pfr_mbx_data_##inst, &pfr_mbx_cfg_##inst, \
			      POST_KERNEL, CONFIG_KERNEL_INIT_PRIORITY_DEVICE, \
			      &pfr_mbx_api);

DT_INST_FOREACH_STATUS_OKAY(PFR_MBX_INIT)

#define PFR_MBX_REGISTER(inst) \
	{ \
		const struct device *dev = DEVICE_DT_INST_GET(inst); \
		int ret = i2c_target_driver_register(dev); \
		if (ret) { \
			LOG_ERR("register pfr mailbox inst %d failed: %d", inst, ret); \
			return ret; \
		} \
	}

static int pfr_mailbox_soft_register_all(void)
{
	DT_INST_FOREACH_STATUS_OKAY(PFR_MBX_REGISTER);
	return 0;
}

SYS_INIT(pfr_mailbox_soft_register_all, POST_KERNEL, CONFIG_APPLICATION_INIT_PRIORITY);
