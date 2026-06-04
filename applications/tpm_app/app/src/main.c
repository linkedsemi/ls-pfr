/*
 * Copyright (c) 2022 3mdeb
 *
 * SPDX-License-Identifier: Apache-2.0
 */
/*spi_filter*/
#include <zephyr/drivers/spi.h>
#include <sys/_stdint.h>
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
#include "zephyr/arch/common/sys_io.h"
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
#if TPM_APP_BUILD_TEST
#include "tpm_app_test.h"
#endif
#include "reg_sec_pmu_rg.h"
#include <reg_spid.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>
#include <ls_soc_gpio.h>

LOG_MODULE_REGISTER(tpm_main, LOG_LEVEL_DBG);

K_THREAD_STACK_DEFINE(tpm_thread_stack, 16384);
/* Startup + Pre-probe SelfTest(full) on dedicated stack; main only waits on semaphore. */
K_THREAD_STACK_DEFINE(twpm_bringup_stack, 32768);
static struct k_thread twpm_bringup_thread;
static K_SEM_DEFINE(twpm_bringup_done, 0, 1);
struct k_thread tpm_thread;
k_tid_t tpm_thread_id;
K_SEM_DEFINE(tpm_cmd_sem, 0, 1);

extern unsigned char _g_locality;

static uint8_t tpm_cmd_buf[2048];
static uint32_t tpm_cmd_len = 0;
static uint8_t _g_active_locality = 0xFF;
static uint8_t g_request_use_mask = 0x00;
static uint8_t g_been_seized_mask = 0x00;
static bool g_tpm_establishment = true;
static bool g_global_int_enable = false;
static bool g_command_ready_int_enable = false;
static bool g_locality_change_int_enable = false;
static bool g_sts_valid_int_enable = false;
static bool g_data_avail_int_enable = false;
static bool g_command_ready_int_occurred = false;
static bool g_locality_change_int_occurred = false;
static bool g_sts_valid_int_occurred = false;
static bool g_data_avail_int_occurred = false;
static uint8_t g_irq_num = 0x0;
enum tpm_flow_state {
	TPM_FLOW_IDLE = 0,
	TPM_FLOW_READY,
	TPM_FLOW_CMD_RECEPTION,
	TPM_FLOW_CMD_RECEPTION_LAST,
	TPM_FLOW_CMD_EXECUTION,
	TPM_FLOW_CMD_COMPLETION,
};
static enum tpm_flow_state g_flow_state = TPM_FLOW_IDLE;
static bool g_sts_command_ready = false;
static bool g_sts_expect = false;
static bool g_sts_data_avail = false;

#define TPM_MAX_BUF_SIZE 2048
static uint8_t g_tpm_cmd_buf[TPM_MAX_BUF_SIZE];
static uint32_t g_tpm_cmd_ptr = 0;       // 当前缓冲区指针
static uint32_t g_tpm_expected_len = 0;  // 从 Header 解析出的指令总长
static uint8_t g_tpm_rsp_buf[TPM_MAX_BUF_SIZE]; // 存储算法输出的结果
static uint32_t g_tpm_rsp_len = 0;               // 结果总长度
static uint32_t g_tpm_rsp_ptr = 0;               // 当前主机读到了第几个字节
/* SPI 回调在 ISR 上下文：只记时间，在线程里打印。 */
static volatile int64_t g_cmd_fifo_first_ms = -1;
static volatile int64_t g_cmd_fifo_complete_ms = -1;

// #define TWPM_RAM_BASE       ((void *)DT_REG_ADDR(DT_NODELABEL(twpmram)))
#define TWPM_RAM_BASE        ((void *)DT_REG_ADDR(DT_ALIAS(twpmram)))
#define SPIS_BASE            DT_REG_ADDR(DT_ALIAS(twpm))
#define REG_ADDR(offset)     (SPIS_BASE + (offset))
//#define TPM_READ_FIFO_BASE   (SPIS_BASE + 0x1CF0) /* egress SRAM 末段；非 SPI 回读路径 */
#define TPM_WRITE_FIFO_BASE  (SPIS_BASE + 0x1F80) // ingress_buffer供代码读指令0x1F7C-0x1FBC

/* 只改这一项（，会写到 capability 寄存器 bit 9:10） */
#define DataTransferSizeSupport      3U
#define TPM_INTF_CAPABILITY_BASE    0x30000115U
#define TPM_INTF_CAPABILITY_VAL \
	(TPM_INTF_CAPABILITY_BASE | (((DataTransferSizeSupport) & 3U) << 9))
//#define TPM_INTF_CAPABILITY_VAL 0x30000715U
// #define TPM_INGRESS_FIFO_BYTES 64U

#define TPM_STS_VALID          (1 << 7)
#define TPM_STS_COMMAND_READY  (1 << 6)
#define TPM_STS_EXPECT         (1 << 3)
#define TPM_STS_DATA_AVAIL     (1 << 4)
#define TPM_STS_FAMILY_TPM20   (1 << 26) // Bit 27:26 = 01
#define TPM_STS_BURST_COUNT(v) ((uint32_t)(v) << 8)

