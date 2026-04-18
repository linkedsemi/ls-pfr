#include <twpm/tpm.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(init);

// ms-tpm denotes exported functions with this macro. We want to avoid including
// ms-tpm headers due to conflict with Zephyr headers so we define this macro
// ourselves.
#define LIB_EXPORT

#include <_TPM_Init_fp.h>
#include <Manufacture_fp.h>

#include <assert.h>

void twpm_init() {
	int ret;

	twpm_init_unique();
	ret = twpm_init_nv();
	if (ret == 1) {
		// Call TPM_Manufacture only on the first run and only if NV init
		// was successful to avoid TPM re-manufacturing and application
		// crash in case NV is corrupted.
		int ret = TPM_Manufacture(true);
		if (ret == 0) {
			// FIXME: TPM_Manufacture is intended for simulation,
			// and it assumes running in simulated environment where
			// HW errors are not possible, so we may get a
			// false-positive result.
			LOG_INF("TPM manufacture OK");
		}
		else
			LOG_INF("TPM manufacturing failed");
	}

	_TPM_Init();
}

/*
 * Run TPM2_SelfTest(fullTest=Yes) once after Startup so g_toTest is cleared before
 * any host tpm_tis_spi probe. Host TPM2_SelfTest(No) then completes quickly.
 */
void twpm_prest_selftest(void)
{
	static const uint8_t tpm2_selftest_full[] = {
		0x80, 0x01, 0x00, 0x00, 0x00, 0x0b,
		0x00, 0x00, 0x01, 0x43, 0x01,
	};
	static uint8_t rsp_buf[2048];
	uint8_t *rsp_ptr = rsp_buf;
	unsigned int rsp_size = sizeof(rsp_buf);
	int64_t t0 = k_uptime_get();

	twpm_run_command((unsigned int)sizeof(tpm2_selftest_full),
			 (unsigned char *)tpm2_selftest_full, &rsp_size,
			 (unsigned char **)&rsp_ptr);

	int64_t dt = k_uptime_get() - t0;
	if (rsp_size < 10U) {
		LOG_WRN("Pre-probe SelfTest(full): short rsp len=%u dt=%lld ms", rsp_size,
			(long long)dt);
		return;
	}
	uint32_t rc = ((uint32_t)rsp_ptr[6] << 24) | ((uint32_t)rsp_ptr[7] << 16) |
		      ((uint32_t)rsp_ptr[8] << 8) | (uint32_t)rsp_ptr[9];
	if (rc != 0U) {
		LOG_WRN("Pre-probe SelfTest(full): rc=0x%08x dt=%lld ms", rc,
			(long long)dt);
	} else {
		LOG_INF("Pre-probe SelfTest(full) ok, dt=%lld ms", (long long)dt);
	}
}
