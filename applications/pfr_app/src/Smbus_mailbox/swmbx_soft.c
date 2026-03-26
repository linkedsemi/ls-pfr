// SPDX-License-Identifier: MIT

#include <zephyr/kernel.h>
#include <zephyr/irq.h>
#include <zephyr/logging/log.h>
#include <string.h>
#include "Smbus_mailbox.h"

LOG_MODULE_REGISTER(swmbx_soft, LOG_LEVEL_INF);

#define PFR_MBX_REG_SPACE 0x100
#define SWMBX_DEV_COUNT 0x2
#define SWMBX_NODE_COUNT 0x100
#define SWMBX_FIFO_COUNT 0x4
#define SWMBX_PROTECT_BITMAP 0x8
#define FLAG_MASK (SWMBX_PROTECT | SWMBX_NOTIFY | SWMBX_FIFO)
#define FIFO_NOTIFY_MASK (SWMBX_FIFO_NOTIFY_START | SWMBX_FIFO_NOTIFY_STOP)

struct swmbx_node {
	struct k_sem *sem_notify;  /* 地址命中时触发的通知信号量 */
	uint8_t enable;            /* 当前地址功能位（PROTECT/NOTIFY） */
};

struct swmbx_fifo_data {
	struct k_sem *sem_fifo;    /* FIFO 边界事件信号量（满/空） */
	uint8_t *buffer;           /* FIFO 数据缓冲区 */
	uint16_t head;             /* 写指针 */
	uint16_t tail;             /* 读指针 */
	uint16_t count;            /* 当前已存字节数 */
	uint16_t max_msg_count;    /* FIFO 深度（容量） */
	uint8_t fifo_offset;       /* 绑定的 mailbox 地址 */
	uint8_t enable;            /* FIFO 使能标志 */
	uint8_t notify_flag;       /* FIFO 通知策略（start/stop） */
	bool notify_start;         /* 是否已发过 start 通知 */
	bool fifo_write;           /* 本事务是否有写入 FIFO */
};

struct swmbx_soft_ctx {
	uint8_t regs[PFR_MBX_REG_SPACE];                        /* mailbox 寄存器镜像空间 */
	uint8_t mbx_en;                                         /* 全局行为开关位（FIFO/NOTIFY/PROTECT） */
	struct swmbx_node node[SWMBX_DEV_COUNT][SWMBX_NODE_COUNT];  /* 各端口各地址策略表 */
	struct swmbx_fifo_data fifo[SWMBX_FIFO_COUNT];         /* FIFO 通道配置与运行态 */
	bool mbx_fifo_execute[SWMBX_DEV_COUNT];                /* 当前端口事务是否命中 FIFO */
	uint8_t mbx_fifo_addr[SWMBX_DEV_COUNT];                /* 当前端口命中的 FIFO 地址 */
	uint8_t mbx_fifo_idx[SWMBX_DEV_COUNT];                 /* 当前端口命中的 FIFO 索引 */
};

static struct swmbx_soft_ctx g_swmbx;

static inline unsigned int swmbx_lock_enter(void)
{
	return irq_lock();
}

static inline void swmbx_lock_exit(unsigned int key)
{
	irq_unlock(key);
}

static int check_swmbx_fifo(uint8_t addr, uint8_t *index)
{
	for (uint8_t i = 0; i < SWMBX_FIFO_COUNT; i++) {
		if (g_swmbx.fifo[i].enable && g_swmbx.fifo[i].fifo_offset == addr) {
			*index = i;
			return 1;
		}
	}

	return 0;
}

static int append_fifo_write(uint8_t fifo_idx, uint8_t val)
{
	struct swmbx_fifo_data *fifo = &g_swmbx.fifo[fifo_idx];

	if (!fifo->buffer || fifo->count >= fifo->max_msg_count) {
		return 1;
	}

	fifo->buffer[fifo->head] = val;
	fifo->head = (uint16_t)((fifo->head + 1U) % fifo->max_msg_count);
	fifo->count++;

	return 0;
}

static int peak_fifo_read(uint8_t fifo_idx, uint8_t *val)
{
	struct swmbx_fifo_data *fifo = &g_swmbx.fifo[fifo_idx];

	if (!fifo->buffer || fifo->count == 0U) {
		*val = 0;
		return 1;
	}

	*val = fifo->buffer[fifo->tail];
	fifo->tail = (uint16_t)((fifo->tail + 1U) % fifo->max_msg_count);
	fifo->count--;

	return 0;
}