#if (TPM_INTF_DATA_XFER_ENC) == 0U
#define TPM_MAX_SPI_XFER       1U
#elif (TPM_INTF_DATA_XFER_ENC) == 1U
#define TPM_MAX_SPI_XFER       8U
#elif (TPM_INTF_DATA_XFER_ENC) == 2U
#define TPM_MAX_SPI_XFER       32U
#else /* 3U */
#define TPM_MAX_SPI_XFER       64U
#endif
// #define TPM_MAX_SPI_XFER       64U
#define TPM_TIS_BURST_COUNT    TPM_MAX_SPI_XFER


#define TPM_HEX_DUMP_LINE 32U

static void tpm_hex_dump_raw(const char *label, const uint8_t *data, uint32_t len)
{
	LOG_RAW("%s (%u bytes):\n", label, len);
	for (uint32_t i = 0; i < len; i += TPM_HEX_DUMP_LINE) {
		uint32_t chunk = MIN(TPM_HEX_DUMP_LINE, len - i);

		LOG_RAW("%04x:", i);
		for (uint32_t j = 0; j < chunk; j++) {
			LOG_RAW(" %02x", data[i + j]);
		}
		LOG_RAW("\n");
	}
}

static uint32_t tpm_spi_payload_len(uint8_t spi_cmd)
{
	return (uint32_t)((spi_cmd & 0x3FU) + 1U);
}

/*
 * 从 ingress 内 TPM Write FIFO 读出主机写入的数据。
 * 硬件仅支持按 word 访问（不支持 byte read/write），小端字内 byte0 在最低位。
 */
static void tpm_ingress_read_bytes(uint8_t *dst, uint32_t nbytes)
{
	uintptr_t fifo = TPM_WRITE_FIFO_BASE;
	uint32_t limit = MIN(nbytes, TPM_MAX_SPI_XFER);
	uint32_t words = (limit + 3U) / 4U;//向上取整
	uint32_t w;

	for (w = 0; w < words; w++) {
		uint32_t word = sys_read32(fifo + (w * 4U));
		uint32_t base = w * 4U;

		if (base < limit) {
			dst[base] = (uint8_t)(word & 0xFFU);
		}
		if (base + 1U < limit) {
			dst[base + 1U] = (uint8_t)((word >> 8) & 0xFFU);
		}
		if (base + 2U < limit) {
			dst[base + 2U] = (uint8_t)((word >> 16) & 0xFFU);
		}
		if (base + 3U < limit) {
			dst[base + 3U] = (uint8_t)((word >> 24) & 0xFFU);
		}
	}
}

/*
 * 经 SPID_TPM_READ_FIFO 向主机回传本帧数据；每次 sys_write32 写一个小端 word（最多 4 字节）。
 * fifo_bytes：本帧 SPI 将 clock 的字节数；src_len：其中写入真实响应的字节数（其余 pad）。
 */
static void tpm_write_fifo_words(const uint8_t *src, uint32_t src_len,
				     uint32_t total_size, uint8_t pad_byte)
{
	uint32_t limit = MIN(total_size, TPM_MAX_SPI_XFER);
	uint32_t words = (limit + 3U) / 4U;//向上取整
	uint32_t w;

	for (w = 0; w < words; w++) {
		uint32_t base = w * 4U;
		uint32_t word = 0;
		uint32_t b;

		for (b = 0; b < 4U; b++) {
			uint32_t idx = base + b;
			uint8_t byte;

			if (idx >= limit) {
				break;
			}
			if (src != NULL && idx < src_len) {
				byte = src[idx];
			} else {
				byte = pad_byte;
			}
			word |= (uint32_t)byte << (b * 8U);
		}
		sys_write32(word, REG_ADDR(SPID_TPM_READ_FIFO));
	}
}

static void sync_sts_from_state(void)
{
	uint32_t sts_val = TPM_STS_FAMILY_TPM20 |
			   TPM_STS_BURST_COUNT(TPM_TIS_BURST_COUNT) |
			   TPM_STS_VALID;

	if (g_sts_command_ready) {
		sts_val |= TPM_STS_COMMAND_READY;
	}
	if (g_sts_data_avail) {
		sts_val |= TPM_STS_DATA_AVAIL;
	}
	if (g_sts_expect) {
		sts_val |= TPM_STS_EXPECT;
	}

	sys_write32(sts_val, REG_ADDR(SPID_TPM_STS));
}

