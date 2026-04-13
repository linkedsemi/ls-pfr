# Update 流程梳理（以 `handle_update_requested` 为主入口）

## 目的

本文以 `handle_update_requested()` 为主入口，详细说明一次 firmware update 的完整执行链路：

- 状态机是如何进入 `FIRMWARE_UPDATE`
- `handle_update_requested()` 如何拆分和调度各 region 更新
- `update_firmware_image()` 如何做验签、SVN 校验、active/recovery 写入
- 更新完成后如何回到 `FIRMWARE_VERIFY` 或触发重启

主要参考文件：

- `pfr_tpm_development/applications/pfr_app/src/AspeedStateMachine/AspeedStateMachine.c`
- `pfr_tpm_development/applications/pfr_app/src/intel_pfr/intel_pfr_update.c`

---

## 1) 整体入口关系

`handle_update_requested()` 不直接由 mailbox 调用，而是由状态机在 `FIRMWARE_UPDATE` 状态下通过 `do_update()` 进入：

```text
RUNTIME(收到 UPDATE_REQUESTED / UPDATE_INTENT_2_REQUESTED)
    -> 切状态到 FIRMWARE_UPDATE
    -> do_update()
    -> handle_update_requested()
```

另外有一条旁路：

- 当 `UpdateAtReset=1` 时，`RUNTIME` 不会立刻切到 `FIRMWARE_UPDATE`，而是走 `handle_update_at_reset()` 只登记 UFM 状态，后续再由 boot/reset 流程触发更新。

---

## 2) 全流程图（主线：`handle_update_requested`）

```mermaid
flowchart TD
    A[收到更新事件] --> B{事件类型}
    B -->|UPDATE_REQUESTED| C{UpdateAtReset?}
    C -->|Yes| D[handle_update_at_reset<br/>仅写UPDATE_STATUS_UFM]
    D --> E[后续reset/boot再触发更新]
    C -->|No| F[切到FIRMWARE_UPDATE]
    B -->|UPDATE_INTENT_2_REQUESTED| F
    E --> F

    F --> G[do_update]
    G --> H[handle_update_requested]
    H --> I[解析intent与update_region]
    I --> J[读取并复制UFM状态到cpld_update_status]
    J --> K{while(update_region)}

    K --> L[选择本轮region与image_type<br/>BMC/PCH/HROT/AFM/CPLD]
    L --> M{是否Recovery更新?}
    M -->|Yes| N[handle_recovery_requested<br/>设置SECONDARY/处理pending]
    M -->|No| O[设置PRIMARY与AO对象]
    N --> P[update_firmware_image]
    O --> P

    P --> Q{单区域更新成功?}
    Q -->|No| R[clear_pending_recovery_update<br/>Generate UPDATE_FAILED]
    Q -->|Yes| S[记录handled_region]
    R --> K
    S --> K

    K -->|全部处理完| T{update_region==0 && ret==Success}
    T -->|Yes| U[Generate UPDATE_DONE]
    T -->|No| V[Generate UPDATE_FAILED]
    U --> W[按状态机规则转到FIRMWARE_VERIFY<br/>或SYSTEM_REBOOT]
    V --> X[转到FIRMWARE_VERIFY]

    U --> Y[必要时回写UFM状态]
    V --> Y
    Y --> Z[若AFM仍有pending，补发UPDATE_REQUESTED]
```

---

## 3) `handle_update_requested()` 详细拆解

### 3.1 输入与上下文

函数一开始做三件事：

- 读取 `evt_ctx->data`（update intent 和位掩码）
- `update_region = bit8[1] & PchBmcHROTActiveAndRecoveryUpdate`
- 从 `UPDATE_STATUS_UFM` 读取缓存到 `cached_status`，并复制到 `cpld_update_status`

目的：后续每处理一个 region，都在 `cpld_update_status` 上更新状态，最后统一回写。

### 3.2 解析 intent 来源

按 `bit8[0]` 分三类：

- `PchUpdateIntent`
  - 仅允许 PCH 相关位（以及 `UpdateAtReset` / `DynamicUpdate`）
  - 非法 intent 会记录失败
- `BmcUpdateIntent`
  - 权限完整；若包含 PCH 更新，会置 `BmcToPchStatus=1`
- `BmcUpdateIntent2`
  - 补充处理 AFM、CPLD 更新位（受编译选项控制）

### 3.3 `while (update_region)` 的调度策略

循环每次处理一个“当前可执行目标”，核心分支是：

- `BmcUpdateIntent/PchUpdateIntent` 分支：
  - BMC（含 active/recovery）
  - PCH（含 active/recovery）
  - HROT（含 active/recovery）
- `BmcUpdateIntent2` 分支：
  - AFM（含 active/recovery）
  - CPLD 更新

如果命中 recovery 位，会先走 `handle_recovery_requested()` 来设置本轮 recovery 上下文（例如 `evt_ctx_wrap.flash=SECONDARY_FLASH_REGION`、pending 标志处理等）。

如果是 active 路径，则本轮会设置：

