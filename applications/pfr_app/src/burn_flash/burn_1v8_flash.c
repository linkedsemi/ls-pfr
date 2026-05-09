#include <errno.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/drivers/spi_nor.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#include <spi_filter.h>

#include "burn_1v8_flash.h"

LOG_MODULE_REGISTER(burn_1v8_flash, CONFIG_LOG_DEFAULT_LEVEL);

/*
 * 编译期拷贝配置：
 * - 选择源/目标 SPIF 控制器；
 * - 选择源地址、目标地址、总拷贝大小；
 * - 选择分块大小与回读校验失败时的重试次数。
 */
#ifndef BURN_1V8_COPY_SRC_SPIF_IDX
#define BURN_1V8_COPY_SRC_SPIF_IDX      1U
#endif

#ifndef BURN_1V8_COPY_DST_SPIF_IDX
#define BURN_1V8_COPY_DST_SPIF_IDX      2U
#endif

#ifndef BURN_1V8_COPY_SRC_ADDR
#define BURN_1V8_COPY_SRC_ADDR          0x80000U
#endif

#ifndef BURN_1V8_COPY_DST_ADDR
#define BURN_1V8_COPY_DST_ADDR          0x00000000U
#endif

#ifndef BURN_1V8_COPY_SIZE
#define BURN_1V8_COPY_SIZE              (1024 * 128)
#endif

#ifndef BURN_1V8_COPY_CHUNK_SIZE
#define BURN_1V8_COPY_CHUNK_SIZE        0x00001000U
#endif

#ifndef BURN_1V8_COPY_MAX_RETRY
#define BURN_1V8_COPY_MAX_RETRY         5U
#endif

BUILD_ASSERT(BURN_1V8_COPY_CHUNK_SIZE > 0U, "BURN_1V8_COPY_CHUNK_SIZE must be > 0");
BUILD_ASSERT((BURN_1V8_COPY_SIZE % BURN_1V8_COPY_CHUNK_SIZE) == 0U,
	     "BURN_1V8_COPY_SIZE must align to BURN_1V8_COPY_CHUNK_SIZE");
BUILD_ASSERT((BURN_1V8_COPY_SRC_ADDR % BURN_1V8_COPY_CHUNK_SIZE) == 0U,
	     "BURN_1V8_COPY_SRC_ADDR must align to BURN_1V8_COPY_CHUNK_SIZE");
BUILD_ASSERT((BURN_1V8_COPY_DST_ADDR % BURN_1V8_COPY_CHUNK_SIZE) == 0U,
	     "BURN_1V8_COPY_DST_ADDR must align to BURN_1V8_COPY_CHUNK_SIZE");

/* 使用静态缓冲区，避免大块拷贝时占用过多栈空间。 */
static uint8_t src_buf[BURN_1V8_COPY_CHUNK_SIZE];
static uint8_t dst_buf[BURN_1V8_COPY_CHUNK_SIZE];

/* 将逻辑 SPIF 编号映射到设备树节点。 */
static const struct device *get_spif_dev(uint8_t spif_idx)
{
	switch (spif_idx) {
	case 1U:
		return DEVICE_DT_GET(DT_NODELABEL(spif1));
	case 2U:
		return DEVICE_DT_GET(DT_NODELABEL(spif2));
	case 3U:
		return DEVICE_DT_GET(DT_NODELABEL(spif3));
	case 4U:
		return DEVICE_DT_GET(DT_NODELABEL(spif4));
	default:
		return NULL;
	}
}

/*
 * 将 SPIF 编号映射到实际 SPI NOR 设备。
 * 当前板级一一对应关系：
 * - spif1 -> flash3_0
 * - spif2 -> flash3_1
 * - spif3 -> flash4_0
 * - spif4 -> flash4_1
 */
static const struct device *get_flash_dev(uint8_t spif_idx)
{
	switch (spif_idx) {
	case 1U:
		return DEVICE_DT_GET(DT_NODELABEL(flash3_0));
	case 2U:
		return DEVICE_DT_GET(DT_NODELABEL(flash3_1));
	case 3U:
		return DEVICE_DT_GET(DT_NODELABEL(flash4_0));
	case 4U:
		return DEVICE_DT_GET(DT_NODELABEL(flash4_1));
	default:
		return NULL;
	}
}