static void tpm_thread_entry(void *p0, void *p1, void *p2)
{
	while (1) {
		/*等待信号量 (K_MSEC(1000) 超时用于维持 TPM 内部 64位时钟)*/
		if (k_sem_take(&tpm_cmd_sem, K_MSEC(1000)) == 0) {
		const int64_t t_worker = k_uptime_get();
		const int64_t t_first = g_cmd_fifo_first_ms;
		const int64_t t_complete = g_cmd_fifo_complete_ms;
		int64_t rx_span_ms = -1;
		int64_t sched_lag_ms = -1;

		if (t_first >= 0 && t_complete >= 0 && t_complete >= t_first) {
			rx_span_ms = t_complete - t_first;
			sched_lag_ms = t_worker - t_complete;
		}
		LOG_INF("tpm_worker: cmd=%u t_first=%lld t_complete=%lld rx_span=%lld sched_lag=%lld ms",
			(unsigned int)tpm_cmd_len, (long long)t_first, (long long)t_complete,
			(long long)rx_span_ms, (long long)sched_lag_ms);

		// 准备接收协议栈结果的指针和长度
		uint32_t rsp_size = TPM_MAX_BUF_SIZE;
		uint8_t *rsp_ptr = g_tpm_rsp_buf; // 写到全局响应缓冲区
		LOG_RAW("TPM <- receive: =%d bytes\n", tpm_cmd_len);
		// tpm_hex_dump_raw("TPM cmd in", tpm_cmd_buf, tpm_cmd_len);
		/* 执行算法逻辑tpm_cmd_buf 中已经是 handle_fifo_reg 拼接好的完整字节流*/
		twpm_run_command(tpm_cmd_len, tpm_cmd_buf, &rsp_size, &rsp_ptr);
		g_tpm_rsp_len = rsp_size;
		g_tpm_rsp_ptr = 0; // 重置读指针，等待主机来取
		// tpm_hex_dump_raw("TPM rsp out", g_tpm_rsp_buf, rsp_size);

		LOG_RAW("TPM <-rsp: %d bytes\n",rsp_size);

		/* 命令执行完成后进入 completion 阶段，等待主机读响应。 */
		g_flow_state = TPM_FLOW_CMD_COMPLETION;
		g_sts_data_avail = true;
		g_sts_expect = false;
		g_sts_command_ready = false;
		sync_sts_from_state();


		} else {
			/* * 超时处理： 定期调用 _plat__TimerRead() 维持 TPM 内部时钟，防止 32位硬件定时器溢出导致授权失败*/
			_plat__TimerRead();
		}
	}
}
static void tpm_abort_command_flow(void)
{
	g_tpm_cmd_ptr = 0;
	g_tpm_expected_len = 0;
	g_tpm_rsp_len = 0;
	g_tpm_rsp_ptr = 0;
	tpm_cmd_len = 0;
	memset(g_tpm_cmd_buf, 0, sizeof(g_tpm_cmd_buf));
	memset(tpm_cmd_buf, 0, sizeof(tpm_cmd_buf));
	memset(g_tpm_rsp_buf, 0, sizeof(g_tpm_rsp_buf));
	k_sem_reset(&tpm_cmd_sem);
	g_flow_state = TPM_FLOW_IDLE;
	g_sts_expect = false;
	g_sts_data_avail = false;
	g_sts_command_ready = false;
	sync_sts_from_state();
}

static void tpm_reset_cmd_reception_ready(void)
{
	g_tpm_cmd_ptr = 0;
	g_tpm_expected_len = 0;
	tpm_cmd_len = 0;
	memset(g_tpm_cmd_buf, 0, sizeof(g_tpm_cmd_buf));
	memset(tpm_cmd_buf, 0, sizeof(tpm_cmd_buf));

	g_flow_state = TPM_FLOW_READY;
	g_sts_expect = true;
	g_sts_data_avail = false;
	g_sts_command_ready = true;
	sync_sts_from_state();
}

static uint8_t pick_next_locality_from_requests(void)
{
	for (int loc = 4; loc >= 0; --loc) {
		if (g_request_use_mask & BIT(loc)) {
			return (uint8_t)loc;
		}
	}
	return 0xFF;
}

static void refresh_access_reg(uint8_t locality)
{
	uint8_t pending = (uint8_t)(g_request_use_mask & (uint8_t)~BIT(locality));
	uint8_t access_val = 0x80;

	if (locality == _g_active_locality) {
		access_val |= BIT(5);
	}
	if (g_been_seized_mask & BIT(locality)) {
		access_val |= BIT(4);
	}
	if (pending) {
		access_val |= BIT(2);
	}
	if (g_request_use_mask & BIT(locality)) {
		access_val |= BIT(1);
	}
	if (g_tpm_establishment) {
		access_val |= BIT(0);
	}

	if (locality <= 3) {
		uint32_t reg = sys_read32(REG_ADDR(SPID_TPM_ACCESS_0));
		reg &= ~(0xFFu << (locality * 8));
		reg |= ((uint32_t)access_val << (locality * 8));
		sys_write32(reg, REG_ADDR(SPID_TPM_ACCESS_0));
	} else {
		sys_write32(access_val, REG_ADDR(SPID_TPM_ACCESS_1));
	}
}

static void refresh_all_access_regs(void)
{
	for (uint8_t locality = 0; locality < 5; ++locality) {
		refresh_access_reg(locality);
	}
}