void swmbx_soft_reset(void)
{
	unsigned int key = swmbx_lock_enter();

	memset(g_swmbx.regs, 0, sizeof(g_swmbx.regs));
	g_swmbx.mbx_en = 0U;
	memset(g_swmbx.node, 0, sizeof(g_swmbx.node));
	memset(g_swmbx.mbx_fifo_execute, 0, sizeof(g_swmbx.mbx_fifo_execute));
	memset(g_swmbx.mbx_fifo_addr, 0, sizeof(g_swmbx.mbx_fifo_addr));
	memset(g_swmbx.mbx_fifo_idx, 0, sizeof(g_swmbx.mbx_fifo_idx));

	for (uint8_t i = 0; i < SWMBX_FIFO_COUNT; i++) {
		g_swmbx.fifo[i].head = 0U;
		g_swmbx.fifo[i].tail = 0U;
		g_swmbx.fifo[i].count = 0U;
		g_swmbx.fifo[i].notify_start = false;
		g_swmbx.fifo[i].fifo_write = false;
		if (g_swmbx.fifo[i].buffer && g_swmbx.fifo[i].max_msg_count) {
			memset(g_swmbx.fifo[i].buffer, 0, g_swmbx.fifo[i].max_msg_count);
		}
	}

	swmbx_lock_exit(key);
}

void swmbx_send_start(uint8_t port, uint8_t addr)
{
	uint8_t fifo_index = 0U;

	if (port >= SWMBX_DEV_COUNT) {
		return;
	}

	unsigned int key = swmbx_lock_enter();

	g_swmbx.mbx_fifo_execute[port] = check_swmbx_fifo(addr, &fifo_index);
	if (g_swmbx.mbx_fifo_execute[port]) {
		g_swmbx.mbx_fifo_addr[port] = addr;
		g_swmbx.mbx_fifo_idx[port] = fifo_index;
	}

	swmbx_lock_exit(key);
}

void swmbx_send_msg(uint8_t port, uint8_t addr, uint8_t *val)
{
	if (port >= SWMBX_DEV_COUNT || !val) {
		return;
	}

	unsigned int key = swmbx_lock_enter();

	if (g_swmbx.mbx_fifo_execute[port] && (g_swmbx.mbx_en & SWMBX_FIFO)) {
		uint8_t fifo_addr = g_swmbx.mbx_fifo_addr[port];
		uint8_t fifo_idx = g_swmbx.mbx_fifo_idx[port];
		struct swmbx_fifo_data *fifo = &g_swmbx.fifo[fifo_idx];

		if (append_fifo_write(fifo_idx, *val)) {
			if (fifo->sem_fifo) {
				k_sem_give(fifo->sem_fifo);
			}
			goto out;
		}

		if ((g_swmbx.mbx_en & SWMBX_NOTIFY) &&
		    (fifo->notify_flag & SWMBX_FIFO_NOTIFY_START) &&
		    !fifo->notify_start &&
		    (g_swmbx.node[port][fifo_addr].enable & SWMBX_NOTIFY) &&
		    g_swmbx.node[port][fifo_addr].sem_notify) {
			k_sem_give(g_swmbx.node[port][fifo_addr].sem_notify);
			fifo->notify_start = true;
		}

		fifo->fifo_write = true;
	} else {
		bool allow_write = true;

		if ((g_swmbx.mbx_en & SWMBX_PROTECT) &&
		    (g_swmbx.node[port][addr].enable & SWMBX_PROTECT)) {
			allow_write = false;
		}

		if ((g_swmbx.mbx_en & SWMBX_NOTIFY) &&
		    (g_swmbx.node[port][addr].enable & SWMBX_NOTIFY) &&
		    g_swmbx.node[port][addr].sem_notify) {
			k_sem_give(g_swmbx.node[port][addr].sem_notify);
		}

		if (allow_write) {
			g_swmbx.regs[addr] = *val;
		}
	}

out:
	swmbx_lock_exit(key);
}

void swmbx_get_msg(uint8_t port, uint8_t addr, uint8_t *val)
{
	if (port >= SWMBX_DEV_COUNT || !val) {
		return;
	}

	unsigned int key = swmbx_lock_enter();

	if (g_swmbx.mbx_fifo_execute[port] && (g_swmbx.mbx_en & SWMBX_FIFO)) {
		uint8_t fifo_idx = g_swmbx.mbx_fifo_idx[port];
		if (peak_fifo_read(fifo_idx, val) && g_swmbx.fifo[fifo_idx].sem_fifo) {
			k_sem_give(g_swmbx.fifo[fifo_idx].sem_fifo);
		}
	} else {
		*val = g_swmbx.regs[addr];
	}

	swmbx_lock_exit(key);
}

