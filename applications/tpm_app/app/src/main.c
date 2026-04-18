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
#include "twpm_bypass_cases.h"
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
K_SEM_DEFINE(twpm_bypass_done_sem, 0, 1);
static int twpm_bypass_result = 0;

static uint8_t tpm_cmd[2048];
static uint32_t tpm_cmd_size = 0;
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
#define TPM_READ_FIFO_DEPTH  64
static uint8_t g_tpm_cmd_buf[TPM_MAX_BUF_SIZE];
static uint32_t g_tpm_cmd_ptr = 0;       // 当前缓冲区指针
static uint32_t g_tpm_expected_len = 0;  // 从 Header 解析出的指令总长
static uint8_t g_tpm_rsp_buf[TPM_MAX_BUF_SIZE]; // 存储算法输出的结果
static uint32_t g_tpm_rsp_len = 0;               // 结果总长度
static uint32_t g_tpm_rsp_ptr = 0;               // 当前主机读到了第几个字节
/* SPI 回调在 ISR 上下文：勿在 handle_fifo_reg 里 LOG_INF（会打乱变参/缓冲）。只记时间，在线程里打印。 */
static volatile int64_t g_cmd_fifo_first_ms = -1;
static volatile int64_t g_cmd_fifo_complete_ms = -1;

// #define TWPM_RAM_BASE       ((void *)DT_REG_ADDR(DT_NODELABEL(twpmram)))
#define TWPM_RAM_BASE        ((void *)DT_REG_ADDR(DT_ALIAS(twpmram)))
#define SPIS_BASE            DT_REG_ADDR(DT_ALIAS(twpm))
#define REG_ADDR(offset)     (SPIS_BASE + (offset))
#define TPM_WRITE_FIFO_ADDR  REG_ADDR(0x1F7C)
#define TPM_READ_FIFO_BASE   (SPIS_BASE + 0x1CF0) // 供代码写回复0x1CF0-0x1D3C
#define ENABLE_TWPM_BYPASS_TEST 0
#define TPM_WRITE_FIFO_BASE  (SPIS_BASE + 0x1F80) // 供代码读指令0x1F7C-0x1FBC

#define TPM_STS_VALID          (1 << 7)
#define TPM_STS_COMMAND_READY  (1 << 6)
#define TPM_STS_EXPECT         (1 << 3)
#define TPM_STS_DATA_AVAIL     (1 << 4)
#define TPM_STS_FAMILY_TPM20   (1 << 26) // Bit 27:26 = 01
#define TPM_STS_BURST_COUNT(v) ((uint32_t)(v) << 8)
#define TPM_TIS_BURST_COUNT    1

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
static void tpm_thread_entry(void *p0, void *p1, void *p2)
{
	// LOG_DBG("TPM Worker Thread Started.");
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
		for (int i = 0; i < tpm_cmd_len; i++) {
			LOG_RAW("%02x ", tpm_cmd_buf[i]);
		}
		LOG_RAW("\n");
		/* 执行算法逻辑tpm_cmd_buf 中已经是 handle_fifo_reg 拼接好的完整字节流*/
		twpm_run_command(tpm_cmd_len, tpm_cmd_buf, &rsp_size, &rsp_ptr);
		io_toggle_pin(PA05);io_toggle_pin(PA05);
		io_toggle_pin(PA05);io_toggle_pin(PA05);
		io_toggle_pin(PA05);io_toggle_pin(PA05);
		io_toggle_pin(PA05);io_toggle_pin(PA05);
		g_tpm_rsp_len = rsp_size;
		g_tpm_rsp_ptr = 0; // 重置读指针，等待主机来取

		LOG_RAW("TPM <-rsp: %d bytes\n",rsp_size);
		for (int i = 0; i < rsp_size; i++) {
			LOG_RAW("%02x ", g_tpm_rsp_buf[i]);
		}
		LOG_RAW("\n");

		/* 命令执行完成后进入 completion 阶段，等待主机读响应。 */
		g_flow_state = TPM_FLOW_CMD_COMPLETION;
		g_sts_data_avail = true;
		g_sts_expect = false;
		g_sts_command_ready = false;
		sync_sts_from_state();
		// LOG_DBG("TPM Response Ready. Len: %d, STS: 0x%02x", rsp_size, (uint8_t)sts);
		// k_sem_reset(&tpm_cmd_sem);
		// LOG_DBG("TPM Loop Completed. Waiting for next cmd...");

		} else {
			/* * 超时处理： 定期调用 _plat__TimerRead() 维持 TPM 内部时钟，防止 32位硬件定时器溢出导致授权失败*/
			_plat__TimerRead();
			// LOG_INF("thread111");
		}
	}
}
#if ENABLE_TWPM_BYPASS_TEST
static uint8_t tpm_cmd_full_buf[2048];
static uint32_t tpm_bytes_received = 0;
static uint32_t tpm_total_expected = 0;
/* Worker-private request buffer.
 * The SPI callback/ISR may update tpm_cmd_full_buf concurrently with the worker
 * executing TwPM. We snapshot/copy the request into this buffer to avoid
 * races and memory corruption.
 */
