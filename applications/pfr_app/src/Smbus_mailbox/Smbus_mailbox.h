/*
 * Copyright (c) 2022 ASPEED Technology Inc.
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "include/SmbusMailBoxCom.h"
#include "LinkedsemiStateMachine/common_smc.h"
#if defined(CONFIG_PFR_MCTP)
#include "mctp/plat_mctp.h"
#include "mctp/mctp_i3c.h"
#endif
#pragma pack(1)

typedef enum _SMBUS_MAILBOX_RF_ADDRESS_READONLY {
	CpldIdentifier              = 0x00,  /* CPLD 标识 */
	CpldReleaseVersion          = 0x01,  /* CPLD 发布版本 */
	CpldRotSvn                  = 0x02,  /* RoT SVN */
	PlatformState               = 0x03,  /* 平台状态 */
	RecoveryCount               = 0x04,  /* 恢复计数 */
	LastRecoveryReason          = 0x05,  /* 最近一次恢复原因 */
	PanicEventCount             = 0x06,  /* panic 计数 */
	LastPanicReason             = 0x07,  /* 最近一次 panic 原因 */
	MajorErrorCode              = 0x08,  /* 主错误码 */
	MinorErrorCode              = 0x09,  /* 次错误码 */
	UfmStatusValue              = 0x0a,  /* UFM 状态值 */
	UfmCommand                  = 0x0b,  /* UFM 命令 */
	UfmCmdTriggerValue          = 0x0c,  /* UFM 命令触发 */
	UfmWriteFIFO                = 0x0d,  /* UFM 写 FIFO */
	UfmReadFIFO                 = 0x0e,  /* UFM 读 FIFO */
	MCTPWriteFIFO               = 0x0f,  /* MCTP 写 FIFO */
	AcmCheckpoint               = 0x10,  /* ACM 检查点 */
	BiosCheckpoint              = 0x11,  /* BIOS 检查点 */
	PchUpdateIntent             = 0x12,  /* PCH 更新意图 */
	BmcUpdateIntent             = 0x13,  /* BMC 更新意图 */
	PchPfmActiveSvn             = 0x14,  /* PCH Active PFM SVN */
	PchPfmActiveMajorVersion    = 0x15,  /* PCH Active PFM 主版本 */
	PchPfmActiveMinorVersion    = 0x16,  /* PCH Active PFM 次版本 */
	BmcPfmActiveSvn             = 0x17,  /* BMC Active PFM SVN */
	BmcPfmActiveMajorVersion    = 0x18,  /* BMC Active PFM 主版本 */
	BmcPfmActiveMinorVersion    = 0x19,  /* BMC Active PFM 次版本 */
	PchPfmRecoverSvn            = 0x1a,  /* PCH Recovery PFM SVN */
	PchPfmRecoverMajorVersion   = 0x1b,  /* PCH Recovery PFM 主版本 */
	PchPfmRecoverMinorVersion   = 0x1c,  /* PCH Recovery PFM 次版本 */
	BmcPfmRecoverSvn            = 0x1d,  /* BMC Recovery PFM SVN */
	BmcPfmRecoverMajorVersion   = 0x1e,  /* BMC Recovery PFM 主版本 */
	BmcPfmRecoverMinorVersion   = 0x1f,  /* BMC Recovery PFM 次版本 */
	CpldFPGARoTHash             = 0x20,  /* CPLD RoT Hash 起始地址（0x20 - 0x5f） */
	BmcCheckpoint               = 0x60,  /* BMC 检查点 */
	PchUpdateIntent2            = 0x61,  /* PCH 更新意图 2 */
	BmcUpdateIntent2            = 0x62,  /* BMC 更新意图 2 */
	UfmSmbusOwnership           = 0x63,  /* UFM SMBus 所有权 */
