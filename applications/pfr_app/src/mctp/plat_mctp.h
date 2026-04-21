#pragma once

#include "mctp.h"

#if defined(CONFIG_BOARD_LSQSH_EVB)
#define I2C_BUS_BMC 0x05
#else
#define I2C_BUS_BMC 0x00
#endif

#if defined(CONFIG_BOARD_LSQSH_EVB)
#define I2C_BUS_PCH 0x06
#else
#define I2C_BUS_PCH 0x02
#endif

typedef struct {
	mctp *mctp_inst;
	mctp_medium_conf conf;
} mctp_smbus_port;

void plat_mctp_init(void);
mctp *find_mctp_by_smbus(uint8_t bus);
