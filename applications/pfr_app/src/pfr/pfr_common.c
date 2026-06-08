/*
 * Copyright (c) 2022 ASPEED Technology Inc.
 * Copyright (c) 2026 Linkedsemi Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */

#include "common/common.h"
#include "pfr_common.h"
#include "flash/flash_wrapper.h"
#if defined(CONFIG_INTEL_PFR)
#include "intel_pfr/intel_pfr_verification.h"
#include "intel_pfr/intel_pfr_recovery.h"
#include "intel_pfr/intel_pfr_key_cancellation.h"
#include "intel_pfr/intel_pfr_update.h"
#include "intel_pfr/intel_pfr_authentication.h"
#endif
#if defined(CONFIG_CERBERUS_PFR)
#include "cerberus_pfr/cerberus_pfr_verification.h"
#include "cerberus_pfr/cerberus_pfr_recovery.h"
#include "cerberus_pfr/cerberus_pfr_key_cancellation.h"
#include "cerberus_pfr/cerberus_pfr_update.h"
#include "cerberus_pfr/cerberus_pfr_authentication.h"
#endif

#include "recovery/recovery_image.h"
#include "pfr/pfr_recovery.h"
#include "pfr/pfr_verification.h"
#include "pfr_util.h"
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(pfr, CONFIG_LOG_DEFAULT_LEVEL);

/* PFR 运行时上下文：本文件内集中分配，经 g_pfr_manifest 对外暴露 */
static struct pfr_manifest g_pfr_manifest;

/* Active 区镜像校验入口 */
static struct active_image g_pfr_active_image;

/* Block0/Block1 签名校验与 manifest 读接口 */
static struct signature_verification g_pfr_verification;
static struct pfr_pubkey g_pfr_pubkey;
static struct pfr_signature_verification g_pfr_signature_verification;

/* Cerberus manifest 基类（PFM/PC 元数据访问） */
static struct manifest g_pfr_manifest_base;

/* Recovery 分区与 PFM 管理 */
static struct recovery_image g_pfr_recovery_base;
static struct pfm_manager g_pfr_recovery_pfm;

/* 固件更新镜像描述 */
static struct firmware_image g_pfr_update_base;
static struct pfr_firmware_image g_pfr_update_fw;

/* 密钥存储与 Key Cancellation */
static struct keystore g_pfr_keystore_base;
static struct key_cancellation_flag g_pfr_kc_flag;
static struct pfr_keystore g_pfr_keystore;

/* Intel PFR 认证链与哈希上下文 */
static struct pfr_authentication g_pfr_authentication;
static struct pfr_hash g_pfr_hash;

/*
 * @brief   获取 PFR 全局 manifest 上下文指针。
 * @return  指向本文件静态实例 g_pfr_manifest 的指针。
 */
struct pfr_manifest *get_pfr_manifest(void)
{
	return &g_pfr_manifest;
}


/*
 * @brief   一次性初始化 PFR 各静态子模块并串联 manifest。
 * @note    调用顺序：keystore → signature → update_fw → manifest →（Intel）authentication。
 */
void init_pfr_bases(void)
{
	/* 挂载spi flash操作引擎 */
	struct spi_engine_wrapper *spi_wrapper = getSpiEngineWrapper();
	g_pfr_manifest.flash = &spi_wrapper->spi;

	/* 清单基本功能初始化 */
	g_pfr_manifest.base = &g_pfr_manifest_base;
	init_manifest(&g_pfr_manifest_base);

	/* hash引擎fifo以及函数指针挂载到总清单里面 */
	g_pfr_manifest.hash = get_hash_engine_instance();
	g_pfr_manifest.pfr_hash = &g_pfr_hash;

	/* 签名校验相关的函数指针 */
	g_pfr_manifest.verification = &g_pfr_signature_verification;
	g_pfr_signature_verification.base = &g_pfr_verification;
	g_pfr_signature_verification.pubkey = &g_pfr_pubkey;
	init_signature_verification(&g_pfr_verification);

	/* 密钥存储与 Key Cancellation 相关的函数指针 */
	g_pfr_manifest.keystore = &g_pfr_keystore;
	g_pfr_keystore.base = &g_pfr_keystore_base;
	g_pfr_keystore.kc_flag = &g_pfr_kc_flag;
	g_pfr_kc_flag.verify_kc_flag = verify_csk_key_id;
	g_pfr_kc_flag.cancel_kc_flag = cancel_csk_key_id;

	/* 初始化认证相关的函数指针 */
	g_pfr_manifest.pfr_authentication = &g_pfr_authentication;
#if defined(CONFIG_INTEL_PFR)
	init_pfr_authentication(&g_pfr_authentication);
#endif

	/* 固件恢复功能相关的函数指针 */
	g_pfr_manifest.recovery_base = &g_pfr_recovery_base;
	g_pfr_manifest.recovery_pfm = &g_pfr_recovery_pfm;
	init_recovery_manifest(&g_pfr_recovery_base);

	/* 固件更新相关的函数指针 */
	g_pfr_manifest.update_fw = &g_pfr_update_fw;
	g_pfr_update_fw.base = &g_pfr_update_base;
	g_pfr_update_base.verify = firmware_image_verify;

	/* 固件活跃区镜像校验入口 */
	g_pfr_manifest.active_image_base = &g_pfr_active_image;
	g_pfr_active_image.verify = pfr_active_verify;

}