#if defined(CONFIG_PFR_SPDM_ATTESTATION)
	AfmActiveSvn                = 0x74,  /* AFM Active SVN */
	AfmActiveMajorVersion       = 0x75,  /* AFM Active 主版本 */
	AfmActiveMinorVersion       = 0x76,  /* AFM Active 次版本 */
	AfmRecoverSvn               = 0x77,  /* AFM Recovery SVN */
	AfmRecoverMajorVersion      = 0x78,  /* AFM Recovery 主版本 */
	AfmRecoverMinorVersion      = 0x79,  /* AFM Recovery 次版本 */
	ProvisionStatus2            = 0x7a,  /* Provision 状态 2 */
#endif
#if defined(CONFIG_INTEL_PFR_CPLD_UPDATE)
	IntelCpldActiveSvn          = 0x7b,  /* Intel CPLD Active SVN */
	IntelCpldActiveMajorVersion = 0x7c,  /* Intel CPLD Active 主版本 */
	IntelCpldActiveMinorVersion = 0x7d,  /* Intel CPLD Active 次版本 */
#endif
	PfrActivityInfo1            = 0x7e,  /* PFR 活动信息 1 */
	PfrActivityInfo2            = 0x7f,  /* PFR 活动信息 2 */
	AcmBiosScratchPad           = 0x80,  /* ACM/BIOS ScratchPad 起始 */
	BmcResetCommunication       = 0xc0,  /* BMC 通信复位请求 */
	BmcScratchPad               = 0xc1,  /* BMC ScratchPad */
} SMBUS_MAILBOX_RF_ADDRESS;

typedef enum _EXECUTION_CHECKPOINT {
	ExecutionBlockStrat                 = 0x01,  /* 执行块开始 */
	NextExeBlockAuthenticationPass,              /* 下一个执行块认证通过 */
	NextExeBlockAuthenticationFail,              /* 下一个执行块认证失败 */
	ExitingPlatformManufacturerAuthority,        /* 退出平台厂商授权阶段 */
	StartExternalExecutionBlock,                 /* 开始外部执行块 */
	ReturnedFromExternalExecutionBlock,          /* 从外部执行块返回 */
	PausingExecutionBlock,                       /* 执行块暂停 */
	ResumedExecutionBlock,                       /* 执行块恢复 */
	CompletingExecutionBlock,                    /* 执行块完成 */
	EnteredManagementMode,                       /* 进入管理模式 */
	LeavingManagementMode,                       /* 离开管理模式 */
	ReadyToBootOS                       = 0x80   /* 准备引导 OS */
} EXECUTION_CHECKPOINT;

typedef enum _UPDATE_INTENT {
	PchActiveUpdate                       = 0x01,  /* PCH Active 更新 */
	PchRecoveryUpdate,                              /* PCH Recovery 更新 */
	PchActiveAndRecoveryUpdate,                     /* PCH Active + Recovery 更新 */
	HROTActiveUpdate,                               /* HROT Active 更新 */
	BmcActiveUpdate                       = 0x08,  /* BMC Active 更新 */
	BmcRecoveryUpdate                     = 0x10,  /* BMC Recovery 更新 */
	HROTRecoveryUpdate                    = 0x20,  /* HROT Recovery 更新 */
	DynamicUpdate                         = 0x40,  /* 动态更新 */
	UpdateAtReset                         = 0x80,  /* 复位时更新 */
	PchActiveAndRecoveryUpdateAtReset     = 0x83,  /* PCH Active+Recovery@Reset */
	PchActiveDynamicUpdate                = 0x41,  /* PCH Active + 动态更新 */
	PchActiveAndDynamicUpdateAtReset      = 0xc1,  /* PCH Active+动态@Reset */
	PchActiveRecoveryDynamicUpdateAtReset = 0xc3,  /* PCH Active+Recovery+动态@Reset */
	HROTActiveAndRecoveryUpdate           = 0x24,  /* HROT Active + Recovery 更新 */
	BmcActiveAndRecoveryUpdate            = 0x18,  /* BMC Active + Recovery 更新 */
	PchActiveAndBmcActiveUpdate           = 0x09,  /* PCH Active + BMC Active 更新 */
	PchRecoveryAndBmcRecvoeryUpdate       = 0x12,  /* PCH Recovery + BMC Recovery 更新 */
	PchFwAndBmcFwUpdate                   = 0x1B,  /* PCH FW + BMC FW 更新 */
	PchBmcHROTActiveAndRecoveryUpdate     = 0x3f,  /* PCH/BMC/HROT 全量更新 */
	BmcActiveAndDynamicUpdate             = 0x48,  /* BMC Active + 动态更新 */
	ExceptBmcActiveUpdate                 = 0x37,  /* 除 BMC Active 外更新 */
	ExceptPchActiveUpdate                 = 0x3E,  /* 除 PCH Active 外更新 */
} UPDATE_INTENT;