/*
 * SPIF 共享 SPI master 时，每次访问前强制切 master 并检查 pinctrl，
 * 确保读写落在期望路径上。
 */
static int spif_switch_master_force_checked(const struct device *spif_dev, uint8_t spif_idx)
{
	int ret;

	ret = spif_switch_to_master_force(spif_dev);
	if (ret != 0) {
		LOG_ERR("spif%u force switch to master failed: %d", spif_idx, ret);
		return ret;
	}

	if (!spif_pinctrl_master_mode_check(spif_dev)) {
		LOG_ERR("spif%u is not in master mode", spif_idx);
		return -EIO;
	}

	return 0;
}

/*
 * 按块执行拷贝流程：
 * 1) 从源 flash 读取一个 chunk；
 * 2) 先回读目标 flash 对应 chunk，并与源数据比较；
 * 3) 若已一致则跳过该 chunk，不执行擦除和写入；
 * 4) 若不一致，执行擦除+写入，再回读校验，失败则重试。
 */
static int flash_copy_region(const struct device *src_spif, uint8_t src_spif_idx,
			     const struct device *dst_spif, uint8_t dst_spif_idx,
			     const struct device *src_flash, const struct device *dst_flash,
			     uint32_t src_base, uint32_t dst_base, uint32_t total_size,
			     uint32_t chunk_size, uint32_t max_retry)
{
	int ret;

	for (uint32_t copied = 0; copied < total_size; copied += chunk_size) {
		uint32_t src_addr = src_base + copied;
		uint32_t dst_addr = dst_base + copied;
		uint32_t retry = 0U;
		bool verified = false;

		while (retry < max_retry) {
			ret = spif_switch_master_force_checked(src_spif, src_spif_idx);
			if (ret != 0) {
				return ret;
			}

			ret = flash_read(src_flash, src_addr, src_buf, chunk_size);
			if (ret != 0) {
				LOG_ERR("Read src failed: addr=0x%08x ret=%d", src_addr, ret);
				return ret;
			}

			ret = spif_switch_master_force_checked(dst_spif, dst_spif_idx);
			if (ret != 0) {
				return ret;
			}

			ret = flash_read(dst_flash, dst_addr, dst_buf, chunk_size);
			if (ret != 0) {
				LOG_ERR("Read dst before write failed: addr=0x%08x ret=%d", dst_addr, ret);
				return ret;
			}

			if (memcmp(src_buf, dst_buf, chunk_size) == 0) {
				verified = true;
				break;
			}

			ret = flash_erase(dst_flash, dst_addr, chunk_size);
			if (ret != 0) {
				LOG_ERR("Erase dst failed: addr=0x%08x ret=%d", dst_addr, ret);
				return ret;
			}

			ret = flash_write(dst_flash, dst_addr, src_buf, chunk_size);
			if (ret != 0) {
				LOG_ERR("Write dst failed: addr=0x%08x ret=%d", dst_addr, ret);
				return ret;
			}

			ret = flash_read(dst_flash, dst_addr, dst_buf, chunk_size);
			if (ret != 0) {
				LOG_ERR("Readback dst failed: addr=0x%08x ret=%d", dst_addr, ret);
				return ret;
			}

			if (memcmp(src_buf, dst_buf, chunk_size) == 0) {
				verified = true;
				break;
			}

			retry++;
			LOG_WRN("Verify mismatch at dst=0x%08x, retry=%u/%u", dst_addr, retry, max_retry);
		}

		if (!verified) {
			LOG_ERR("Verify failed permanently at dst=0x%08x", dst_addr);
			return -EIO;
		}
	}

	return 0;
}

static int validate_region_copy(uint32_t src_addr, uint32_t dst_addr, uint32_t size,
				uint32_t chunk_size)
{
	if (chunk_size != BURN_1V8_COPY_CHUNK_SIZE) {
		return -EINVAL;
	}
	if (size == 0U || (size % chunk_size) != 0U) {
		return -EINVAL;
	}
	if ((src_addr % chunk_size) != 0U || (dst_addr % chunk_size) != 0U) {
		return -EINVAL;
	}
	return 0;
}