- `evt_ctx_wrap.flash = PRIMARY_FLASH_REGION`
- `evt_ctx_wrap.flag = UPDATE_DYNAMIC`（按请求位）
- 对应 `ao_data_wrap`（如 `bmc_active_object` / `pch_active_object` / `afm_active_object`）

### 3.4 单轮执行与失败处理

当 `image_type != 0xFFFFFFFF` 时，调用：

- `update_firmware_image(image_type, ao_data_wrap, &evt_ctx_wrap, &cpld_update_status, evt_ctx)`

若失败：

- `clear_pending_recovery_update(&cpld_update_status, region_index)`
- `GenerateStateMachineEvent(UPDATE_FAILED, ...)`

### 3.5 循环结束后的总结果

循环结束后统一决策：

- `update_region == 0 && ret == Success` -> `UPDATE_DONE`
- 否则 -> `UPDATE_FAILED`

并在状态有变化时把 `cpld_update_status` 回写到 `UPDATE_STATUS_UFM`。

若 AFM 还有 pending（`AFM_PENDING_UPDATE_STATE`），会自动再发一次 `UPDATE_REQUESTED` 继续处理。

---

## 4) `update_firmware_image()` 详细流程

`handle_update_requested()` 只负责调度；真正“写固件”的主逻辑在 `update_firmware_image()`。

### 4.1 前置配置

- 根据 `image_type` 决定 `source_address`、`active_pfm_addr`
- 设置 `pfr_manifest->state/image_type/flash_id/address/staging_address`
- 调 `check_rot_capsule_type()` 识别 capsule 类型（普通、key cancellation 等）

特殊情况：

- `ROT_TYPE` 走 `ast1060_update(...)`
- `AFM_TYPE` 走 `update_afm_image(...)`
- `CPLD_TYPE` 走 `verify_and_update_cpld_images(...)`

### 4.2 PCH from BMC staging 场景

当 `update_type == PCH_TYPE && BmcToPchStatus == 1`：

- 先把 `BmcToPchStatus` 清零
- 准备 PCH staging 地址
- 非 pending-recovery 场景下执行 `pfr_staging_pch_staging(...)` 做搬运

### 4.3 必过检查：验签 + SVN

统一执行：

- `Staging Area verification`（`update_fw->base->verify`）
- 读取 staging 的 PFM SVN（`read_statging_area_pfm_svn`）
- 按 BMC/PCH 策略做 `svn_policy_verify`（anti-rollback）

任一失败都直接返回 `Failure` 并记录失败码。

### 4.4 Active / Recovery 分流

- `flash_select == PRIMARY_FLASH_REGION`（active）
  - 若 `RestrictActiveUpdate==1` 则拒绝
  - BMC/PCH 通过 `decompress_capsule(...)` 写 active 区

- `flash_select == SECONDARY_FLASH_REGION`（recovery）
  - 读取 recovery 目标地址
  - 必要时比对 staged 与 active 镜像（受 `RestrictActiveUpdate` 影响）
  - `update_recovery_region(...)` 写 recovery 区
  - 成功后更新对应 UFM SVN

---

## 5) 状态机收敛（更新完成后的去向）

状态机在 `FIRMWARE_UPDATE` 中处理结果事件：

- `UPDATE_DONE`
  - 若 `bit8[0]==BmcUpdateIntent` 且 `bit8[3]` 包含 `HROTActiveUpdate`：
    - 进入 `SYSTEM_REBOOT`（更新 PFR/ROT 后需要重启）
  - 否则进入 `FIRMWARE_VERIFY`
- `UPDATE_FAILED`
  - 进入 `FIRMWARE_VERIFY`

因此最终都会回到验证路径，只有特定场景会先重启。

---

## 6) `handle_update_at_reset()` 在主流程中的定位

虽然本文主入口是 `handle_update_requested()`，但需要明确 `handle_update_at_reset()` 的角色：

- 它只做“登记”，不做实际写入
- 把 `PCH/BMC/HROT` 的 active/recovery 目标写入 `UPDATE_STATUS_UFM`
- 后续由状态机在合适时机进入 `FIRMWARE_UPDATE`，再由 `handle_update_requested()` 真正执行

可以把它理解为：**延后更新请求的持久化入口**。

---

## 7) 调试建议（按日志定位）

建议按这个顺序看日志：

- `FIRMWARE_UPDATE Event Data`（确认进入 `handle_update_requested`）
- `BMC/PCH/ROT/AFM/CPLD ... Update`（确认 region 调度顺序）
- `Staging Area verification`（验签是否通过）
- `Anti rollback` / `Restrict Active Update`（策略拒绝点）
- `UPDATE_DONE` 或 `UPDATE_FAILED`（最终状态机事件）

---

## 8) 一句话总结

`handle_update_requested()` 是整个 update 的“总调度入口”：它把 update intent 拆成分区域任务，逐个调用 `update_firmware_image()` 执行，并把结果收敛成状态机事件；`handle_update_at_reset()` 只是延后场景下的 UFM 登记入口。  