static void refresh_int_regs(void)
{
	uint32_t int_enable = 0;
	uint32_t int_status = 0;

	int_enable |= g_data_avail_int_enable ? BIT(0) : 0U;
	int_enable |= g_sts_valid_int_enable ? BIT(1) : 0U;
	int_enable |= g_locality_change_int_enable ? BIT(2) : 0U;
	int_enable |= BIT(4);
	int_enable |= g_command_ready_int_enable ? BIT(7) : 0U;
	int_enable |= g_global_int_enable ? BIT(31) : 0U;

	int_status |= g_data_avail_int_occurred ? BIT(0) : 0U;
	int_status |= g_sts_valid_int_occurred ? BIT(1) : 0U;
	int_status |= g_locality_change_int_occurred ? BIT(2) : 0U;
	int_status |= g_command_ready_int_occurred ? BIT(7) : 0U;

	sys_write32(int_enable, REG_ADDR(SPID_TPM_INT_ENABLE));
	sys_write32(g_irq_num & 0x0F, REG_ADDR(SPID_TPM_INT_VECTOR));
	sys_write32(int_status, REG_ADDR(SPID_TPM_INT_STATUS));
}

static void handle_access_reg(const struct device *dev, bool is_write, uint8_t locality) {
	ARG_UNUSED(dev);
	uint8_t write_data = 0;

	if (is_write) {
		write_data = (uint8_t)sys_read32(TPM_WRITE_FIFO_BASE);
		// requestUse (Bit 1)
		if (write_data & BIT(1)) {
			if (_g_active_locality == 0xFF) {
				_g_active_locality = locality;
				g_request_use_mask &= (uint8_t)~BIT(locality);
			} else if (_g_active_locality != locality) {
				g_request_use_mask |= BIT(locality);
			}
		// Seize (Bit 3)
		} else if (write_data & BIT(3)) {
			if (_g_active_locality == 0xFF) {
				_g_active_locality = locality;
				g_request_use_mask &= (uint8_t)~BIT(locality);
			} else if (locality > _g_active_locality) {
				g_been_seized_mask |= BIT(_g_active_locality);
				_g_active_locality = locality;
				g_request_use_mask &= (uint8_t)~BIT(locality);
				tpm_abort_command_flow();
			}
		// clear beenSeized (Bit 4)
		} else if (write_data & BIT(4)) {
			g_been_seized_mask &= (uint8_t)~BIT(locality);
		// activeLocality release/handoff (Bit 5)
		} else if (write_data & BIT(5)) {
			if (locality == _g_active_locality) {
				uint8_t next = pick_next_locality_from_requests();
				if (next == 0xFF) {
					// _g_active_locality = 0;
					_g_active_locality = 0xFF;
				} else {
					_g_active_locality = next;
					g_request_use_mask &= (uint8_t)~BIT(next);
				}
				tpm_abort_command_flow();
			} else if (g_request_use_mask & BIT(locality)) {
				g_request_use_mask &= (uint8_t)~BIT(locality);
			}
		}
	}

	refresh_all_access_regs();

	// if ((prev_active != 0xFF) && (_g_active_locality == 0xFF)) {
	// 	LOG_WRN("locality released: write_data=0x%02x locality=%u active %d->-1 req=0x%02x seized=0x%02x",
	// 		write_data, locality, (int)prev_active, g_request_use_mask, g_been_seized_mask);
	// }
}

static void handle_int_enable_reg(bool is_write)
{
	if (is_write) {
		uint32_t write_data = sys_read32(TPM_WRITE_FIFO_BASE);
		uint8_t byte0 = (uint8_t)(write_data & 0xFF);
		uint8_t byte3 = (uint8_t)((write_data >> 24) & 0xFF);

		g_data_avail_int_enable      = (byte0 & BIT(0)) != 0U;
		g_sts_valid_int_enable       = (byte0 & BIT(1)) != 0U;
		g_locality_change_int_enable = (byte0 & BIT(2)) != 0U;
		g_command_ready_int_enable   = (byte0 & BIT(7)) != 0U;
		g_global_int_enable          = (byte3 & BIT(7)) != 0U;
	}

	refresh_int_regs();
}

static void handle_int_vector_reg(bool is_write)
{
	if (is_write) {
		uint8_t write_data = (uint8_t)sys_read32(TPM_WRITE_FIFO_BASE);
		g_irq_num = write_data & 0x0F;
	}

	refresh_int_regs();
}

static void handle_int_status_reg(bool is_write)
{
	if (is_write) {
		uint32_t write_data = sys_read32(TPM_WRITE_FIFO_BASE);
		uint8_t byte0 = (uint8_t)(write_data & 0xFF);

		if (byte0 & BIT(0)) {
			g_data_avail_int_occurred = false;
		}
		if (byte0 & BIT(1)) {
			g_sts_valid_int_occurred = false;
		}
		if (byte0 & BIT(2)) {
			g_locality_change_int_occurred = false;
		}
		if (byte0 & BIT(7)) {
			g_command_ready_int_occurred = false;
		}
	}

	refresh_int_regs();
}