int burn_1v8_flash_region_copy(uint8_t src_spif_idx, uint32_t src_addr,
			       uint8_t dst_spif_idx, uint32_t dst_addr, uint32_t size)
{
	int ret;

	if (validate_region_copy(src_addr, dst_addr, size, BURN_1V8_COPY_CHUNK_SIZE) != 0) {
		LOG_ERR("region copy invalid: src=0x%08x dst=0x%08x size=0x%08x chunk=0x%08x",
			src_addr, dst_addr, size, BURN_1V8_COPY_CHUNK_SIZE);
		return -EINVAL;
	}

	const struct device *src_spif = get_spif_dev(src_spif_idx);
	const struct device *dst_spif = get_spif_dev(dst_spif_idx);
	const struct device *src_flash = get_flash_dev(src_spif_idx);
	const struct device *dst_flash = get_flash_dev(dst_spif_idx);

	if ((src_spif == NULL) || (dst_spif == NULL) || (src_flash == NULL) || (dst_flash == NULL)) {
		LOG_ERR("Invalid SPIF/flash mapping: src_spif=%u dst_spif=%u", src_spif_idx,
			dst_spif_idx);
		return -EINVAL;
	}

	if (!device_is_ready(src_spif) || !device_is_ready(dst_spif) ||
	    !device_is_ready(src_flash) || !device_is_ready(dst_flash)) {
		LOG_ERR("One or more devices are not ready");
		return -ENODEV;
	}

	ret = spif_switch_master_force_checked(src_spif, src_spif_idx);
	if (ret != 0) {
		return ret;
	}

	ret = spi_nor_re_init(src_flash);
	if (ret != 0) {
		LOG_ERR("spi_nor_re_init src failed: %d", ret);
		return ret;
	}

	ret = spif_switch_master_force_checked(dst_spif, dst_spif_idx);
	if (ret != 0) {
		return ret;
	}

	ret = spi_nor_re_init(dst_flash);
	if (ret != 0) {
		LOG_ERR("spi_nor_re_init dst failed: %d", ret);
		return ret;
	}

	ret = flash_copy_region(src_spif, src_spif_idx, dst_spif, dst_spif_idx, src_flash, dst_flash,
				src_addr, dst_addr, size, BURN_1V8_COPY_CHUNK_SIZE,
				BURN_1V8_COPY_MAX_RETRY);
	if (ret != 0) {
		LOG_ERR("region copy failed: %d", ret);
		return ret;
	}

	LOG_INF("region copy done: spif%u[0x%08x] -> spif%u[0x%08x], size=0x%08x", src_spif_idx,
		src_addr, dst_spif_idx, dst_addr, size);
	return 0;
}

int burn_1v8_flash_region_read(uint8_t spif_idx, uint32_t addr, void *buf, size_t len)
{
	int ret;

	if ((buf == NULL) || (len == 0U)) {
		return -EINVAL;
	}

	const struct device *spif = get_spif_dev(spif_idx);
	const struct device *flash = get_flash_dev(spif_idx);

	if ((spif == NULL) || (flash == NULL)) {
		return -EINVAL;
	}

	if (!device_is_ready(spif) || !device_is_ready(flash)) {
		return -ENODEV;
	}

	ret = spif_switch_master_force_checked(spif, spif_idx);
	if (ret != 0) {
		return ret;
	}

	ret = spi_nor_re_init(flash);
	if (ret != 0) {
		LOG_ERR("spi_nor_re_init read side failed: %d", ret);
		return ret;
	}

	ret = flash_read(flash, addr, buf, len);
	if (ret != 0) {
		LOG_ERR("flash_read failed: addr=0x%08x len=%zu ret=%d", addr, len, ret);
		return ret;
	}

	return 0;
}

int burn_1v8_flash_copy_run(void)
{
	return burn_1v8_flash_region_copy(BURN_1V8_COPY_SRC_SPIF_IDX, BURN_1V8_COPY_SRC_ADDR,
					  BURN_1V8_COPY_DST_SPIF_IDX, BURN_1V8_COPY_DST_ADDR,
					  BURN_1V8_COPY_SIZE);
}