typedef enum _UPDATE_INTENT_2 {
	SeamlessUpdate              = 0x01,  /* 无缝更新请求 */
	AfmActiveUpdate             = 0x02,  /* AFM Active 更新 */
	AfmRecoveryUpdate           = 0x04,  /* AFM Recovery 更新 */
	AfmActiveAndRecoveryUpdate  = 0x06,  /* AFM Active + Recovery 更新 */
	AfmActiveAddToUpdate        = 0x08,  /* 将 AFM Active 加入更新集合 */
	CPLDUpdate                  = 0x10,  /* CPLD 更新 */
	SeamlessUpdateAck           = 0x80,  /* 无缝更新应答 */
} UPDATE_INTENT_2;

// EVT_DATA_0 : Update Intent(e.g. PchUpdateIntent)
// EVT_DATA_1 : Value of Update Intent(e.g. BmcActiveUpdate)
// EVT_DATA_2 : Other information
typedef enum _EVT_DATA_2 {
	BmcOnlyReset      = 0x01,  /* 仅 BMC 复位 */
	PchOnlyReset      = 0x02,  /* 仅 PCH 复位 */
	BootDoneRecovery  = 0x04,  /* BootDone 恢复场景 */
} EVT_DATA_2;

#pragma pack()

int set_provision_data_in_flash(uint32_t addr, uint8_t *DataBuffer, uint32_t DataSize);
int get_provision_data_in_flash(uint32_t addr, uint8_t *DataBuffer, uint32_t length);
int erase_provision_flash(void);
int erase_provision_ufm_flash(void);
int ProvisionRootKeyHash(uint8_t *DataBuffer, uint32_t length);
int ProvisionPchOffsets(uint8_t *DataBuffer, uint32_t length);
int ProvisionBmcOffsets(uint8_t *DataBuffer, uint32_t length);
void lock_provision_flash(void);

void ResetMailBox(void);
void InitializeSmbusMailbox(void);
void SetCpldIdentifier(byte Data);
byte GetCpldIdentifier(void);
void SetCpldReleaseVersion(byte Data);
byte GetCpldReleaseVersion(void);
void SetCpldRotSvn(byte Data);
byte GetCpldRotSvn(void);
byte GetPlatformState(void);
void SetPlatformState(byte PlatformStateData);
byte GetRecoveryCount(void);
void IncRecoveryCount(void);
byte GetLastRecoveryReason(void);

