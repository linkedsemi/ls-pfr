#include <zephyr/logging/log.h>

#include "mctp.h"
#include "plat_mctp.h"

LOG_MODULE_REGISTER(mctp, CONFIG_LOG_DEFAULT_LEVEL);

void init_pfr_mctp(void)
{
	plat_mctp_init();
}