void swmbx_send_stop(uint8_t port)
{
	if (port >= SWMBX_DEV_COUNT) {
		return;
	}

	unsigned int key = swmbx_lock_enter();

	if (g_swmbx.mbx_fifo_execute[port]) {
		uint8_t fifo_addr = g_swmbx.mbx_fifo_addr[port];
		uint8_t fifo_idx = g_swmbx.mbx_fifo_idx[port];
		struct swmbx_fifo_data *fifo = &g_swmbx.fifo[fifo_idx];

		if ((g_swmbx.mbx_en & SWMBX_NOTIFY) &&
		    (fifo->notify_flag & SWMBX_FIFO_NOTIFY_STOP) &&
		    fifo->fifo_write &&
		    (g_swmbx.node[port][fifo_addr].enable & SWMBX_NOTIFY) &&
		    g_swmbx.node[port][fifo_addr].sem_notify) {
			k_sem_give(g_swmbx.node[port][fifo_addr].sem_notify);
		}

		fifo->notify_start = false;
		fifo->fifo_write = false;
		g_swmbx.mbx_fifo_execute[port] = false;
		g_swmbx.mbx_fifo_addr[port] = 0U;
		g_swmbx.mbx_fifo_idx[port] = 0U;
	}

	swmbx_lock_exit(key);
}

int swmbx_write(const struct device *dev, uint8_t fifo, uint8_t addr, uint8_t *val)
{
	uint8_t fifo_idx = 0U;

	ARG_UNUSED(dev);

	if (!val) {
		return -EINVAL;
	}

	unsigned int key = swmbx_lock_enter();

	if (fifo) {
		if (check_swmbx_fifo(addr, &fifo_idx)) {
			if (append_fifo_write(fifo_idx, *val)) {
				swmbx_lock_exit(key);
				return 1;
			}
		} else {
			swmbx_lock_exit(key);
			return 1;
		}
	} else {
		g_swmbx.regs[addr] = *val;
	}

	swmbx_lock_exit(key);
	return 0;
}

int swmbx_read(const struct device *dev, uint8_t fifo, uint8_t addr, uint8_t *val)
{
	uint8_t fifo_idx = 0U;

	ARG_UNUSED(dev);

	if (!val) {
		return -EINVAL;
	}

	unsigned int key = swmbx_lock_enter();

	if (fifo) {
		if (check_swmbx_fifo(addr, &fifo_idx)) {
			if (peak_fifo_read(fifo_idx, val)) {
				swmbx_lock_exit(key);
				return 1;
			}
		} else {
			swmbx_lock_exit(key);
			return 1;
		}
	} else {
		*val = g_swmbx.regs[addr];
	}

	swmbx_lock_exit(key);
	return 0;
}

int swmbx_enable_behavior(const struct device *dev, uint32_t item_flag, uint8_t enable)
{
	ARG_UNUSED(dev);

	if ((item_flag & FLAG_MASK) == 0U) {
		return -EINVAL;
	}

	unsigned int key = swmbx_lock_enter();

	if (enable) {
		g_swmbx.mbx_en |= (uint8_t)item_flag;
	} else {
		g_swmbx.mbx_en &= (uint8_t)(~item_flag);
	}

	swmbx_lock_exit(key);
	return 0;
}

int swmbx_apply_protect(const struct device *dev, uint8_t port,
			uint32_t *bitmap, uint8_t start_idx, uint8_t num)
{
	ARG_UNUSED(dev);

	if (!bitmap || port >= SWMBX_DEV_COUNT ||
	    (start_idx + num > SWMBX_PROTECT_BITMAP)) {
		return -EINVAL;
	}

	unsigned int key = swmbx_lock_enter();

	for (uint8_t i = start_idx; i < (start_idx + num); i++) {
		uint32_t bitmap_val = bitmap[i];
		uint8_t base = (uint8_t)(i << 5);

		for (uint8_t j = 0; j < 0x20; j++) {
			if (bitmap_val & 0x1U) {
				g_swmbx.node[port][base + j].enable |= SWMBX_PROTECT;
			} else {
				g_swmbx.node[port][base + j].enable &= (uint8_t)(~SWMBX_PROTECT);
			}
			bitmap_val >>= 1;
		}
	}

	swmbx_lock_exit(key);
	return 0;
}

