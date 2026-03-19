/*
 * Copyright (c) 2022 3mdeb
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/*spi_filter*/
#include <zephyr/drivers/spi.h>
#include <zephyr/drivers/spi_nor.h>
#include <zephyr/kernel.h>
#include <stdlib.h>
#include <stdio.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/drivers/flash.h>
#include <reg_spi_filter.h>
#include <spi_filter.h>
#include <ls_soc_gpio.h>
#include <zephyr/logging/log.h>
#include <time.h>

#include "ls_soc_gpio_def.h"
#include "zephyr/sys/printk.h"
#include <zephyr/kernel.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/drivers/syscon.h>
#include <zephyr/logging/log.h>

#include <twpm/tpm.h>
#include <twpm/test.h>
#include <twpm/platform.h>

#include <string.h>
#include <limits.h>
#include <assert.h>

#include <stdio.h>
#include <soc.h>
#include <spid_linkedsemi.h>
#include "ls_hal_iwdgv2.h"
#include "ls_hal_trng.h"
#include "platform.h"
#include "reg_sec_pmu_rg.h"
#include <reg_spid.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(tpm_main, LOG_LEVEL_INF);

K_THREAD_STACK_DEFINE(tpm_thread_stack, 16384);
struct k_thread tpm_thread;
k_tid_t tpm_thread_id;
K_SEM_DEFINE(tpm_cmd_sem, 0, 1);

static uint8_t tpm_cmd[2048];
static uint32_t tpm_cmd_size = 0;

extern unsigned char _g_locality;

// #define TWPM_RAM_BASE       ((void *)DT_REG_ADDR(DT_NODELABEL(twpmram)))
#define TWPM_RAM_BASE        ((void *)DT_REG_ADDR(DT_ALIAS(twpmram)))
#define SPIS_BASE            DT_REG_ADDR(DT_ALIAS(twpm))
#define REG_ADDR(offset)     (SPIS_BASE + (offset))
#define TPM_READ_FIFO_BASE   (SPIS_BASE + 0x1CF0) // 供代码写回复0x1CF0-0x1D3C
#define TPM_WRITE_FIFO_BASE  (SPIS_BASE + 0x1F7C) // 供代码读指令0x1F7C-0x1FBC
#if 0
static void tpm_thread_entry(void *p0, void *p1, void *p2) {
	while(1) {
		if (k_sem_take(&tpm_cmd_sem, K_MSEC(1000)) == 0) {
			uint8_t tpm_rsp_buf[2048];
			uint8_t *tpm_response = tpm_rsp_buf;
			uint32_t tpm_response_size = sizeof tpm_rsp_buf;
			// const struct device *const dev = DEVICE_DT_GET(DT_NODELABEL(twpm));
			const struct device *const dev = DEVICE_DT_GET(DT_ALIAS(twpm));

			LOG_HEXDUMP_DBG(tpm_cmd, tpm_cmd_size, "TPM command:");
			LOG_INF("Executing %s", tpmdbg_decode_cc(&tpm_cmd[6]));
			twpm_run_command(tpm_cmd_size, tpm_cmd, &tpm_response_size, &tpm_response);

			if (tpm_response_size > 2048) {
				LOG_ERR("Illegal response size %x", tpm_response_size);
				k_oops();
			}

			LOG_HEXDUMP_DBG(tpm_response, tpm_response_size, "TPM response:");
			LOG_INF("TPM command result: %s", tpmdbg_decode_rc(&tpm_response[6]));

			memcpy(TWPM_RAM_BASE, tpm_response, tpm_response_size);
			syscon_write_reg(dev, TWPM_REG_COMPLETE, 1);

			// irq_enable(TWPM_IRQ);
		} else {
			// Update internal state of 64-bit emulated clock (STM32
			// provides only 32-bit clock). We need to do this
			// periodically to detect clock overflows.
			_plat__TimerRead();
		}
	}
}
#endif
static uint8_t tpm_cmd_full_buf[2048];
static uint32_t tpm_bytes_received = 0;
static uint32_t tpm_total_expected = 0;
// 辅助函数：32位对齐安全写入
void tpm_write_fifo_safe(uint32_t addr, const uint8_t *src, uint32_t len) {
    uint32_t i, word;
    for (i = 0; i < len; i += 4) {
        word = 0;
        memcpy(&word, src + i, (len - i) >= 4 ? 4 : (len - i));
        sys_write32(word, addr + i);
    }
}

