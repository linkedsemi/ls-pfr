/*
 * Optional TPM application tests (bypass table, hardware smoke).
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "tpm_app_test.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/printk.h>
#include <zephyr/arch/common/sys_io.h>

#include <reg_spid.h>
#include <soc.h>
#include <spid_linkedsemi.h>

#include "platform.h"
#include <twpm/platform.h>

LOG_MODULE_REGISTER(tpm_app_test, LOG_LEVEL_DBG);

#define SPIS_BASE         DT_REG_ADDR(DT_ALIAS(twpm))
#define REG_ADDR(offset)  (SPIS_BASE + (offset))
#define TPM_READ_FIFO_BASE (SPIS_BASE + 0x1CF0)

int tpm_app_hardware_smoke_test(const struct device *tpm)
{
	init_spid_registers(tpm, INTF_FIFO_MODE);
	int ret = spid_linkedsemi_cold_reset(tpm);

	if (ret != 0) {
		DEV_ERR(tpm, "Cold reset failed: %d", ret);
		return ret;
	}

	uint32_t tpm_cfg_num = sys_read32(SPIS_BASE + SPID_TPM_CFG);
	DEV_INF(tpm, "tpm_cfg_num: 0x%08x", tpm_cfg_num);

	uint32_t DID_VID = sys_read32(SPIS_BASE + SPID_TPM_DID_VID);
	DEV_INF(tpm, "DID_VID: 0x%08x", DID_VID);

	uint32_t TPM_RID = sys_read32(SPIS_BASE + SPID_TPM_RID);
	DEV_INF(tpm, "TPM_RID: 0x%08x", TPM_RID);

	sys_write32(0x12345678, SPIS_BASE + SPID_TPM_ACCESS_0);
	uint32_t ACCESS_0 = sys_read32(SPIS_BASE + SPID_TPM_ACCESS_0);
	DEV_INF(tpm, "SPID_TPM_ACCESS_0: 0x%08x", ACCESS_0);

	sys_write32(0xAB, SPIS_BASE + SPID_TPM_ACCESS_1);
	uint32_t ACCESS_1 = sys_read32(SPIS_BASE + SPID_TPM_ACCESS_1);
	DEV_INF(tpm, "SPID_TPM_ACCESS_1: 0x%08x", ACCESS_1);
	return 0;
}

#if ENABLE_TWPM_BYPASS_TEST

#include "twpm_bypass_cases.h"

#include <twpm/test.h>
#include <twpm/tpm.h>

extern struct k_sem tpm_cmd_sem;

#define BYPASS_SHA256_DIGEST_SIZE 32U
#define BYPASS_TPM_ST_NO_SESSIONS 0x8001U

static const uint8_t cmd_tpm_startup[] = {0x80, 0x01, 0x00, 0x00, 0x00, 0x0c, 0x00, 0x00, 0x01, 0x44,
					  0x00, 0x00};

static uint8_t *bypass_execute_command(uint8_t *request, size_t size, bool dump, uint32_t *out_resp_size)
{
	static uint8_t resp_buffer[512];
	uint8_t *resp = resp_buffer;
	uint32_t resp_size = sizeof(resp_buffer);

	twpm_run_command((unsigned int)size, request, &resp_size, &resp);
	if (out_resp_size != NULL) {
		*out_resp_size = resp_size;
	}

	if (dump) {
		LOG_INF("TPM command result: %s", tpmdbg_decode_rc(&resp[6]));
	}

	return resp;
}

static void bypass_tpm_hash(const uint8_t *buffer, uint8_t size)
{
	uint16_t tag = sys_cpu_to_be16(BYPASS_TPM_ST_NO_SESSIONS);
	uint32_t total_size_cpu = (uint32_t)size + 12U + 6U;
	uint32_t total_size = sys_cpu_to_be32(total_size_cpu);
	uint32_t command = sys_cpu_to_be32(0x0000017d); /* TPM2_CC_Hash */

	uint8_t *request = k_malloc(total_size_cpu);

	if (request == NULL) {
		LOG_ERR("HASH: k_malloc failed");
		return;
	}

	memcpy(&request[0], &tag, sizeof(tag));
	memcpy(&request[2], &total_size, sizeof(total_size));
	memcpy(&request[6], &command, sizeof(command));

	*(uint16_t *)&request[10] = sys_cpu_to_be16(size);
	memcpy(&request[12], buffer, size);
	request[12 + size + 0] = 0x00;
	request[12 + size + 1] = 0x0b; /* sha256 */
	request[12 + size + 2] = 0x40;
	request[12 + size + 3] = 0x00;
	request[12 + size + 4] = 0x00;
	request[12 + size + 5] = 0x01;

	uint32_t resp_size;
	uint8_t *resp = bypass_execute_command(request, total_size_cpu, false, &resp_size);

	k_free(request);

	if (resp_size < 10U) {
		LOG_ERR("TPM response too short");
		return;
	}

	if (sys_get_be32(&resp[6]) == 0U) {
		uint32_t real_resp_size = sys_get_be32(&resp[2]);

		if (real_resp_size - 12U < BYPASS_SHA256_DIGEST_SIZE) {
			LOG_ERR("TPM response too short");
			return;
		}
		uint16_t hash_size = sys_get_be16(&resp[10]);

		if (hash_size != BYPASS_SHA256_DIGEST_SIZE) {
			LOG_ERR("HASH: invalid response size %u", real_resp_size);
			LOG_HEXDUMP_ERR(resp, resp_size, "Response:");
		} else {
			char buf[BYPASS_SHA256_DIGEST_SIZE * 2U + 1U];

			for (int i = 0; i < (int)BYPASS_SHA256_DIGEST_SIZE; i++) {
				uint8_t b = resp[12 + i];

				snprintf(&buf[i * 2], 3, "%02x", b);
			}
			buf[sizeof(buf) - 1U] = '\0';
			LOG_INF("HASH: %s", buf);
		}
	} else {
		LOG_ERR("HASH failed: %s", tpmdbg_decode_rc(resp));
	}
}