int swmbx_update_protect(const struct device *dev, uint8_t port,
			 uint8_t addr, uint8_t enable)
{
	ARG_UNUSED(dev);

	if (port >= SWMBX_DEV_COUNT) {
		return -EINVAL;
	}

	unsigned int key = swmbx_lock_enter();

	if (enable) {
		g_swmbx.node[port][addr].enable |= SWMBX_PROTECT;
	} else {
		g_swmbx.node[port][addr].enable &= (uint8_t)(~SWMBX_PROTECT);
	}

	swmbx_lock_exit(key);
	return 0;
}

int swmbx_update_notify(const struct device *dev, uint8_t port,
			struct k_sem *sem, uint8_t addr, uint8_t enable)
{
	ARG_UNUSED(dev);

	if (port >= SWMBX_DEV_COUNT) {
		return -EINVAL;
	}

	unsigned int key = swmbx_lock_enter();

	if (enable) {
		if (!sem) {
			swmbx_lock_exit(key);
			return -EINVAL;
		}
		g_swmbx.node[port][addr].sem_notify = sem;
		g_swmbx.node[port][addr].enable |= SWMBX_NOTIFY;
	} else {
		g_swmbx.node[port][addr].sem_notify = NULL;
		g_swmbx.node[port][addr].enable &= (uint8_t)(~SWMBX_NOTIFY);
	}

	swmbx_lock_exit(key);
	return 0;
}

int swmbx_flush_fifo(const struct device *dev, uint8_t index)
{
	uint8_t fifo_idx = 0U;

	ARG_UNUSED(dev);

	unsigned int key = swmbx_lock_enter();

	if (!check_swmbx_fifo(index, &fifo_idx)) {
		swmbx_lock_exit(key);
		return -EINVAL;
	}

	g_swmbx.fifo[fifo_idx].head = 0U;
	g_swmbx.fifo[fifo_idx].tail = 0U;
	g_swmbx.fifo[fifo_idx].count = 0U;
	g_swmbx.fifo[fifo_idx].notify_start = false;
	g_swmbx.fifo[fifo_idx].fifo_write = false;
	if (g_swmbx.fifo[fifo_idx].buffer && g_swmbx.fifo[fifo_idx].max_msg_count) {
		memset(g_swmbx.fifo[fifo_idx].buffer, 0, g_swmbx.fifo[fifo_idx].max_msg_count);
	}

	swmbx_lock_exit(key);
	return 0;
}

int swmbx_update_fifo(const struct device *dev, struct k_sem *sem,
		      uint8_t idx, uint8_t addr, uint8_t depth,
		      uint8_t notify, uint8_t enable)
{
	ARG_UNUSED(dev);

	if (idx >= SWMBX_FIFO_COUNT) {
		return -EINVAL;
	}

	unsigned int key = swmbx_lock_enter();

	if (enable) {
		if (g_swmbx.fifo[idx].enable || depth == 0U || !sem) {
			swmbx_lock_exit(key);
			return -EINVAL;
		}

		g_swmbx.fifo[idx].buffer = k_calloc(depth, sizeof(uint8_t));
		if (!g_swmbx.fifo[idx].buffer) {
			swmbx_lock_exit(key);
			return -ENOMEM;
		}

		g_swmbx.fifo[idx].sem_fifo = sem;
		g_swmbx.fifo[idx].max_msg_count = depth;
		g_swmbx.fifo[idx].fifo_offset = addr;
		g_swmbx.fifo[idx].notify_flag = (uint8_t)(notify & FIFO_NOTIFY_MASK);
		g_swmbx.fifo[idx].head = 0U;
		g_swmbx.fifo[idx].tail = 0U;
		g_swmbx.fifo[idx].count = 0U;
		g_swmbx.fifo[idx].notify_start = false;
		g_swmbx.fifo[idx].fifo_write = false;
		g_swmbx.fifo[idx].enable = 1U;
	} else {
		if (g_swmbx.fifo[idx].buffer) {
			k_free(g_swmbx.fifo[idx].buffer);
		}
		memset(&g_swmbx.fifo[idx], 0, sizeof(g_swmbx.fifo[idx]));
	}

	swmbx_lock_exit(key);
	return 0;
}

int swmbx_soft_host_write_byte(uint8_t val)
{
	return swmbx_write(NULL, true, UfmWriteFIFO, &val);
}

int swmbx_soft_host_read_byte(uint8_t *val)
{
	return swmbx_read(NULL, true, UfmReadFIFO, val);
}

int swmbx_soft_reg_write(uint8_t addr, uint8_t val)
{
	return swmbx_write(NULL, false, addr, &val);
}

int swmbx_soft_reg_read(uint8_t addr, uint8_t *val)
{
	return swmbx_read(NULL, false, addr, val);
}