static uint8_t tpm_worker_cmd_buf[2048];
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
		/* Snapshot the request under interrupt lock to avoid races with
		 * tpm_spid_callback() overwriting tpm_cmd_full_buf.
		 */
		unsigned int key = irq_lock();
		uint32_t requestSize = tpm_total_expected;
		uint32_t bytes_received_snapshot = tpm_bytes_received;
		uint16_t tag = ((uint16_t)tpm_cmd_full_buf[0] << 8) | tpm_cmd_full_buf[1];
		uint32_t size_field = ((uint32_t)tpm_cmd_full_buf[2] << 24) |
				       ((uint32_t)tpm_cmd_full_buf[3] << 16) |
				       ((uint32_t)tpm_cmd_full_buf[4] << 8) |
				       ((uint32_t)tpm_cmd_full_buf[5]);
		bool snapshot_ok = true;
		if (requestSize < 10 || requestSize > sizeof(tpm_worker_cmd_buf) ||
		    bytes_received_snapshot < 6 ||
		    bytes_received_snapshot < requestSize ||
		    !((tag == 0x8001u) || (tag == 0x8002u)) ||
		    size_field != requestSize) {
			snapshot_ok = false;
		}
		if (snapshot_ok) {
			/* Copy request under lock so ISR cannot overwrite source buffer. */
			memcpy(tpm_worker_cmd_buf, tpm_cmd_full_buf, requestSize);
		}

		/* Reset globals early so the ISR can start collecting the next frame,
		 * while the worker is still executing TwPM on our private buffer.
		 */
		tpm_bytes_received = 0;
		tpm_total_expected = 0;
		irq_unlock(key);

		/* Basic validation on the snapshot */
		if (!snapshot_ok) {
			LOG_ERR("tpm_worker: bad snapshot requestSize=%u tracked=%u tag=0x%04x header_size=%u",
				requestSize, bytes_received_snapshot, tag, size_field);
			continue;
		}

		/* 调用协议栈执行哈希或加密操作
		 * 传入 &p_rsp 以满足 unsigned char ** 的要求
		 */
		twpm_run_command(requestSize, tpm_worker_cmd_buf, &rsp_len, &p_rsp);

		if (p_rsp == NULL || rsp_len < 10 || rsp_len > sizeof(rsp_buf)) {
			LOG_ERR("tpm_worker: invalid response ptr/len rsp_len=%u p_rsp=%p",
				rsp_len, p_rsp);
			tpm_bytes_received = 0;
			tpm_total_expected = 0;
			continue;
		}

		// 1. 将计算结果写入 Egress Buffer
		// tpm_write_fifo_safe(TPM_READ_FIFO_BASE, rsp_buf, rsp_len);
		tpm_write_fifo_safe((uint32_t)TPM_READ_FIFO_BASE, p_rsp, rsp_len);

		// 2. 握手：设置 dataAvail=1, 并填入 BurstCount (rsp_len)
		// 此时 expect 位会自动变为 0
		uint32_t sts_val = (1 << 4) | (rsp_len << 8);
		sys_write32(sts_val, REG_ADDR(SPID_TPM_STS));

		// 3. 重置计数器，准备下一轮
		/* Already reset before TwPM execution. */
		}
	}
}
#endif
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