static void handle_fifo_reg(const struct device *dev, bool is_write, uint8_t spi_cmd)
{
	ARG_UNUSED(dev);

	if (is_write) {
		uint8_t fifo_bytes;

		if (g_tpm_rsp_len > 0) {
			LOG_WRN("FIFO Write rejected: Response still pending in buffer");
			return;
		}

		fifo_bytes = tpm_spi_payload_len(spi_cmd);
		if (g_tpm_cmd_ptr + fifo_bytes > TPM_MAX_BUF_SIZE) {
			LOG_ERR("TPM FIFO Buffer Overflow!");
			return;
		}

		if (g_tpm_cmd_ptr == 0U) {
			g_cmd_fifo_first_ms = k_uptime_get();
		}

		tpm_ingress_read_bytes(&g_tpm_cmd_buf[g_tpm_cmd_ptr], fifo_bytes);
		g_tpm_cmd_ptr += fifo_bytes;
		// 解析长度：收齐至少 6 字节（Tag+Length）后解析一次总长度
		if (g_tpm_expected_len == 0 && g_tpm_cmd_ptr >= 6) {
			// TPM 命令格式：Tag(2) + Length(4) + ...
			// 长度在 index 2, 3, 4, 5
			g_tpm_expected_len = (g_tpm_cmd_buf[2] << 24) |
					(g_tpm_cmd_buf[3] << 16) |
					(g_tpm_cmd_buf[4] << 8)  |
					(g_tpm_cmd_buf[5]);
		}
		//状态管理与 STS 更新
		if (g_tpm_expected_len > 0 && g_tpm_cmd_ptr >= g_tpm_expected_len) {
			/* --- 收到最后一个字节 --- */
			g_sts_expect = false;
			g_sts_data_avail = false;
			g_sts_command_ready = false;

			tpm_cmd_len = g_tpm_cmd_ptr;
			if (tpm_cmd_len > sizeof(tpm_cmd_buf)) {
				LOG_ERR("TPM command too long: %u", tpm_cmd_len);
				g_tpm_cmd_ptr = 0;
				g_tpm_expected_len = 0;
				g_sts_expect = false;
				g_sts_data_avail = false;
				g_sts_command_ready = false;
				g_flow_state = TPM_FLOW_IDLE;
				sync_sts_from_state();
				return;
			}
			memcpy(tpm_cmd_buf, g_tpm_cmd_buf, tpm_cmd_len);

			g_tpm_cmd_ptr = 0;
			g_tpm_expected_len = 0;

			/* TIS 规定可在收齐 FIFO 后再写 STS 的 tpmGo；Linux tpm_tis_spi 的 GO
			 * 往往晚于末字节很久，probe 超时窗口会先到期。收齐即投递执行线程。
			 */
			g_flow_state = TPM_FLOW_CMD_EXECUTION;
			sync_sts_from_state();
			g_cmd_fifo_complete_ms = k_uptime_get();
			k_sem_give(&tpm_cmd_sem);
		} else {
			/* --- 还没收到最后一个字节 --- */
			g_sts_expect = true;
			g_sts_data_avail = false;
			g_sts_command_ready = false;
			g_flow_state = TPM_FLOW_CMD_RECEPTION;
			sync_sts_from_state();


		}

	} else {
		uint32_t fifo_bytes = tpm_spi_payload_len(spi_cmd);

		if (g_tpm_rsp_len > 0 && g_tpm_rsp_ptr < g_tpm_rsp_len) {
			uint32_t remaining = g_tpm_rsp_len - g_tpm_rsp_ptr;
			/* fifo_bytes <= remaining：写 fifo_bytes 个真实字节；
			 * fifo_bytes > remaining：写 remaining 个真实字节，其余填 0xFF。
			 */
			uint32_t to_send = MIN(fifo_bytes, remaining);

			tpm_write_fifo_words(&g_tpm_rsp_buf[g_tpm_rsp_ptr], to_send,
						 fifo_bytes, 0xFF);
			g_tpm_rsp_ptr += to_send;

			// 如果读完了最后一个字节
			if (g_tpm_rsp_ptr >= g_tpm_rsp_len) {
				// 清除 DATA_AVAIL 标志，表示数据取完了
				g_sts_expect = false;
				g_sts_data_avail = false;
				g_sts_command_ready = false;
				g_flow_state = TPM_FLOW_IDLE;
				sync_sts_from_state();
				// tpm_update_sts(TPM_STS_VALID, TPM_STS_DATA_AVAIL);
				memset(g_tpm_rsp_buf, 0, TPM_MAX_BUF_SIZE);
				g_tpm_rsp_len = 0;
				g_tpm_rsp_ptr = 0;
			}else {
				g_sts_data_avail = true;
				g_sts_expect = false;
				g_sts_command_ready = false;
				g_flow_state = TPM_FLOW_CMD_COMPLETION;
				sync_sts_from_state();
			}
		} else {
			tpm_write_fifo_words(NULL, 0, fifo_bytes, 0xFF);
			// sys_write32(0xFF, REG_ADDR(SPID_TPM_READ_FIFO));
		}
	}
}

