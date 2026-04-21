#pragma once

#include <stdint.h>
#include <zephyr/kernel.h>

enum {
	DEBUG_LOG_SEVERITY_INFO = 0,
	DEBUG_LOG_SEVERITY_WARNING = 1,
	DEBUG_LOG_SEVERITY_ERROR = 2,
};

enum {
	DEBUG_LOG_COMPONENT_CMD_INTERFACE = 0,
	DEBUG_LOG_COMPONENT_MCTP = 1,
};

static inline void debug_log_create_entry(uint8_t severity, uint8_t component, uint16_t msg_id,
					  uint32_t arg1, uint32_t arg2)
{
	ARG_UNUSED(severity);
	ARG_UNUSED(component);
	ARG_UNUSED(msg_id);
	ARG_UNUSED(arg1);
	ARG_UNUSED(arg2);
}