static void handle_fifo_reg(const struct device *dev, bool is_write, uint8_t spi_cmd) {
	if (is_write) {
		if (g_tpm_rsp_len > 0) {
			LOG_WRN("FIFO Write rejected: Response still pending in buffer");
			// 根据硬件特性决定是否报错或忽略
			return;
		}
		// 1. 获取本次 SPI 事务中携带的有效载荷长度 (PTP: cmd & 0x3F + 1)
		// 按照你描述的 00 d4 00 24 07 00，载荷长度是 (0x07 & 0x3F) + 1 = 8 字节？
		// 注意：通常单个字节写入时载荷长度为 1。这里取协议定义的长度。
		uint32_t payload_len = (spi_cmd & 0x3F) + 1;
		if (g_tpm_cmd_ptr + payload_len > TPM_MAX_BUF_SIZE) {
			LOG_ERR("TPM FIFO Buffer Overflow!");
			return;
		}

		// 搬运数据：从硬件 FIFO 读出这 1 个字节，存入全局 buffer
		// 注意：即便 payload_len 是 1，硬件寄存器通常也是 32-bit 对齐的
		uint32_t word_val = sys_read32(TPM_WRITE_FIFO_BASE);
		if (g_tpm_cmd_ptr < TPM_MAX_BUF_SIZE) {
			g_tpm_cmd_buf[g_tpm_cmd_ptr] = (uint8_t)(word_val & 0xFF);
			g_tpm_cmd_ptr++;
			if (g_tpm_cmd_ptr == 1U) {
				g_cmd_fifo_first_ms = k_uptime_get();
			}
		} else {
			LOG_ERR("TPM Buffer Full!");
			return;
		}
		// 解析长度：只有当收齐前 6 个字节时，才解析一次总长度
		if (g_tpm_expected_len == 0 && g_tpm_cmd_ptr == 6) {
			// TPM 命令格式：Tag(2) + Length(4) + ...
			// 长度在 index 2, 3, 4, 5
			g_tpm_expected_len = (g_tpm_cmd_buf[2] << 24) |
					(g_tpm_cmd_buf[3] << 16) |
					(g_tpm_cmd_buf[4] << 8)  |
					(g_tpm_cmd_buf[5]);
			// LOG_DBG("TPM Total Len Parsed: %d", g_tpm_expected_len);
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
			// io_toggle_pin(PA05);io_toggle_pin(PA05);
			// io_toggle_pin(PA05);io_toggle_pin(PA05);
			// io_toggle_pin(PA05);io_toggle_pin(PA05);
			// io_toggle_pin(PA05);io_toggle_pin(PA05);
			g_sts_expect = true;
			g_sts_data_avail = false;
			g_sts_command_ready = false;
			g_flow_state = TPM_FLOW_CMD_RECEPTION;
			sync_sts_from_state();
			// io_toggle_pin(PA05);io_toggle_pin(PA05);
			// io_toggle_pin(PA05);io_toggle_pin(PA05);


		}

	}else {
		if (g_tpm_rsp_len > 0 && g_tpm_rsp_ptr < g_tpm_rsp_len) {
			// 每次填入 1 个字节到硬件 FIFO (对应主机的 1 byte 读事务)
			sys_write32((uint32_t)g_tpm_rsp_buf[g_tpm_rsp_ptr], REG_ADDR(SPID_TPM_READ_FIFO));
			g_tpm_rsp_ptr++;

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

			// 如果没有数据却来读，填入 dummy 0xFF 或根据协议处理
			sys_write32(0xFF, REG_ADDR(SPID_TPM_READ_FIFO));
		}
	}
		// LOG_DBG("read 0x24");

		// sys_write32(0x8001, REG_ADDR(SPID_TPM_READ_FIFO));
		// io_toggle_pin(PA05);io_toggle_pin(PA05);
		// io_toggle_pin(PA05);io_toggle_pin(PA05);
		// tpm_update_sts(TPM_STS_VALID | TPM_STS_EXPECT, 0);
		// io_toggle_pin(PA07);io_toggle_pin(PA07);
		// io_toggle_pin(PA07);io_toggle_pin(PA07);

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

	// io_toggle_pin(PA05);io_toggle_pin(PA05);
	// 1. 读取中断状态 (驱动 main_isr 已读，但这里重新读以确保逻辑严密)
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
			// io_toggle_pin(PA07);io_toggle_pin(PA07);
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
				// io_toggle_pin(PA07);io_toggle_pin(PA07);
				// io_toggle_pin(PA07);io_toggle_pin(PA07);
				// io_toggle_pin(PA07);io_toggle_pin(PA07);
				// io_toggle_pin(PA07);io_toggle_pin(PA07);

				g_sts_expect = false;
				sync_sts_from_state();
				// io_toggle_pin(PA05);io_toggle_pin(PA05);
				// io_toggle_pin(PA05);io_toggle_pin(PA05);
				// io_toggle_pin(PA05);io_toggle_pin(PA05);
				// io_toggle_pin(PA05);io_toggle_pin(PA05);
				// io_toggle_pin(PA05);io_toggle_pin(PA05);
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
#if ENABLE_TWPM_BYPASS_TEST
// 定义线程：优先级设为中等
/* Increase worker stack to avoid return-context corruption on deep TwPM call paths. */
K_THREAD_DEFINE(tpm_worker, 16384, tpm_thread_entry, NULL, NULL, NULL, 7, 0, 0);
#endif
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

#if ENABLE_TWPM_BYPASS_TEST
static uint32_t be32_load(const uint8_t *buf)
{
	return ((uint32_t)buf[0] << 24) |
	       ((uint32_t)buf[1] << 16) |
	       ((uint32_t)buf[2] << 8) |
	       (uint32_t)buf[3];
}

static int run_one_bypass_case(const char *name, const uint8_t *req, uint32_t req_len,
			       uint32_t expected_cc, const uint32_t *allowed_rc, uint32_t allowed_rc_count)
{
	static uint8_t rsp_buf[2048];
	uint8_t *rsp_ptr = rsp_buf;
	uint32_t rsp_len = sizeof(rsp_buf);

	if (req_len < 10) {
		LOG_ERR("[%s] request too short: %u", name, req_len);
		return -EINVAL;
	}
	if (be32_load(&req[6]) != expected_cc) {
		LOG_ERR("[%s] unexpected CC in request: 0x%08x", name, be32_load(&req[6]));
		return -EINVAL;
	}

	twpm_run_command(req_len, (unsigned char *)req, &rsp_len, (unsigned char **)&rsp_ptr);

	if (rsp_len < 10) {
		LOG_ERR("[%s] response too short: %u", name, rsp_len);
		return -EIO;
	}

	uint32_t rc = be32_load(&rsp_ptr[6]);
	LOG_INF("[%s] rsp_len=%u rc=0x%08x", name, rsp_len, rc);
	LOG_HEXDUMP_DBG(rsp_ptr, rsp_len, "Bypass response");

	bool rc_ok = false;
	for (uint32_t i = 0; i < allowed_rc_count; i++) {
		if (rc == allowed_rc[i]) {
			rc_ok = true;
			break;
		}
	}
	if (!rc_ok) {
		LOG_ERR("[%s] unexpected RC: 0x%08x", name, rc);
		return -EIO;
	}
	return 0;
}

static int run_twpm_bypass_tests(void)
{
	int ret = 0;

	for (uint32_t i = 0; i < twpm_bypass_case_count; i++) {
		const struct twpm_bypass_case *c = twpm_bypass_cases[i];
		ret = run_one_bypass_case(c->name, c->request, c->request_len, c->command_code,
					  c->allowed_rc, c->allowed_rc_count);
		if (ret != 0) {
			return ret;
		}
	}

	LOG_INF("TwPM bypass tests passed");
	return 0;
}

static void twpm_bypass_thread_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	twpm_bypass_result = run_twpm_bypass_tests();
	k_sem_give(&twpm_bypass_done_sem);
}
#endif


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
	// printf(" TwPM on %s\n", CONFIG_BOARD_TARGET);
	// LOG_INF("1Starting TwPM on %s", CONFIG_BOARD_TARGET);
	DEV_INF(DEVICE_DT_GET(DT_ALIAS(twpm)),"2Starting TwPM");
	DEV_INF(DEVICE_DT_GET(DT_ALIAS(twpm)),"Starting TwPM on %s",CONFIG_BOARD_TARGET);
	// IRQ_CONNECT(TWPM_IRQ, 0, twpm_isr, DEVICE_DT_GET(DT_NODELABEL(twpm)), 0);
	// IRQ_CONNECT(TWPM_IRQ, TWPM_IRQ_PRIO, twpm_isr, DEVICE_DT_GET(DT_ALIAS(twpm)), 0);

	io_cfg_output(PA05);
	io_clr_pin(PA05);
	// io_toggle_pin(PA05);
	io_cfg_output(PA07);
	io_clr_pin(PA07);
	io_toggle_pin(PA07);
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
	twpm_init();
	twpm_run_bringup_on_dedicated_stack();
	//中断使能156页
	// sys_write32(0x19, REG_ADDR(SPID_TPM_CFG));

	//硬件行为配置（先于中断注册，避免未配置硬件即使能中断）
	init_spid_registers(tpm, INTF_FIFO_MODE);
	spid_linkedsemi_interrupt_register(tpm);
	// en=1, tpm_mode=0 (FIFO), tpm_reg_chk_dis=1 (不强制 D4 开头，增强兼容)，invalid_locality硬件会放宽对 Locality 的检查。如果主机发送了一个硬件不认识或者“非法”的 Locality 访问，硬件不会直接报错或挂起
	// sys_write32(0x19, REG_ADDR(SPID_TPM_CFG));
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

	// 支持 FIFO 2.0 tpm手册90页BurstCountStatic与中断沿触发不确定 30000715  300007FF 30000697//这个是内置tpm返回的 0x30000115是twpm的处理
	sys_write32(0x30000115, REG_ADDR(SPID_TPM_INTF_CAPABILITY));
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

	// tpm_hardware_test(tpm);