int getFailedUpdateAttemptsCount(void);
void LogErrorCodes(uint8_t major_err, uint8_t minor_err);
void LogUpdateFailure(uint8_t minor_err, uint32_t failed_count);
void ClearUpdateFailure(void);
void LogLastPanic(uint8_t panic);
void LogRecovery(uint8_t reason);
void LogWatchdogRecovery(uint8_t recovery_reason, uint8_t panic_reason);
void SetLastRecoveryReason(byte LastRecoveryReasonValue);
byte GetPanicEventCount(void);
void IncPanicEventCount(void);
byte GetLastPanicReason(void);
void SetLastPanicReason(byte LastPanicReasonValue);
byte GetMajorErrorCode(void);
void SetMajorErrorCode(byte MajorErrorCodeValue);
byte GetMinorErrorCode(void);
void SetMinorErrorCode(byte MinorErrorCodeValue);
uint8_t GetUfmStatusValue(void);
void SetUfmStatusValue(uint8_t UfmStatusBitMask);
void ClearUfmStatusValue(uint8_t UfmStatusBitMask);
int CheckUfmStatus(uint32_t UfmStatus, uint32_t UfmStatusBitMask);
void SetUfmCmdTriggerValue(byte UfmCommandTriggerValue);
byte get_provision_command(void);
void set_provision_command(byte UfmCommandValue);
void set_provision_commandTrigger(byte UfmCommandTrigger);
void show_provision_info();
byte GetAcmCheckpoint(void);
void SetAcmCheckpoint(byte AcmCheckpoint);
byte GetBmcCheckpoint(void);
void SetBmcCheckpoint(byte BmcCheckpoint);
byte GetBiosCheckpoint(void);
void SetBiosCheckpoint(byte BiosCheckpoint);
byte GetPchPfmActiveSvn(void);
void SetPchPfmActiveSvn(byte ActiveSVN);
byte GetPchPfmActiveMajorVersion(void);
void SetPchPfmActiveMajorVersion(byte ActiveMajorVersion);
byte GetPchPfmActiveMinorVersion(void);
void SetPchPfmActiveMinorVersion(byte ActiveMinorVersion);
byte GetBmcPfmActiveSvn(void);
void SetBmcPfmActiveSvn(byte ActiveSVN);
byte GetBmcPfmActiveMajorVersion(void);
void SetBmcPfmActiveMajorVersion(byte ActiveMajorVersion);
byte GetBmcPfmActiveMinorVersion(void);
void SetBmcPfmActiveMinorVersion(byte ActiveMinorVersion);
byte GetPchPfmRecoverSvn(void);
void SetPchPfmRecoverSvn(byte RecoverSVN);
byte GetPchPfmRecoverMajorVersion(void);
void SetPchPfmRecoverMajorVersion(byte RecoverMajorVersion);
byte GetPchPfmRecoverMinorVersion(void);
void SetPchPfmRecoverMinorVersion(byte RecoverMinorVersion);
byte GetBmcPfmRecoverSvn(void);
void SetBmcPfmRecoverSvn(byte RecoverSVN);
byte GetBmcPfmRecoverMajorVersion(void);
void SetBmcPfmRecoverMajorVersion(byte RecoverMajorVersion);
byte GetBmcPfmRecoverMinorVersion(void);
void SetBmcPfmRecoverMinorVersion(byte RecoverMinorVersion);
byte GetBmcUpdateIntent2(void);
void SetBmcUpdateIntent2(byte UpdateIntent);
#if defined(CONFIG_PFR_SPDM_ATTESTATION)
byte GetAfmActiveSvn(void);
void SetAfmActiveSvn(byte ActiveSVN);
byte GetAfmActiveMajorVersion(void);
void SetAfmActiveMajorVersion(byte ActiveMajorVersion);
byte GetAfmActiveMinorVersion(void);
void SetAfmActiveMinorVersion(byte ActiveMinorVersion);
byte GetAfmRecoverSvn(void);
void SetAfmRecoverSvn(byte RecoverSVN);
byte GetAfmRecoverMajorVersion(void);
void SetAfmRecoverMajorVersion(byte RecoverMajorVersion);
byte GetAfmRecoverMinorVersion(void);
void SetAfmRecoverMinorVersion(byte RecoverMinorVersion);
byte GettProvisionStatus2(void);
void SetProvisionStatus2(byte ProvisionStatus2);
#endif
#if defined(CONFIG_INTEL_PFR_CPLD_UPDATE)
byte GetIntelCpldActiveSvn(void);
void SetIntelCpldActiveSvn(byte ActiveSVN);
byte GetIntelCpldActiveMajorVersion(void);
void SetIntelCpldActiveMajorVersion(byte ActiveMajorVersion);
byte GetIntelCpldActiveMinorVersion(void);
void SetIntelCpldActiveMinorVersion(byte ActiveMinorVersion);
#endif
void SetPfrActivityInfo1(byte activity);
byte GetPfrActivityInfo1(void);
void SetPfrActivityInfo2(byte activity);
byte GetPfrActivityInfo2(void);
void process_provision_command(void);
void UpdateBiosCheckpoint(byte Data);
void UpdateBmcCheckpoint(byte Data);
void UpdateAcmCheckpoint(byte Data);
void ClearBmcCheckpoint(void);
void initializeFPLEDs(void);
void SetUfmFlashStatus(uint32_t UfmStatus, uint32_t UfmStatusBitMask);
void log_t0_timed_boot_complete_if_ready(const PLATFORM_STATE_VALUE current_boot_state);
#if defined(CONFIG_PFR_SPDM_ATTESTATION)
int ProvisionAFMOffset(uint8_t *DataBuffer, uint32_t length);
bool IsSpdmAttestationEnabled();
#endif