static void twpm_selftest(void)
{
	bypass_execute_command((uint8_t *)cmd_tpm_startup, sizeof(cmd_tpm_startup), true, NULL);
	bypass_tpm_hash((const uint8_t *)"test12345678901234567890987654321\n", 34);
}

static K_SEM_DEFINE(twpm_bypass_done_sem, 0, 1);
static int twpm_bypass_result;

static uint8_t tpm_cmd_full_buf[2048];
static uint32_t tpm_bytes_received;
static uint32_t tpm_total_expected;
static uint8_t tpm_worker_cmd_buf[2048];

void tpm_write_fifo_safe(uint32_t addr, const uint8_t *src, uint32_t len)
{
	for (uint32_t i = 0; i < len; i += 4) {
		uint32_t word = 0;

		memcpy(&word, src + i, (len - i) >= 4 ? 4 : (len - i));
		sys_write32(word, addr + i);
	}
}

static void tpm_app_bypass_fifo_thread_fn(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	while (1) {
		if (k_sem_take(&tpm_cmd_sem, K_FOREVER) == 0) {
			static uint8_t rsp_buf[2048];
			uint32_t rsp_len = sizeof(rsp_buf);
			uint8_t *p_rsp = rsp_buf;
			unsigned int key = irq_lock();
			uint32_t requestSize = tpm_total_expected;
			uint32_t bytes_received_snapshot = tpm_bytes_received;
			uint16_t tag = ((uint16_t)tpm_cmd_full_buf[0] << 8) | tpm_cmd_full_buf[1];
			uint32_t size_field = ((uint32_t)tpm_cmd_full_buf[2] << 24) |
					      ((uint32_t)tpm_cmd_full_buf[3] << 16) |
					      ((uint32_t)tpm_cmd_full_buf[4] << 8) |
					      ((uint32_t)tpm_cmd_full_buf[5]);
			bool snapshot_ok = true;

			if (requestSize < 10 || requestSize > sizeof(tpm_worker_cmd_buf) ||
			    bytes_received_snapshot < 6 || bytes_received_snapshot < requestSize ||
			    !((tag == 0x8001u) || (tag == 0x8002u)) || size_field != requestSize) {
				snapshot_ok = false;
			}
			if (snapshot_ok) {
				memcpy(tpm_worker_cmd_buf, tpm_cmd_full_buf, requestSize);
			}
			tpm_bytes_received = 0;
			tpm_total_expected = 0;
			irq_unlock(key);

			if (!snapshot_ok) {
				LOG_ERR("tpm_worker: bad snapshot requestSize=%u tracked=%u tag=0x%04x header_size=%u",
					requestSize, bytes_received_snapshot, tag, size_field);
				continue;
			}

			twpm_run_command(requestSize, tpm_worker_cmd_buf, &rsp_len, &p_rsp);

			if (p_rsp == NULL || rsp_len < 10 || rsp_len > sizeof(rsp_buf)) {
				LOG_ERR("tpm_worker: invalid response ptr/len rsp_len=%u p_rsp=%p", rsp_len,
					(void *)p_rsp);
				tpm_bytes_received = 0;
				tpm_total_expected = 0;
				continue;
			}

			tpm_write_fifo_safe((uint32_t)TPM_READ_FIFO_BASE, p_rsp, rsp_len);
			uint32_t sts_val = (1 << 4) | (rsp_len << 8);

			sys_write32(sts_val, REG_ADDR(SPID_TPM_STS));
		}
	}
}

