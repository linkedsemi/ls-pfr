/*
 * Copyright (c) 2022 ASPEED Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

/* 当前仅保留 get_hash_engine_instance 所需；其余由 COMMON_FULL_IMPLEMENTED 控制 */
#include <crypto/hash.h>

#if defined(COMMON_FULL_IMPLEMENTED) && (COMMON_FULL_IMPLEMENTED)

/* Cerberus Includes（待后续启用时保留）*/
#include <crypto/signature_verification.h>
#include <crypto/aes.h>
#include <asn1/base64.h>
#include <crypto/ecc.h>
#include <crypto/rng.h>
#include <crypto/rsa.h>
#include <asn1/x509.h>
#include <crypto/rsa_wrapper.h>
#include <flash/flash.h>
#include <flash/flash_master.h>
#include <flash/spi_flash.h>
#include <flash/flash_wrapper.h>
#include <keystore/keystore.h>
#include <manifest/manifest.h>
#include <manifest/pfm/pfm_flash.h>
#include <manifest/pfm/pfm_manager_flash.h>

#define hashStorageLength 256
#define MAX_BIOS_BOOT_TIME 300

#endif /* COMMON_FULL_IMPLEMENTED */

/* 前向声明（COMMON_FULL_IMPLEMENTED=0 时避免包含上述头文件）*/
struct flash;
struct flash_master;
struct host_state_manager;
struct manifest_flash;
struct pfm_flash;
struct signature_verification;
struct spi_flash;
struct rsa_engine_wrapper;
struct spi_engine_wrapper;
struct spi_engine_state_wrapper;
struct flash_master_wrapper;

struct hash_engine *get_hash_engine_instance(void);
struct flash *getFlashDeviceInstance(void);
struct flash_master *getFlashMasterInstance(void);
struct host_state_manager *getHostStateManagerInstance(void);
struct pfm_flash *getPfmFlashInstance(void);
struct signature_verification *getSignatureVerificationInstance(void);
struct spi_flash *getSpiFlashInstance(void);
struct rsa_engine_wrapper *getRsaEngineInstance(void);
struct spi_engine_wrapper *getSpiEngineWrapper(void);
struct spi_engine_state_wrapper *getSpiEngineStateWrapper(void);
uint8_t *getNewHashStorage(void);
struct flash_master_wrapper *getFlashEngineWrapper(void);
struct manifest_flash *getManifestFlashInstance(void);
