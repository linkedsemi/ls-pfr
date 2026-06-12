# Intel PFR Recovery 恢复说明

本文说明 **`recover_image()`** 在 Intel PFR 下的恢复策略：何时触发、按什么顺序修 recovery / active，以及依赖的 UFM 配置。

实现参考：`pfr_recovery.c`、`intel_pfr_recovery.c`、`intel_pfr_update.c`、`AspeedStateMachine.c`。

---

## 1. 当前工程范围说明

与 [intel_provision.md](./intel_provision.md) 一致，当前仅 **`CONFIG_INTEL_PFR=y`**：

| 能力 | 状态 | 对恢复的影响 |
|------|------|----------------|
| **BMC / PCH 恢复** | 启用 | 本文主流程 |
| **AFM 恢复** | 未启用（无 `CONFIG_PFR_SPDM_ATTESTATION`） | `AFM_EVENT`、staging AFM、`update_afm()` 等分支不会参与 |
| **Internal AFM** | 未启用 | `InternalAFMStatus`、`pfr_recover_internal_afm()` 不执行 |
| **Intel CPLD 更新** | 视 `CONFIG_INTEL_PFR_CPLD_UPDATE` | 未开启时无 `CPLD_EVENT` 恢复路径 |
| **PIT** | 未启用 | 与 recovery 主路径无关 |

恢复使用的 **Flash 地址** 来自 UFM provision 中的 BMC/PCH offset（须先完成 provision，见 provision 文档）。

---

## 2. 何时进入恢复

状态机在 **`FIRMWARE_VERIFY`** 中发现某镜像 **active 或 recovery 认证失败** 后，进入 **`FIRMWARE_RECOVERY`**，对 BMC、PCH 分别根据 `AO_DATA` 中的状态调用 `recover_image()`：

- `RecoveryImageStatus != Success` → 先尝试修 recovery
- `RecoveryImageStatus == Success` 且 `ActiveImageStatus != Success` → 用 recovery 修 active

```mermaid
flowchart TD
    V[FIRMWARE_VERIFY 认证失败] --> R[FIRMWARE_RECOVERY]
    R --> B1{BMC recovery/active 状态}
    R --> B2{PCH recovery/active 状态}
    B1 --> C[recover_image BMC]
    B2 --> D[recover_image PCH]
    C --> E{返回值 Success / VerifyActive / VerifyRecovery?}
    D --> E
    E -->|是| F[RECOVERY_DONE]
    E -->|否| G[RECOVERY_FAILED]
    F --> V
```

---

## 3. 恢复前的地址准备

`recover_image()` 根据 `EventData->image` 设置 `pfr_manifest->image_type`，并从 **UFM** 读取布局（由 BMC provision 写入）：

| 目标 | 主要 UFM 项 |
|------|-------------|
| BMC | `BMC_ACTIVE_PFM_OFFSET`、`BMC_RECOVERY_REGION_OFFSET`、`BMC_STAGING_REGION_OFFSET` |
| PCH | `PCH_ACTIVE_PFM_OFFSET`、`PCH_RECOVERY_REGION_OFFSET`、`PCH_STAGING_REGION_OFFSET` |

后续 `pfr_recover_active_region()` / `pfr_recover_recovery_region()` 使用这些地址访问 Flash 上的 PFM、recovery capsule、staging capsule。

**若 offset 配置错误**，表现为 staging 校验失败、hash 对不上或复制到错误区域——需先核对 provision，再查恢复逻辑。

---

## 4. 总流程（BMC / PCH）

`recover_image()` 按 **Active / Recovery / Staging 三者认证结果** 分支，核心顺序是：

1. **Recovery 区不可信** → 先校验 **Staging** 区 capsule（`pfr_staging_verify`）
2. Staging 可信时 → 视情况将 **Staging 内容恢复到 Recovery**（`pfr_recover_recovery_region`）
3. **Recovery 已可信、Active 不可信** → **Recovery 恢复到 Active**（`pfr_recover_active_region`，BMC/PCH 通过 `decompress_capsule` 展开 capsule）

