# Intel PFR 固件更新说明

本文说明 **BMC 如何发起更新**、状态机如何进入 `FIRMWARE_UPDATE`，以及 `handle_update_requested()` / `update_firmware_image()` 如何完成 BMC、PCH、ROT（HROT）的 staging → active/recovery 写入。

实现参考：`AspeedStateMachine.c`、`intel_pfr_update.c`、`Smbus_mailbox.c`。

---

## 1. 当前工程范围


| 能力                      | 状态                                                                  |
| ----------------------- | ------------------------------------------------------------------- |
| **BMC / PCH / HROT 更新** | 启用（`CONFIG_INTEL_PFR`）                                              |
| **AFM 更新**              | 未启用（无 `CONFIG_PFR_SPDM_ATTESTATION`，`BmcUpdateIntent2` 中的 AFM 位不处理） |
| **Intel CPLD 更新**       | 未启用（无 `CONFIG_INTEL_PFR_CPLD_UPDATE`）                               |
| **PCH Seamless 更新**     | 视 `CONFIG_SEAMLESS_UPDATE`，本文不展开                                    |


下文仅描述 **BMC、PCH、HROT（ROT）** 的常规 capsule 更新路径。

---

## 2. BMC 如何发起更新

### 2.1 Mailbox 寄存器


| 寄存器                | 地址     | 谁可写           | 作用                                     |
| ------------------ | ------ | ------------- | -------------------------------------- |
| `BmcUpdateIntent`  | `0x13` | BMC           | 主更新意图（BMC/PCH/ROT 的 active/recovery 等） |
| `PchUpdateIntent`  | `0x12` | PCH/BIOS（受限位） | PCH 侧更新意图                              |
| `BmcUpdateIntent2` | `0x62` | BMC           | 扩展意图（AFM/CPLD/Seamless，**当前工程可忽略**）    |


事件载荷约定（送入状态机时）：

- `bit8[0]`：意图来源（`BmcUpdateIntent` / `PchUpdateIntent` 等）
- `bit8[1]`：更新区域位掩码（见下表）
- `bit8[2]`、`bit8[3]`：复位策略、已处理区域等附加信息

### 2.2 常用更新位（`bit8[1]`）


| 位掩码                           | 含义                              |
| ----------------------------- | ------------------------------- |
| `PchActiveUpdate` (`0x01`)    | 更新 PCH **Active**               |
| `PchRecoveryUpdate` (`0x02`)  | 更新 PCH **Recovery**             |
| `HROTActiveUpdate` (`0x04`)   | 更新 ROT **Active**               |
| `BmcActiveUpdate` (`0x08`)    | 更新 BMC **Active**               |
| `BmcRecoveryUpdate` (`0x10`)  | 更新 BMC **Recovery**             |
| `HROTRecoveryUpdate` (`0x20`) | 更新 ROT **Recovery**             |
| `DynamicUpdate` (`0x40`)      | 动态区一并参与解压（与静态区组合）               |
| `UpdateAtReset` (`0x80`)      | **不在此刻写 Flash**，仅登记到 UFM，复位后再更新 |


组合示例：`BmcActiveAndRecoveryUpdate` (`0x18`) = 同时请求 BMC active + recovery。

### 2.3 前置条件

1. 设备已完成 [provision](./intel_provision.md)（UFM 中 BMC/PCH 的 **staging / recovery / active PFM** 偏移正确）。
2. 对应 **Staging 区** 已烧入合法 Intel PFR update capsule（与 [verify.md](./verify.md) 中认证格式一致）。
3. 平台处于 `**RUNTIME`**（或复位后 `FIRMWARE_VERIFY` 发现 pending 更新）。

---

## 3. 两条触发路径

```mermaid
flowchart TB
    subgraph 立即更新
        A1[BMC 写 BmcUpdateIntent（立即更新）] --> A2[产生 UPDATE_REQUESTED]
        A2 --> A3[RUNTIME → FIRMWARE_UPDATE]
        A3 --> A4[do_update → handle_update_requested]
    end

    subgraph 复位后更新
        B1[BMC 写 BmcUpdateIntent（UpdateAtReset）] --> B2[handle_update_at_reset]
        B2 --> B3[写入 UPDATE_STATUS_UFM 登记 pending]
        B3 --> B4[平台复位]
        B4 --> B5[FIRMWARE_VERIFY 中 has_pending_update]
        B5 --> B6[产生 UPDATE_REQUESTED]
        B6 --> B7[FIRMWARE_UPDATE → handle_update_requested]
    end
```




| 路径        | BMC 操作                                                     | ROT 行为                                                                                  |
| --------- | ---------------------------------------------------------- | --------------------------------------------------------------------------------------- |
| **立即更新**  | 写 `BmcUpdateIntent`，`bit8[1]` 带目标区且 **不带** `UpdateAtReset` | 马上切 `FIRMWARE_UPDATE` 执行写入                                                              |
| **复位后更新** | 同上，但 **带** `UpdateAtReset`                                 | 在 `RUNTIME` 只把目标记入 `UPDAUFTE_STATUS_M`；**复位后**在 `FIRMWARE_VERIFY` 再进入 `FIRMWARE_UPDATE` |