static void handle_sts_reg(const struct device *dev, bool is_write)
{
	ARG_UNUSED(dev);

	if (is_write) {
		uint32_t write_data = sys_read32(TPM_WRITE_FIFO_BASE);
		uint8_t byte0 = (uint8_t)(write_data & 0xFF);
		bool command_ready = (byte0 & TPM_STS_COMMAND_READY) != 0U;
		bool tpm_go = (byte0 & BIT(5)) != 0U;
		bool response_retry = (byte0 & BIT(1)) != 0U;

		switch (g_flow_state) {
		case TPM_FLOW_IDLE:
			if (command_ready) {
				g_tpm_cmd_ptr = 0;
				g_tpm_expected_len = 0;
				g_tpm_rsp_len = 0;
				g_tpm_rsp_ptr = 0;
				tpm_cmd_len = 0;
				memset(g_tpm_cmd_buf, 0, TPM_MAX_BUF_SIZE);
				memset(tpm_cmd_buf, 0, sizeof(tpm_cmd_buf));
				memset(g_tpm_rsp_buf, 0, TPM_MAX_BUF_SIZE);
				k_sem_reset(&tpm_cmd_sem);
				g_flow_state = TPM_FLOW_READY;
				g_sts_expect = true;
				g_sts_command_ready = true;
				g_sts_data_avail = false;
			}
			break;
		case TPM_FLOW_READY:
			if (command_ready) {
				/* Host may re-assert commandReady during startup/probe.
				 * Keep interface in READY/EXPECT instead of falling back to IDLE.
				 */
				tpm_reset_cmd_reception_ready();
			}
			break;
		case TPM_FLOW_CMD_RECEPTION:
			if (command_ready) {
				/* Do not wipe an in-flight command. Linux probe may toggle
				 * commandReady while bytes are already streaming in.
				 */
				if (g_tpm_cmd_ptr == 0U) {
					tpm_reset_cmd_reception_ready();
				}
			}
			break;
		case TPM_FLOW_CMD_EXECUTION:
			/* Ignore commandReady while a command is executing to avoid
			 * clobbering an in-flight response state.
			 */
			break;
		case TPM_FLOW_CMD_RECEPTION_LAST:
			/* Some hosts may set commandReady and TPM_GO in close succession
			 * (or even the same STS write). Once full command bytes are
			 * received, prioritize TPM_GO to start execution immediately.
			 */
			if (tpm_go) {
				g_flow_state = TPM_FLOW_CMD_EXECUTION;
				g_sts_expect = false;
				g_sts_command_ready = false;
				g_sts_data_avail = false;
				k_sem_give(&tpm_cmd_sem);
			} else if (command_ready) {
				tpm_abort_command_flow();
			}
			break;
		case TPM_FLOW_CMD_COMPLETION:
			if (command_ready) {
				tpm_abort_command_flow();
			} else if (response_retry) {
				g_tpm_rsp_ptr = 0;
				g_sts_data_avail = (g_tpm_rsp_len > 0);
				g_sts_expect = false;
				g_sts_command_ready = false;
			}
			break;
		default:
			break;
		}
	} else {
		/* Keep mirror STS synchronized on reads. */
	}

	sync_sts_from_state();
}