void tpm_thread_entry(void *p1, void *p2, void *p3) {
	while (1) {
		if (k_sem_take(&tpm_cmd_sem, K_FOREVER) == 0) {
		static uint8_t rsp_buf[2048];
		uint32_t rsp_len = sizeof(rsp_buf);
		uint8_t *p_rsp = rsp_buf; // 创建一个中间指针
		// 调用协议栈执行哈希或加密操作
		// twpm_run_command(tpm_total_expected, tpm_cmd_full_buf, &rsp_len, rsp_buf);
		// 传入 &p_rsp 以满足 unsigned char ** 的要求
		twpm_run_command(tpm_total_expected, tpm_cmd_full_buf, &rsp_len, &p_rsp);

		// 1. 将计算结果写入 Egress Buffer
		// tpm_write_fifo_safe(TPM_READ_FIFO_BASE, rsp_buf, rsp_len);
		tpm_write_fifo_safe((uint32_t)TPM_READ_FIFO_BASE, p_rsp, rsp_len);

		// 2. 握手：设置 dataAvail=1, 并填入 BurstCount (rsp_len)
		// 此时 expect 位会自动变为 0
		uint32_t sts_val = (1 << 4) | (rsp_len << 8);
		sys_write32(sts_val, REG_ADDR(SPID_TPM_STS));

		// 3. 重置计数器，准备下一轮
		tpm_bytes_received = 0;
		tpm_total_expected = 0;
		}
	}
}
/*
// 判断地址后 16 位是否为 0x0024 (Data FIFO)
		if (!(spi_cmd & 0x80) && ((spi_addr & 0xFFFF) == 0x0024)) {

			// 每次从 Ingress Buffer 搬运硬件支持的最大 64 字节
			memcpy(&tpm_cmd_full_buf[tpm_bytes_received], (void *)TPM_WRITE_FIFO_BASE, 64);
			// memcpy(&tpm_cmd_full_buf[tpm_bytes_received], (void *)TPM_WRITE_FIFO_BASE, 64);
			tpm_bytes_received += 64;

			// 如果是第一包，解析 TPM 命令头部的总长度 (Big Endian)
			if (tpm_total_expected == 0 && tpm_bytes_received >= 6) {
				tpm_total_expected = (tpm_cmd_full_buf[2] << 24) | (tpm_cmd_full_buf[3] << 16) |
						(tpm_cmd_full_buf[4] << 8)  | (tpm_cmd_full_buf[5]);
			}

			// 检查是否接收完毕
			if (tpm_total_expected > 0 && tpm_bytes_received >= tpm_total_expected) {
				k_sem_give(&tpm_cmd_sem); // 唤醒处理线程
			} else {
				// 没收全，通过 STS 寄存器告知主机继续发送
				uint32_t sts = sys_read32(REG_ADDR(SPID_TPM_STS));
				sys_write32(sts | (1 << 3), REG_ADDR(SPID_TPM_STS)); // 设置 expect=1
			}
		}
*/