#if ENABLE_TWPM_BYPASS_TEST
	twpm_init();
	LOG_INF("twpm_init done, starting selftest...");
	twpm_selftest();

	twpm_bypass_result = 0;
	tpm_thread_id = k_thread_create(&tpm_thread, tpm_thread_stack,
					K_THREAD_STACK_SIZEOF(tpm_thread_stack),
					twpm_bypass_thread_entry,
					NULL, NULL, NULL,
					5, 0, K_NO_WAIT);
	if (tpm_thread_id == NULL) {
		LOG_ERR("Failed to create bypass test thread");
		return -ENOMEM;
	}
	if (k_sem_take(&twpm_bypass_done_sem, K_FOREVER) != 0) {
		LOG_ERR("Bypass thread wait failed");
		return -EIO;
	}
	ret = twpm_bypass_result;
	if (ret != 0) {
		LOG_ERR("TwPM bypass test failed: %d", ret);
		return ret;
	}
#endif
	// twpm_init();
	// if (twpm_boot_startup_and_selftest(tpm) != 0) {
	// 	return -1;
	// }
	// ACCESS_0 = sys_read32(SPIS_BASE + SPID_TPM_ACCESS_0);
	// DEV_INF(tpm, "SPID_TPM_ACCESS_0: 0x%08x", ACCESS_0);
	// sys_write32(0x81, SPIS_BASE + SPID_TPM_ACCESS_0);
	// ACCESS_0 = sys_read32(SPIS_BASE + SPID_TPM_ACCESS_0);
	// DEV_INF(tpm, "SPID_TPM_ACCESS_0: 0x%08x", ACCESS_0);
	// uint32_t tpm_sts = sys_read32(SPIS_BASE + SPID_TPM_STS);
	// sys_write32(tpm_sts|1<<2, SPIS_BASE + SPID_TPM_STS);
	// tpm_sts = sys_read32(SPIS_BASE + SPID_TPM_STS);
	// DEV_INF(tpm, "tpm_sts: 0x%08x", tpm_sts);

	// 3. 调用驱动初始化并注册回调
	LOG_INF("registering spid callback");
	spid_linkedsemi_register_callback(tpm, 0, tpm_spid_callback, NULL);

#if ENABLE_TWPM_BYPASS_TEST
	LOG_INF("spid callback registered");
	LOG_INF("tpm_master");

	/* In Zephyr, letting main() return is typically not supported (main thread is
	 * treated as essential). Keep it alive.
	 */
	while (1) {
		k_sleep(K_FOREVER);
	}
#endif

	// const struct device *const spifiltermaster = DEVICE_DT_GET(DT_ALIAS(spifiltermaster));
	// spif_switch_to_master(spifiltermaster);
	// int check = spif_pinctrl_master_mode_check(spifiltermaster);
	// __ASSERT_NO_MSG(check);
	// spi_monitor_target_addr(spifiltermaster);
	// LOG_INF("tpm_master");

	tpm_thread_id = k_thread_create(&tpm_thread, tpm_thread_stack,
					K_THREAD_STACK_SIZEOF(tpm_thread_stack),
					tpm_thread_entry, NULL, NULL, NULL, 5, 0,
					K_NO_WAIT);
	k_thread_name_set(tpm_thread_id, "tpm_worker");
	LOG_INF("TPM SPI slave ready for host (bind/probe after this line)");
	while (1) {
		k_sleep(K_MSEC(5000));
		// LOG_INF("System Heartbeat...");
	}


	return 0;
}
