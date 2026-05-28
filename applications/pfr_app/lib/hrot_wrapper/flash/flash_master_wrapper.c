/*
 * Copyright (c) 2022 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */

#include "flash/flash_master.h"
#include <flash/flash_linkedsemi.h>
#include <flash/flash_wrapper.h>

/**
 * Get a set of capabilities supported by the SPI master.
 *
 * @param spi The SPI master to query.
 *
 * @return A capabilities bitmask for the SPI master.
 */
uint32_t flash_master_capabilities(const struct flash_master *spi)
{
	return FLASH_CAP_DUAL_1_2_2 | FLASH_CAP_DUAL_1_1_2 | FLASH_CAP_QUAD_4_4_4 |
	       FLASH_CAP_QUAD_1_4_4 | FLASH_CAP_QUAD_1_1_4 | FLASH_CAP_3BYTE_ADDR | FLASH_CAP_4BYTE_ADDR;
}

/* 这里有疑惑，后续需要重新实现 */
int SPI_Command_Xfer_Temp(struct flash_master *spi, struct pflash_xfer *xfer)
{
	return 0;
}

int flash_master_wrapper_init(struct flash_master_wrapper *spi)
{
	spi->base.capabilities = flash_master_capabilities;
	spi->base.xfer = (int (*)(const struct flash_master *spi, const struct flash_xfer *)) SPI_Command_Xfer_Temp;
	// spi->base.xfer = (int (*)(const struct spi_flash *flash, const struct flash_xfer *))SPI_Command_Xfer;

	return 0;
}
