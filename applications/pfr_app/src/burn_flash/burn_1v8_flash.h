#ifndef PFR_APP_BURN_1V8_FLASH_H_
#define PFR_APP_BURN_1V8_FLASH_H_

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * 执行一次按宏配置的拷贝任务：
 * 源 SPIF flash -> 目标 SPIF flash。
 * 成功返回 0，失败返回负 errno。
 */
int burn_1v8_flash_copy_run(void);

/*
 * 指定 SPIF 与地址范围的拷贝（与 burn_1v8_flash.c 中编译期 chunk 对齐规则一致）。
 *
 * spif_idx：1~4，对应设备树 spif1~spif4。
 * src_addr/dst_addr/size 必须均为 BURN_1V8_COPY_CHUNK_SIZE（默认 4096）的整数倍。
 *
 * 成功返回 0，失败返回负 errno。
 */
int burn_1v8_flash_region_copy(uint8_t src_spif_idx, uint32_t src_addr,
			       uint8_t dst_spif_idx, uint32_t dst_addr, uint32_t size);

/*
 * 在对应 SPIF 强制 master 后，从绑定 NOR 读取数据到 buf。
 * spif_idx：1~4。
 * 成功返回 0，失败返回负 errno。
 */
int burn_1v8_flash_region_read(uint8_t spif_idx, uint32_t addr, void *buf, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* PFR_APP_BURN_1V8_FLASH_H_ */