void tpm_spid_callback(const struct device *dev, uint32_t cb_idx, void *user_data, void *drv_data)
{
	uint32_t intr_stat = sys_read32(REG_ADDR(SPID_INTR_STATE));//0x00
	uint32_t tpm_status = sys_read32(REG_ADDR(SPID_TPM_STATUS)); // 0x808

	// --- 处理异常中止 (Bit 6 & Bit 7) ---
	if (intr_stat & (1 << 7)) {LOG_ERR("TPM RdFIFO Drop: Data written while read cmd inactive.");k_oops();}
	if (intr_stat & (1 << 6)) {// rdfifo_aborted
		if (tpm_status & (1 << 2)){LOG_ERR("Host aborted TPM Read transaction!");k_oops();}
	}
	if (!(intr_stat & (1 << 5))) {return;}// 无头部中断则返回

	// --- 处理正常头部接收 (Bit 5) ---
	// if (intr_stat & (1 << 5)) {
	if(tpm_status& 0x01){
		// 立即读 CMD_ADDR：这是解除物理层 Wait 信号的“开锁”动作
		uint32_t cmd_addr = sys_read32(REG_ADDR(SPID_TPM_CMD_ADDR));
		uint8_t current_locality = (uint8_t)((cmd_addr >> 12) & 0x07);// 解析 Locality (Bit 15:12)
		uint8_t spi_cmd = (uint8_t)(cmd_addr >> 24);
		uint16_t offset = (uint16_t)(cmd_addr & 0x0FFF);
		bool is_write = !(spi_cmd & 0x80);
		if (current_locality > 4) {
			LOG_ERR("Illegal Locality %d", current_locality);
			k_oops();
			goto release_pend;
		}
		_g_locality = current_locality;
		// ---分发请求并进行 Locality 校验 ---
		if (offset == 0x00) {// ACCESS 寄存器 (0x00) - 权限管理
			handle_access_reg(dev, is_write, current_locality);
			goto release_pend;
		}
		if (offset == 0x30) {
			if (!is_write) {//0x00002100;
				sys_write32(0x00002100, REG_ADDR(SPID_TPM_READ_FIFO));

				g_sts_expect = false;
				sync_sts_from_state();

			}
			goto release_pend; // 处理完直接跳到出口
		}

		switch (offset) {
			case 0x08:
				handle_int_enable_reg(is_write);
				goto release_pend;
				break;
			case 0x0C:
				handle_int_vector_reg(is_write);
				goto release_pend;
				break;
			case 0x10:
				handle_int_status_reg(is_write);
				goto release_pend;
				break;
		}
		if (current_locality == _g_active_locality) { // 只有 Active Locality 才能操作其他寄存器
				switch (offset) {
				// case 0x08:
				// 	handle_int_enable_reg(is_write);
				// break;
				// case 0x0C:
				// 	handle_int_vector_reg(is_write);
				// break;
				// case 0x10:
				// 	handle_int_status_reg(is_write);
				// break;
				case 0x18: // STS byte0
					// io_toggle_pin(PA07);io_toggle_pin(PA07);
					// io_toggle_pin(PA07);io_toggle_pin(PA07);
					handle_sts_reg(dev, is_write);
				break;
				case 0x24: // FIFO
					// io_toggle_pin(PA07);io_toggle_pin(PA07);
					handle_fifo_reg(dev, is_write, spi_cmd);
				break;
				default:
					LOG_WRN("Active L%d accessed undefined reg: 0x%x", current_locality, offset);
				break;
			}
			goto release_pend;
		} else {
			LOG_WRN("L%d access denied (Active is L%s)",current_locality,(_g_active_locality == 0xFF) ? "none" : "set");
			LOG_WRN("access denied: cmd_addr=0x%08x _g_locality=%u current=%u active=%d",
				cmd_addr, _g_locality, current_locality,
				(_g_active_locality == 0xFF) ? -1 : (int)_g_active_locality);
		}
	release_pend:
		// uint32_t tpm_status = sys_read32(REG_ADDR(SPID_TPM_STATUS));
		sys_write32(tpm_status & ~(1 << 1), REG_ADDR(SPID_TPM_STATUS));//808清pendding
	}
	// }
}

#define TPM2_RC_SUCCESS 0U

static uint32_t twpm_parse_tpm2_response_rc(const uint8_t *rsp, uint32_t rsp_size)
{
	if (rsp_size < 10U) {
		return 0xFFFFFFFFu;
	}
	return ((uint32_t)rsp[6] << 24) | ((uint32_t)rsp[7] << 16) |
	       ((uint32_t)rsp[8] << 8) | (uint32_t)rsp[9];
}

/* Static: do not put 2k+ response buffer on main stack during SelfTest. */
static uint8_t twpm_boot_rsp[TPM_MAX_BUF_SIZE];
/* TPM2_Startup(CLEAR): startupType 0000 */
static uint8_t twpm_cmd_startup_clear[] = {
	0x80, 0x01, 0x00, 0x00, 0x00, 0x0c, 0x00, 0x00, 0x01, 0x44, 0x00, 0x00
};

static void tpm_early_startup(void)
{
	uint8_t *rsp_ptr = twpm_boot_rsp;
	uint32_t rsp_size = sizeof(twpm_boot_rsp);
	int64_t t0 = k_uptime_get();

	_g_locality = 0;
	twpm_run_command((unsigned int)sizeof(twpm_cmd_startup_clear),
			 (uint8_t *)twpm_cmd_startup_clear, &rsp_size, &rsp_ptr);

	int64_t dt_ms = k_uptime_get() - t0;
	if (rsp_size >= 10U) {
		uint32_t rc = twpm_parse_tpm2_response_rc(rsp_ptr, rsp_size);

		LOG_INF("Early TPM2_Startup done: rc=0x%08x, dt=%lld ms", rc, (long long)dt_ms);
	} else {
		LOG_WRN("Early TPM2_Startup short rsp: size=%u, dt=%lld ms", rsp_size,
			(long long)dt_ms);
	}
}

static void twpm_bringup_thread_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	tpm_early_startup();
	twpm_prest_selftest();
	k_sem_give(&twpm_bringup_done);
}