void tpm_spid_callback(const struct device *dev, uint32_t cb_idx, void *user_data, void *drv_data) {
	LOG_INF("isr!!!");
	// 1. 读取硬件状态判断是否有新数据
	uint32_t tpm_status = sys_read32(REG_ADDR(SPID_TPM_STATUS));

	if (tpm_status & 0x01) { // cmdaddr_notempty
		uint32_t cmd_addr_reg = sys_read32(REG_ADDR(SPID_TPM_CMD_ADDR));
		uint32_t spi_addr = cmd_addr_reg & 0xFFFFFF;
		uint8_t spi_cmd = (cmd_addr_reg >> 24) & 0xFF;

		/* * 根据 TCG 规范，地址格式为 0xD4XXXX
		* 其中 Bit 15:12 代表 Locality (0-4)
		* 例如:
		* 0xD40xxx -> Locality 0
		* 0xD41xxx -> Locality 1
		* ...
		*/
		uint8_t current_locality = (uint8_t)((spi_addr >> 12) & 0x07);

		if (current_locality <= 4) {
			_g_locality = current_locality; // 同步给协议栈全局变量
		} else {
			// 如果主机访问了 0-4 以外的 Locality，通常是不合法的
			LOG_WRN("Access to invalid locality: %d", current_locality);
		}
		//读写判断 (Bit 7: 0为写, 1为读)
		bool is_write = !(spi_cmd & 0x80);
		uint32_t offset = spi_addr & 0x0FFF; // 取得寄存器偏移(剥离掉locality)
		if (is_write && (offset == 0x0024)) {
			// 硬件 Ingress Buffer 虽然是 64 字节，但不能盲目加 64
			// 否则会溢出 tpm_cmd_full_buf 或在下一条指令中混入垃圾数据
			uint32_t copy_len = 64;
			if (tpm_total_expected > 0) {
				uint32_t remaining = tpm_total_expected - tpm_bytes_received;
				if (remaining < 64) {
					copy_len = remaining;
				}
			}
			if (tpm_bytes_received + copy_len <= sizeof(tpm_cmd_full_buf)) {
				memcpy(&tpm_cmd_full_buf[tpm_bytes_received], (void *)TPM_WRITE_FIFO_BASE, copy_len);
				tpm_bytes_received += copy_len;
			}
			// 如果是第一包，解析 TPM Header (Tag:2, Size:4, Code:4)
			if (tpm_total_expected == 0 && tpm_bytes_received >= 6) {
				// 长度字段在 offset 2 (Big Endian)
				tpm_total_expected = (tpm_cmd_full_buf[2] << 24) |
						(tpm_cmd_full_buf[3] << 16) |
						(tpm_cmd_full_buf[4] << 8)  |
						(tpm_cmd_full_buf[5]);

				LOG_INF("TPM Command detected, total size: %u", tpm_total_expected);
			}
			// --- 状态寄存器 (STS) 精准维护 ---
			uint32_t sts_reg_addr = REG_ADDR(SPID_TPM_STS);
			uint32_t sts_val = sys_read32(sts_reg_addr);

			if (tpm_total_expected > 0 && tpm_bytes_received >= tpm_total_expected) {
				// 接收完成：清除 expect 位，唤醒 worker 线程
				sys_write32(sts_val & ~(1 << 3), sts_reg_addr);
				k_sem_give(&tpm_cmd_sem);
			} else {
				// 尚未收全：显式设置 expect=1，告知主机继续 Burst Write
				sys_write32(sts_val | (1 << 3), sts_reg_addr);
			}
		}else if (!is_write && (offset == 0x0024)) {
			// 主机正在读取回复，可以在此添加调试日志
			// 硬件通常会自动搬运回复数据，无需软件 memcpy
		}

		// 释放写锁（写1清零或按手册操作）
		// sys_write32(tpm_status, REG_ADDR(SPID_TPM_STATUS));
		sys_write32(tpm_status & ~(1 << 1), REG_ADDR(SPID_TPM_STATUS));
	}
}

// 定义线程：优先级设为中等
K_THREAD_DEFINE(tpm_worker, 4096, tpm_thread_entry, NULL, NULL, NULL, 7, 0, 0);
static void twpm_isr(const struct device *const dev, uint32_t status, void *user_data, void *reserved)
{
	uint32_t op_type = 0;
	uint32_t locality = 0;

	// irq_disable(TWPM_IRQ);

	syscon_read_reg(dev, TWPM_REG_OP_TYPE, &op_type);
	syscon_read_reg(dev, TWPM_REG_BUF_SIZE, &tpm_cmd_size);
	syscon_read_reg(dev, TWPM_REG_LOCALITY, &locality);

	LOG_INF("IRQ: op_type = %x, cmd_size = %x, locality = %x",
	        op_type, tpm_cmd_size, locality);

	if (op_type == TWPM_REG_OP_TYPE_CMD) {
		if (tpm_cmd_size > 2048) {
			LOG_ERR("Illegal command size %x", tpm_cmd_size);
			k_oops();
		}
		if (locality > 4) {
			LOG_ERR("Illegal locality %x", locality);
			k_oops();
		}
		_g_locality = locality & 0x0F;

		memcpy(tpm_cmd, TWPM_RAM_BASE, tpm_cmd_size);
		k_sem_give(&tpm_cmd_sem);
	} else {
		LOG_ERR("Unknown operation requested, giving up");
		k_oops();
	}
}

