#pragma once

#include <stdint.h>
#include <zephyr/toolchain/common.h>

#define MCTP_I3C_REGISTRATION_EID 0x1D
#define CMD_CHANNEL_I3C_BASE 0x80

static inline int mctp_i3c_detach_slave_dev(uint8_t bus, uint8_t addr)
{
	ARG_UNUSED(bus);
	ARG_UNUSED(addr);
	return 0;
}

static inline void mctp_i3c_target_mctp_stop(void)
{
}

static inline void mctp_i3c_target_intf_init(void)
{
}

static inline int mctp_i3c_attach_target_dev(uint8_t bus, uint8_t pid)
{
	ARG_UNUSED(bus);
	ARG_UNUSED(pid);
	return 0;
}

static inline void mctp_i3c_configure_cpu_i3c_devs(void)
{
}