static void twpm_run_bringup_on_dedicated_stack(void)
{
	k_sem_reset(&twpm_bringup_done);
	k_tid_t tid = k_thread_create(&twpm_bringup_thread, twpm_bringup_stack,
				       K_THREAD_STACK_SIZEOF(twpm_bringup_stack),
				       twpm_bringup_thread_entry, NULL, NULL, NULL, 5, 0,
				       K_NO_WAIT);
	k_thread_name_set(tid, "tpm_bringup");
	if (k_sem_take(&twpm_bringup_done, K_SECONDS(120)) != 0) {
		LOG_ERR("tpm_bringup thread did not finish (timeout)");
	}
}

int main(void)
{
	DEV_INF(DEVICE_DT_GET(DT_ALIAS(twpm)),"Starting TwPM on %s",CONFIG_BOARD_TARGET);
	const struct device *tpm = DEVICE_DT_GET(DT_ALIAS(twpm));

	if (!device_is_ready(tpm)) {
		DEV_ERR(tpm,"SPI device not ready!");
		return	-1;
	}

	int ret =spid_linkedsemi_cold_reset(tpm);
	if (ret != 0) {
		DEV_ERR(tpm,"Cold reset failed: %d", ret);
		return	ret;
	}
	twpm_init();
	twpm_run_bringup_on_dedicated_stack();

	//先于中断注册，避免未配置硬件即使能中断
	init_spid_registers(tpm, INTF_FIFO_MODE);
	spid_linkedsemi_interrupt_register(tpm);

	uint32_t TPM_CFG = sys_read32(REG_ADDR(SPID_TPM_CFG));
	DEV_INF(tpm, "TPM_CAP: 0x%08x", TPM_CFG);

	uint32_t TPM_CAP = sys_read32(REG_ADDR(SPID_TPM_CAP));
	DEV_INF(tpm, "TPM_CAP: 0x%08x", TPM_CAP);

	//配置硬件标识，主机扫描必备0x000115D1//0x00006100原来
	sys_write32(0x000115D1, REG_ADDR(SPID_TPM_DID_VID));
	uint32_t TPM_DID_VID = sys_read32(REG_ADDR(SPID_TPM_DID_VID));
	DEV_INF(tpm, "TPM_DID_VID: 0x%08x", TPM_DID_VID);

	sys_write32(0x00, REG_ADDR(SPID_TPM_RID));
	uint32_t TPM_RID = sys_read32(REG_ADDR(SPID_TPM_RID));
	DEV_INF(tpm, "TPM_RID: 0x%08x", TPM_RID);

	/* Advertise 64-byte SPI frames (DataTransferSizeSupport=11) + static burstCount */
	sys_write32(TPM_INTF_CAPABILITY_VAL, REG_ADDR(SPID_TPM_INTF_CAPABILITY));
	uint32_t INTF_CAPABILITY = sys_read32(REG_ADDR(SPID_TPM_INTF_CAPABILITY));
	DEV_INF(tpm, "INTF_CAPABILITY: 0x%08x", INTF_CAPABILITY);

	// Initialize STS mirror to IDLE (stsValid=1, configurable burstCount, Expect/dataAvail/commandReady=0).
	g_flow_state = TPM_FLOW_IDLE;
	g_sts_command_ready = false;
	g_sts_expect = false;
	g_sts_data_avail = false;
	sync_sts_from_state();

	refresh_all_access_regs();
	refresh_int_regs();
	uint32_t ACCESS_0 = sys_read32(SPIS_BASE + SPID_TPM_ACCESS_0);
	DEV_INF(tpm, "SPID_TPM_ACCESS_0: 0x%08x", ACCESS_0);

	uint32_t ACCESS_1 = sys_read32(SPIS_BASE + SPID_TPM_ACCESS_1);
	DEV_INF(tpm, "SPID_TPM_ACCESS_1: 0x%08x", ACCESS_1);

#if ENABLE_TWPM_BYPASS_TEST
	LOG_INF("twpm_init done, starting bypass selftest + suite...");
	{
		int bypass_rc = tpm_app_bypass_run_after_init(
			&tpm_thread, tpm_thread_stack, K_THREAD_STACK_SIZEOF(tpm_thread_stack),
			&tpm_thread_id);

		if (bypass_rc != 0) {
			LOG_ERR("TwPM bypass test failed: %d", bypass_rc);
			return bypass_rc;
		}
	}
#endif
	LOG_INF("registering spid callback");
	spid_linkedsemi_register_callback(tpm, 0, tpm_spid_callback, NULL);

#if ENABLE_TWPM_BYPASS_TEST
	LOG_INF("spid callback registered");
	LOG_INF("tpm_master");
	tpm_app_bypass_forever_wait();
#endif

	tpm_thread_id = k_thread_create(&tpm_thread, tpm_thread_stack,
					K_THREAD_STACK_SIZEOF(tpm_thread_stack),
					tpm_thread_entry, NULL, NULL, NULL, 5, 0,
					K_NO_WAIT);
	k_thread_name_set(tpm_thread_id, "tpm_worker");
	LOG_INF("TPM SPI slave ready for host (bind/probe after this line)");
	while (1) {
		k_sleep(K_MSEC(5000));

	}


	return 0;
}
