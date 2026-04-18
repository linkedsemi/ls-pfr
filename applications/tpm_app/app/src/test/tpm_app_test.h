/*
 * Optional TwPM test / bypass harness (decoupled from main.c).
 *
 * Built only when CMake option TPM_APP_BUILD_TEST is ON (default OFF).
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#pragma once

#include <stddef.h>
#include <zephyr/device.h>
#include <zephyr/kernel.h>

#ifndef ENABLE_TWPM_BYPASS_TEST
#define ENABLE_TWPM_BYPASS_TEST 0
#endif

/**
 * SPID register smoke read/write (manual bring-up aid).
 * Safe to call when hardware is not yet handed to the host SPI path.
 */
int tpm_app_hardware_smoke_test(const struct device *tpm);

#if ENABLE_TWPM_BYPASS_TEST
struct k_thread;

/**
 * Run quick TPM2 Startup + Hash check, then execute twpm_bypass_cases on a dedicated thread.
 * Expects twpm_init() (and normal bringup if applicable) already done by the app.
 *
 * @param worker        Application-provided worker thread object (e.g. tpm_thread).
 * @param worker_stack  Stack from K_THREAD_STACK_DEFINE.
 * @param stack_size    K_THREAD_STACK_SIZEOF(stack).
 * @param out_tid       Receives k_thread_create() result (may be NULL on failure).
 * @return 0 on success, -ENOMEM / -EIO on failure.
 */
int tpm_app_bypass_run_after_init(struct k_thread *worker, void *worker_stack, size_t stack_size,
				  k_tid_t *out_tid);

/** Bypass-only build: park main after SPID callback registration. */
void tpm_app_bypass_forever_wait(void) __attribute__((noreturn));
#endif
