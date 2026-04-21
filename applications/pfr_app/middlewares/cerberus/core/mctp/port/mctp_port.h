#pragma once

#include "mctp/mctp.h"

int mctp_protocol_stack_init(mctp *mctp_inst, uint8_t bus, uint8_t eid);