/* 软件实现的 swmbx 接口（由 swmbx_soft.c 提供） */
#define SWMBX_PROTECT 0x1
#define SWMBX_NOTIFY 0x2
#define SWMBX_FIFO 0x4

#define SWMBX_FIFO_NOTIFY_START 0x1
#define SWMBX_FIFO_NOTIFY_STOP 0x2

void swmbx_send_start(uint8_t port, uint8_t addr);
void swmbx_send_msg(uint8_t port, uint8_t addr, uint8_t *val);
void swmbx_get_msg(uint8_t port, uint8_t addr, uint8_t *val);
void swmbx_send_stop(uint8_t port);
int swmbx_write(const struct device *dev, uint8_t fifo, uint8_t addr, uint8_t *val);
int swmbx_read(const struct device *dev, uint8_t fifo, uint8_t addr, uint8_t *val);
int swmbx_enable_behavior(const struct device *dev, uint32_t item_flag, uint8_t enable);
int swmbx_update_fifo(const struct device *dev, struct k_sem *sem,
		      uint8_t idx, uint8_t addr, uint8_t depth,
		      uint8_t notify, uint8_t enable);
int swmbx_apply_protect(const struct device *dev, uint8_t port,
			uint32_t *bitmap, uint8_t start_idx, uint8_t num);
int swmbx_update_protect(const struct device *dev, uint8_t port, uint8_t addr, uint8_t enable);
int swmbx_update_notify(const struct device *dev, uint8_t port,
			struct k_sem *sem, uint8_t addr, uint8_t enable);
int swmbx_flush_fifo(const struct device *dev, uint8_t index);
uint8_t is_timed_boot_done(void);

#define UFM_STATUS_LOCK_BIT_MASK                      0b1
#define UFM_STATUS_PROVISIONED_ROOT_KEY_HASH_BIT_MASK 0b10
#define UFM_STATUS_PROVISIONED_PCH_OFFSETS_BIT_MASK   0b100
#define UFM_STATUS_PROVISIONED_BMC_OFFSETS_BIT_MASK   0b1000
#define UFM_STATUS_PROVISIONED_PIT_ID_BIT_MASK        0b10000
#define UFM_STATUS_PIT_L1_ENABLE_BIT_MASK             0b100000
#define UFM_STATUS_PIT_L2_ENABLE_BIT_MASK             0b1000000
#define UFM_STATUS_PIT_HASH_STORED_BIT_MASK           0b10000000
#define UFM_STATUS_PIT_L2_PASSED_BIT_MASK             0b100000000
#define UFM_STATUS_PROVISIONED_AFM_OFFSETS_BIT_MASK   0b1000000000

// If root key hash, pch and bmc offsets are provisioned, we say CPLD has been provisioned
#define UFM_STATUS_PROVISIONED_BIT_MASK               0b000001110

int swmbx_mctp_i3c_doe_msg_write_handler(uint8_t addr, uint8_t data_len, uint8_t *swmbx_data, int channel_id, uint8_t s_eid);
int swmbx_mctp_i3c_doe_msg_read_handler(uint8_t addr, uint8_t data_len, uint8_t *swmbx_data);

#define BMC_OFFSET_SIZE 12
#define PCH_OFFSET_SIZE 12
#define AFM_OFFSET_SIZE 4

#define SWMBX_READ_FIFO_SIZE 128
#define SWMBX_WRITE_FIFO_SIZE 64

typedef enum {
	SECURE_CONNECTION_DISABLE,
	SECURE_CONNECTION_LOOSE_MODE,
	SECURE_CONNECTION_RESTRICT_MODE
} SECURE_CONNECTION_LOCK_MODE;
void set_secure_connection_state(bool enable);