#if 0
void spid_callback(const struct device *dev, uint32_t callback_idx, void *user_data, void *drv_data) {
	uint32_t stat = sys_read32(SPID_TPM_ACCESS_0); // 读取 TPM_ACCESS_0 寄存器
	LOG_INF("Callback: TPM_ACCESS_X register state: 0x%x", stat);

	// 检查每个位是否成功修改
	if ((stat & (1 << callback_idx)) == 0) {
		LOG_ERR("Error: Bit %d not set correctly!", callback_idx);
	}
}
#endif
#if 1
void spi_monitor_target_addr(const struct device *const spifiltermaster)
{

	static const uint8_t send_data_0[] = {
		0x03,0xd4,0x00,0x24,0x00,0x80,0x01,0x12,0x13
	};
	uint8_t rx[9] = {0};
	const struct device *spi_dev = spif_spi_dev(spifiltermaster);
	// uint32_t freq = DT_PROP(DT_ALIAS(spiflash), spi_max_frequency);
	uint32_t freq = 1*1000000;
	const struct spi_config spi_cfg = {
		.operation = SPI_OP_MODE_MASTER | SPI_WORD_SET(8) | SPI_TRANSFER_MSB,
		.frequency = freq,
		.cs = { .gpio = *(spif_spi_cs(spifiltermaster)), },
	};

	int ret=0;
	struct spi_buf tx_buf_0 = {
		.buf = (uint8_t*)send_data_0,
		.len = sizeof(send_data_0),
	};
	struct spi_buf rx_buf_0 = {
			.buf = &rx,
			.len = sizeof(rx),
		};
	const struct spi_buf_set tx_set_0 = { &tx_buf_0, 1 };
	const struct spi_buf_set rx_set_0 = { &rx_buf_0, 1 };

	ret = spi_transceive(spi_dev, &spi_cfg, &tx_set_0, &rx_set_0);

	if (ret < 0) {
		LOG_ERR("send failed: %d",ret);
	}else {

		for (int j = 0; j < sizeof(rx); j++) {
			printk("0x%02X ", rx[j]);
		}
		printk("\n");

	}

}
	// const struct device *const spifiltermaster = DEVICE_DT_GET(DT_ALIAS(spifiltermaster));
	// spif_switch_to_master(spifiltermaster);
	// int check = spif_pinctrl_master_mode_check(spifiltermaster);
	// __ASSERT_NO_MSG(check);
	// spi_monitor_target_addr(spifiltermaster);
	// LOG_INF("tpm_master");

#endif
/**
 * @brief TPM 硬件通路与寄存器读写测试 (无条件打印)
 * * @param tpm 绑定的设备指针
 */