`handle_update_at_reset()` **不做** staging 校验与 Flash 写入，只做 pending 登记。

---

## 4. 总调度：`handle_update_requested()`

入口链：

```text
FIRMWARE_UPDATE → do_update() → handle_update_requested()
```

### 4.1 解析意图


| `bit8[0]`          | 行为                                                          |
| ------------------ | ----------------------------------------------------------- |
| `PchUpdateIntent`  | 仅保留 PCH 合法位；写入 `update_intent1`                             |
| `BmcUpdateIntent`  | 完整意图；若含 PCH 更新位则置 `BmcToPchStatus=1`（capsule 在 BMC staging） |
| `BmcUpdateIntent2` | 当前工程无 AFM/CPLD，一般不使用                                        |


`update_region = bit8[1] & PchBmcHROTActiveAndRecoveryUpdate`，再进入 `**while (update_region)**` 循环，**每轮只处理一个区域**。

### 4.2 每轮优先级（固定顺序）

```mermaid
flowchart LR
    START[while update_region 非 0] --> BMC{BMC 相关位?}
    BMC -->|是| BMC_R[先 Recovery 再 Active]
    BMC -->|否| PCH{PCH 相关位?}
    PCH -->|是| PCH_R[先 Recovery 再 Active]
    PCH -->|否| ROT{HROT 相关位?}
    ROT -->|是| ROT_R[先 Recovery 再 Active]
    ROT -->|否| ERR[不支持]
    BMC_R --> EXEC[update_firmware_image]
    PCH_R --> EXEC
    ROT_R --> EXEC
    EXEC --> CLR[清除本轮位 / 失败则 UPDATE_FAILED]
    CLR --> START
```



同一 intent 若同时带 BMC + PCH，会 **多轮循环**：先做完 BMC（或本轮的 recovery/active），再处理 PCH。

### 4.3 Recovery 与 Active 同批请求时

若 `bit8[1]` 同时含 **Recovery** 与 **Active**（例如 `BmcActiveAndRecoveryUpdate`）：

1. 先走 `handle_recovery_requested()`：本轮目标为 **Recovery 区**（`SECONDARY_FLASH_REGION`），并可能把 recovery 标为 pending，**先更新 Active** 以保证 staging 未被篡改。
2. 下一轮或同轮后续再更新 **Active**（`PRIMARY_FLASH_REGION`）。

### 4.4 循环结束


| 条件                         | 状态机事件           |
| -------------------------- | --------------- |
| `update_region == 0` 且全程成功 | `UPDATE_DONE`   |
| 否则                         | `UPDATE_FAILED` |


若有变更，将 `cpld_update_status` 写回 `UPDATE_STATUS_UFM`。

---

## 5. 单区写入：`update_firmware_image()`

`handle_update_requested()` 只负责调度；实际校验与写入在 `update_firmware_image()`（`intel_pfr_update.c`）。

```mermaid
flowchart TD
    IN[update_firmware_image] --> ADDR[从 UFM 读 staging / active PFM 地址]
    ADDR --> ROT_CHK{ROT / Key Cancellation?}
    ROT_CHK -->|HROT| ROT_U[ast1060_update]
    ROT_CHK -->|否| PCH_MV{BmcToPchStatus?}
    PCH_MV -->|是| COPY[BMC staging 拷到 PCH staging]
    PCH_MV -->|否| STG
    COPY --> STG[pfr_staging_verify 验签]
    STG -->|失败| FAIL[Failure]
    STG --> SVN[读 PFM SVN + anti-rollback]
    SVN -->|失败| FAIL
    SVN --> SEL{PRIMARY 还是 SECONDARY?}

    SEL -->|PRIMARY Active| ACT{RestrictActiveUpdate?}
    ACT -->|是| FAIL
    ACT -->|否| DEC[decompress_capsule → Active 区]
    DEC --> OK[Success]

    SEL -->|SECONDARY Recovery| REC[可选: staging 与 active PFM hash 一致]
    REC --> WREC[update_recovery_region]
    WREC --> SVNW[写 UFM SVN]
    SVNW --> OK
```



### 5.1 地址来源


| 目标   | Staging 地址 UFM 项                                | Recovery 目标 UFM 项            |
| ---- | ----------------------------------------------- | ---------------------------- |
| BMC  | `BMC_STAGING_REGION_OFFSET`                     | `BMC_RECOVERY_REGION_OFFSET` |
| PCH  | `PCH_STAGING_REGION_OFFSET`（或经 BMC staging 搬运后） | `PCH_RECOVERY_REGION_OFFSET` |
| HROT | `CONFIG_BMC_PFR_STAGING_OFFSET`（固定配置）           | ROT 专用更新路径                   |