K_THREAD_DEFINE(tpm_worker, 16384, tpm_app_bypass_fifo_thread_fn, NULL, NULL, NULL, 7, 0, 0);

static uint32_t be32_load(const uint8_t *buf)
{
	return ((uint32_t)buf[0] << 24) | ((uint32_t)buf[1] << 16) | ((uint32_t)buf[2] << 8) |
	       (uint32_t)buf[3];
}

static int run_one_bypass_case(const char *name, const uint8_t *req, uint32_t req_len,
				 uint32_t expected_cc, const uint32_t *allowed_rc, uint32_t allowed_rc_count)
{
	static uint8_t rsp_buf[2048];
	uint8_t *rsp_ptr = rsp_buf;
	uint32_t rsp_len = sizeof(rsp_buf);

	if (req_len < 10) {
		LOG_ERR("[%s] request too short: %u", name, req_len);
		return -EINVAL;
	}
	if (be32_load(&req[6]) != expected_cc) {
		LOG_ERR("[%s] unexpected CC in request: 0x%08x", name, be32_load(&req[6]));
		return -EINVAL;
	}

	twpm_run_command(req_len, (unsigned char *)req, &rsp_len, (unsigned char **)&rsp_ptr);

	if (rsp_len < 10) {
		LOG_ERR("[%s] response too short: %u", name, rsp_len);
		return -EIO;
	}

	uint32_t rc = be32_load(&rsp_ptr[6]);

	LOG_INF("[%s] rsp_len=%u rc=0x%08x", name, rsp_len, rc);
	LOG_HEXDUMP_DBG(rsp_ptr, rsp_len, "Bypass response");

	bool rc_ok = false;

	for (uint32_t i = 0; i < allowed_rc_count; i++) {
		if (rc == allowed_rc[i]) {
			rc_ok = true;
			break;
		}
	}
	if (!rc_ok) {
		LOG_ERR("[%s] unexpected RC: 0x%08x", name, rc);
		return -EIO;
	}
	return 0;
}

static int run_twpm_bypass_tests(void)
{
	int ret = 0;

	for (uint32_t i = 0; i < twpm_bypass_case_count; i++) {
		const struct twpm_bypass_case *c = twpm_bypass_cases[i];

		ret = run_one_bypass_case(c->name, c->request, c->request_len, c->command_code,
					  c->allowed_rc, c->allowed_rc_count);
		if (ret != 0) {
			return ret;
		}
	}

	LOG_INF("TwPM bypass tests passed");
	return 0;
}

static void twpm_bypass_thread_entry(void *p1, void *p2, void *p3)
{
	ARG_UNUSED(p1);
	ARG_UNUSED(p2);
	ARG_UNUSED(p3);

	twpm_bypass_result = run_twpm_bypass_tests();
	k_sem_give(&twpm_bypass_done_sem);
}

int tpm_app_bypass_run_after_init(struct k_thread *worker, void *worker_stack, size_t stack_size,
				  k_tid_t *out_tid)
{
	twpm_selftest();
	twpm_bypass_result = 0;

	k_tid_t tid = k_thread_create(worker, worker_stack, stack_size, twpm_bypass_thread_entry, NULL,
				      NULL, NULL, 5, 0, K_NO_WAIT);

	if (out_tid != NULL) {
		*out_tid = tid;
	}
	if (tid == NULL) {
		return -ENOMEM;
	}
	if (k_sem_take(&twpm_bypass_done_sem, K_FOREVER) != 0) {
		return -EIO;
	}
	return twpm_bypass_result;
}

void tpm_app_bypass_forever_wait(void)
{
	while (1) {
		k_sleep(K_FOREVER);
	}
}

#endif /* ENABLE_TWPM_BYPASS_TEST */