int tpm_hardware_test(const struct device *tpm)
{
	// 初始化配置与重置
	init_spid_registers(tpm, INTF_FIFO_MODE);
	int ret =spid_linkedsemi_cold_reset(tpm);
	if (ret != 0) {
		DEV_ERR(tpm,"Cold reset failed: %d", ret);
		return	ret;
	}

	uint32_t tpm_cfg_num = sys_read32(SPIS_BASE + SPID_TPM_CFG);
	DEV_INF(tpm, "tpm_cfg_num: 0x%08x", tpm_cfg_num);

	uint32_t DID_VID = sys_read32(SPIS_BASE + SPID_TPM_DID_VID);
	DEV_INF(tpm, "DID_VID: 0x%08x", DID_VID);

	uint32_t TPM_RID = sys_read32(SPIS_BASE + SPID_TPM_RID);
	DEV_INF(tpm, "TPM_RID: 0x%08x", TPM_RID);

	// 4. 执行寄存器写读测试并打印结果
	sys_write32(0x12345678, SPIS_BASE + SPID_TPM_ACCESS_0);
	uint32_t ACCESS_0 = sys_read32(SPIS_BASE + SPID_TPM_ACCESS_0);
	DEV_INF(tpm, "SPID_TPM_ACCESS_0: 0x%08x", ACCESS_0);

	sys_write32(0xAB, SPIS_BASE + SPID_TPM_ACCESS_1);
	uint32_t ACCESS_1 = sys_read32(SPIS_BASE + SPID_TPM_ACCESS_1);
	DEV_INF(tpm, "SPID_TPM_ACCESS_1: 0x%08x", ACCESS_1);
	return 0;
}
int main(void)
{
	// printf(" TwPM on %s\n", CONFIG_BOARD_TARGET);
	// LOG_INF("1Starting TwPM on %s", CONFIG_BOARD_TARGET);
	DEV_INF(DEVICE_DT_GET(DT_ALIAS(twpm)),"2Starting TwPM");
	DEV_INF(DEVICE_DT_GET(DT_ALIAS(twpm)),"Starting TwPM on %s",CONFIG_BOARD_TARGET);
	// IRQ_CONNECT(TWPM_IRQ, 0, twpm_isr, DEVICE_DT_GET(DT_NODELABEL(twpm)), 0);
	// IRQ_CONNECT(TWPM_IRQ, TWPM_IRQ_PRIO, twpm_isr, DEVICE_DT_GET(DT_ALIAS(twpm)), 0);

	const struct device *tpm = DEVICE_DT_GET(DT_ALIAS(twpm));
	// spid_linkedsemi_register_callback(DEVICE_DT_GET(DT_ALIAS(twpm)), 0, twpm_isr, NULL);
	// irq_enable(TWPM_IRQ);

	if (!device_is_ready(tpm)) {
		DEV_ERR(tpm,"SPI device not ready!");
		return	-1;
	}

	int ret =spid_linkedsemi_cold_reset(tpm);
	if (ret != 0) {
		DEV_ERR(tpm,"Cold reset failed: %d", ret);
		return	ret;
	}
	spid_linkedsemi_interrupt_register(tpm);
	//中断使能156页
	// sys_write32(0x19, REG_ADDR(SPID_TPM_CFG));

	//硬件行为配置
	init_spid_registers(tpm, INTF_FIFO_MODE);
	// en=1, tpm_mode=0 (FIFO), tpm_reg_chk_dis=1 (不强制 D4 开头，增强兼容)，invalid_locality硬件会放宽对 Locality 的检查。如果主机发送了一个硬件不认识或者“非法”的 Locality 访问，硬件不会直接报错或挂起
	// sys_write32(0x19, REG_ADDR(SPID_TPM_CFG));
	uint32_t TPM_CFG = sys_read32(REG_ADDR(SPID_TPM_CFG));
	DEV_INF(tpm, "TPM_CAP: 0x%08x", TPM_CFG);

	uint32_t TPM_CAP = sys_read32(REG_ADDR(SPID_TPM_CAP));
	DEV_INF(tpm, "TPM_CAP: 0x%08x", TPM_CAP);

	//配置硬件标识，主机扫描必备
	sys_write32(0x000115D1, REG_ADDR(SPID_TPM_DID_VID));
	uint32_t TPM_DID_VID = sys_read32(REG_ADDR(SPID_TPM_DID_VID));
	DEV_INF(tpm, "TPM_DID_VID: 0x%08x", TPM_DID_VID);

	sys_write32(0x01, REG_ADDR(SPID_TPM_RID));
	uint32_t TPM_RID = sys_read32(REG_ADDR(SPID_TPM_RID));
	DEV_INF(tpm, "TPM_RID: 0x%08x", TPM_RID);

	// 支持 FIFO 2.0 tpm手册90页BurstCountStatic与中断沿触发不确定 30000715
	sys_write32(0x300007FF, REG_ADDR(SPID_TPM_INTF_CAPABILITY));
	uint32_t INTF_CAPABILITY = sys_read32(REG_ADDR(SPID_TPM_INTF_CAPABILITY));
	DEV_INF(tpm, "INTF_CAPABILITY: 0x%08x", INTF_CAPABILITY);

	// sys_write32(0x12345678, SPIS_BASE + SPID_TPM_ACCESS_0);
	// uint32_t ACCESS_0 = sys_read32(SPIS_BASE + SPID_TPM_ACCESS_0);
	// DEV_INF(tpm, "SPID_TPM_ACCESS_0: 0x%08x", ACCESS_0);

	// tpm_hardware_test(tpm);
	twpm_init();
	twpm_selftest();

	// 3. 调用驱动初始化并注册回调
	spid_linkedsemi_register_callback(tpm, 0, tpm_spid_callback, NULL);

	const struct device *const spifiltermaster = DEVICE_DT_GET(DT_ALIAS(spifiltermaster));
	spif_switch_to_master(spifiltermaster);
	int check = spif_pinctrl_master_mode_check(spifiltermaster);
	__ASSERT_NO_MSG(check);
	spi_monitor_target_addr(spifiltermaster);
	LOG_INF("tpm_master");

	// tpm_thread_id = k_thread_create(&tpm_thread, tpm_thread_stack,
	// 				K_THREAD_STACK_SIZEOF(tpm_thread_stack),
	// 				tpm_thread_entry, NULL, NULL, NULL, 5, 0,
	// 				K_NO_WAIT);


	return 0;
}