Active 更新使用 provision 中的 `*_ACTIVE_PFM_OFFSET` 作为解压目标上下文。

### 5.2 必经检查

1. **Staging 验签**：`update_fw->verify` → `pfr_staging_verify()`（Block0/Block1 + PFM，同 verify 文档）。
2. **SVN**：`read_statging_area_pfm_svn` + `svn_policy_verify`（防回滚）。
3. **Active 限制**：`RestrictActiveUpdate == 1` 时拒绝写 Active（recovery 场景下可能要求 staging 与 active PFM hash 一致才允许写 recovery）。

### 5.3 写入方式


| 区域                     | 方式                                                    |
| ---------------------- | ----------------------------------------------------- |
| BMC / PCH **Active**   | `decompress_capsule()`（按 `DynamicUpdate` 决定是否含动态区）    |
| BMC / PCH **Recovery** | `update_recovery_region()`（staging 内容写入 recovery 区）   |
| **HROT**               | `ast1060_update()`（ROT 镜像专用，不走 PCH/BMC decompress 路径） |


---

## 6. 更新完成后状态机去向

```mermaid
stateDiagram-v2
    [*] --> RUNTIME
    RUNTIME --> FIRMWARE_UPDATE: 立即更新 intent
    FIRMWARE_VERIFY --> FIRMWARE_UPDATE: 复位后 pending 更新
    FIRMWARE_UPDATE --> FIRMWARE_VERIFY: UPDATE_DONE 且非 HROT active
    FIRMWARE_UPDATE --> SYSTEM_REBOOT: UPDATE_DONE 且含 HROT Active 更新
    FIRMWARE_UPDATE --> FIRMWARE_VERIFY: UPDATE_FAILED
    FIRMWARE_VERIFY --> RUNTIME: VERIFY_DONE
```




| 事件                                                         | 下一状态              | 说明                                  |
| ---------------------------------------------------------- | ----------------- | ----------------------------------- |
| `UPDATE_DONE`                                              | `FIRMWARE_VERIFY` | 重新认证已更新的镜像                          |
| `UPDATE_DONE` 且 `BmcUpdateIntent` + 已处理 `HROTActiveUpdate` | `SYSTEM_REBOOT`   | 更新了 ROT/PFR 自身，需整机复位                |
| `UPDATE_FAILED`                                            | `FIRMWARE_VERIFY` | 仍进入校验路径，由认证结果决定后续 recovery/lockdown |


---

## 7. BMC 侧推荐操作顺序（示例）

以下为 **立即更新 BMC Active** 的典型顺序；多区域组合时按 §4.2 由固件自动拆轮。

```text
1. 将 update capsule 写入 BMC Staging 区（地址由 provision 的 BMC_STAGING_REGION_OFFSET 决定）
2. 确认 capsule 与当前 provision 的 Root Key / 布局一致
3. 平台已进入 RUNTIME
4. 写 BmcUpdateIntent：bit8[1] = BmcActiveUpdate（或 BmcActiveAndRecoveryUpdate 等）
5. 等待 ROT 完成 FIRMWARE_UPDATE（平台状态可能显示 BMC_FW_UPDATE）
6. 收到 UPDATE_DONE 后进入 FIRMWARE_VERIFY；通过则回到 RUNTIME
```

若希望 **下次复位再刷**，在第 4 步的 `bit8[1]` 中 **或上** `UpdateAtReset`，并保证后续会触发平台复位；ROT 在下次 `FIRMWARE_VERIFY` 开头消费 pending 再进入 `FIRMWARE_UPDATE`。

**经 BMC 更新 PCH**：intent 中带 `PchActiveUpdate` / `PchRecoveryUpdate` 时，固件置 `BmcToPchStatus`，从 **BMC staging** 读取 capsule，必要时先 `pfr_staging_pch_staging` 拷到 PCH staging，再按 PCH 流程验签写入。

---

## 8. 与 Recovery / Verify 的关系


| 阶段                                | 文档                                         |
| --------------------------------- | ------------------------------------------ |
| Staging / Active 验签格式             | [verify.md](./verify.md)                   |
| 认证失败后 staging → recovery → active | [intel_recovery.md](./intel_recovery.md)   |
| Flash 三区地址配置                      | [intel_provision.md](./intel_provision.md) |


更新与恢复共用同一套 **staging / recovery / active** 偏移；provision 错误会导致更新验签失败或写错区域。

---

## 9. 相关源码


| 文件                     | 内容                                                      |
| ---------------------- | ------------------------------------------------------- |
| `AspeedStateMachine.c` | `handle_update_requested`、`handle_update_at_reset`、状态迁移 |
| `intel_pfr_update.c`   | `update_firmware_image`、`pfr_staging_verify`            |
| `Smbus_mailbox.c`      | `BmcUpdateIntent` → `UPDATE_REQUESTED`                  |
| `Smbus_mailbox.h`      | `UPDATE_INTENT` 位定义                                     |