```mermaid
flowchart TD
    START[recover_image] --> R{RecoveryImageStatus == Success?}

    R -->|否| S[校验 Staging pfr_staging_verify]
    S -->|失败| A1{ActiveImageStatus == Success?}
    A1 -->|否| PCH_ONLY{是否 PCH?}
    PCH_ONLY -->|是| PCH_COPY[尝试 pfr_staging_pch_staging]
    PCH_ONLY -->|否| FAIL[Failure]
    PCH_COPY -->|失败| FAIL
    A1 -->|是| VA1[RestrictActiveUpdate=1 返回 VerifyActive]

    S -->|成功| A2{ActiveImageStatus == Success?}
    A2 -->|是| MATCH[staging 与 active PFM hash 是否一致]
    MATCH -->|否| VA2[RestrictActiveUpdate=1 返回 VerifyActive]
    MATCH -->|是| REC[staging → recovery]
    A2 -->|否| REC
    REC --> VR[RecoveryImageStatus=Success 返回 VerifyRecovery]

    R -->|是| ACT{ActiveImageStatus == Success?}
    ACT -->|否| RA[recovery → active decompress_capsule]
    RA --> VACT[返回 VerifyActive]
    ACT -->|是| OK[返回 Success]
```

---

## 5. Recovery 区损坏时的四种情况

记 **Active / Recovery / Staging** 认证结果：`1`=通过，`0`=失败。

| Active | Recovery | Staging | 行为 |
|:------:|:--------:|:-------:|------|
| 0 | 0 | 0 | 非 PCH：**Failure**；PCH：可尝试把 **BMC staging 中的 PCH capsule** 拷到 PCH staging（`pfr_staging_pch_staging`） |
| 1 | 0 | 0 | Staging 不可用但 Active 仍可信：**限制 Active 更新**，返回 **VerifyActive** |
| 1 | 0 | 1 | Staging 可信：若 staging 与 active **PFM hash 不一致**，同上；一致则 **staging → recovery**，返回 **VerifyRecovery** |
| 0 | 0 | 1 | Staging 可信：**staging → recovery**（不要求 active 先好），返回 **VerifyRecovery** |

`does_staged_fw_image_match_active_fw_image()` 只比较 **active PFM 与 staging PFM 的 hash**，不是整镜像逐字节比对。

---

## 6. Recovery 已好、Active 损坏

当 **Recovery 区已认证通过** 且 **Active 区失败**：

- 调用 `pfr_recover_active_region()`
- BMC/PCH：从 recovery 区读 capsule，按 PBC/压缩规则 **`decompress_capsule`** 写回 active 区
- 成功后 `ActiveImageStatus = Success`，返回 **VerifyActive**

即：**recovery → active**（不是简单整块 memcpy）。

---

## 7. 返回值与状态机

| 返回值 | 含义 |
|--------|------|
| `Failure` | 本分支恢复失败 |
| `VerifyRecovery` | Recovery 区已修复，需重新认证 |
| `VerifyActive` | Active 仍可用或已修复 / 需回退验证 Active，且可能限制 active 更新 |
| `Success` | 无需再修 recovery/active |

状态机将 `Success`、`VerifyActive`、`VerifyRecovery` 均视为可继续，产生 **`RECOVERY_DONE`**，再回到 **`FIRMWARE_VERIFY`** 做完整认证闭环。

```text
recover_image → RECOVERY_DONE → FIRMWARE_VERIFY（重新校验）
```

---

## 8. 未启用路径（简要）

以下仅在打开对应 Kconfig 时编译，**当前工程默认不走**：

- **AFM**：`AFM_EVENT` → `update_afm()`，不用 `decompress_capsule`
- **Internal AFM**：`AFM_EVENT3` / `InternalAFMStatus` → `pfr_recover_internal_afm()`
- **Intel CPLD**：`CPLD_EVENT` → CFM 校验 + SPI 区域拷贝 + `update_cpld_image()`

启用后可在同文件 `intel_pfr_recovery.c` 中查看分支实现。

---

## 9. 与 Provision 的关系

Recovery **不单独配置**，完全依赖 provision 写入的：

- `*_ACTIVE_PFM_OFFSET`
- `*_RECOVERY_REGION_OFFSET`
- `*_STAGING_REGION_OFFSET`

BMC 在部署阶段应保证上述三个地址与 Flash 分区一致；恢复与认证共用同一套布局。

---

## 10. 相关源码

| 文件 | 内容 |
|------|------|
| `pfr_recovery.c` | `recover_image()` 分支调度 |
| `intel_pfr_recovery.c` | `pfr_recover_active_region`、`does_staged_fw_image_match_active_fw_image`、`pfr_staging_pch_staging` |
| `intel_pfr_update.c` | `pfr_staging_verify` |
| `AspeedStateMachine.c` | `FIRMWARE_RECOVERY`、`RECOVERY_DONE` |
| `intel_pfr_provision.h` | UFM offset 定义 |
