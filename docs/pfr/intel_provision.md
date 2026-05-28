# Intel PFR Provision 配置说明

本文说明 **BMC 如何通过 SMBus Mailbox 完成 Intel PFR 的 UFM 配置（provision）**，以及配置完成前后 ROT 侧的行为。

实现参考：`AspeedStateMachine.c`、`Smbus_mailbox.c`、`intel_pfr_provision.c`。

---

## 1. 当前工程范围说明

本工程 `prj.conf` 中仅启用 `**CONFIG_INTEL_PFR=y`**。与 provision 相关、但 **当前未启用** 的能力如下（文档中不再展开操作步骤）：


| 能力             | Kconfig                       | 说明                                                               |
| -------------- | ----------------------------- | ---------------------------------------------------------------- |
| **PIT**        | `CONFIG_PIT_PROTECTION`       | `PROVISION_PIT_KEY`、`ENABLE_PIT_LEVEL_1/2_PROTECTION` 等命令不会编译进固件 |
| **AFM / SPDM** | `CONFIG_PFR_SPDM_ATTESTATION` | `PROVISION_AFM_OFFSET`、`READ_AFM_OFFSET` 及设备认证相关命令未启用            |


**当前 BMC 需要完成的配置只有**：Root Key Hash、PCH 三区 offset、BMC 三区 offset，最后 `**LOCK_UFM`**。

Intel provision **不是**刷 provisioning capsule，而是主机在设备处于 `**UNPROVISIONED`** 时，通过 Mailbox 把根信任与 Flash 布局写入 UFM。

---

## 2. 何时可以配置

1. 上电后状态机进入 `**FIRMWARE_VERIFY**`，读取 UFM 状态。
2. 若 Root Key / PCH offsets / BMC offsets 未齐，产生 `**VERIFY_UNPROVISIONED**`，进入 `**UNPROVISIONED**`。
3. 在此状态下，BMC 可通过 Mailbox 下发 provision 命令；`**LOCK_UFM` 之后**写类命令会被拒绝（读类仍可用）。
4. 配置完成后建议 **复位**，再次走 `**FIRMWARE_VERIFY`**，此时按 UFM 中的 hash 与 offset 做 PFM 认证并进入正常运行。

```mermaid
flowchart TD
    P1[上电 / 复位] --> P2[FIRMWARE_VERIFY]
    P2 -->|UFM 未 provision| P3[UNPROVISIONED]
    P2 -->|已 provision| P4[认证与启动]
    P3 --> P5[BMC 经 Mailbox 写 UFM]
    P5 --> P6[LOCK_UFM]
    P6 --> P7[复位]
    P7 --> P2
    P2 --> P4
```



---

## 3. Mailbox 接口（BMC 侧）

寄存器定义见 `Smbus_mailbox.h`：


| 寄存器                  | 地址     | 作用                                   |
| -------------------- | ------ | ------------------------------------ |
| `UfmStatusValue`     | `0x0a` | 命令状态（BUSY / DONE / ERROR / LOCKED 等） |
| `UfmCommand`         | `0x0b` | 命令号                                  |
| `UfmCmdTriggerValue` | `0x0c` | 触发执行或清空 FIFO                         |
| `UfmWriteFIFO`       | `0x0d` | 写入命令附带数据                             |
| `UfmReadFIFO`        | `0x0e` | 读命令返回数据                              |


命令号定义见 `SmbusMailBoxCom.h` 中 `UFM_PROVISIONING_COMMAND_VALUE`。

触发位：

- `EXECUTE_UFM_COMMAND = 0x01`：执行 `UfmCommand`
- `FLUSH_WRITE_FIFO = 0x02`：清空写 FIFO（可选，新数据前建议清一次）
- `FLUSH_READ_FIFO = 0x04`：清空读 FIFO（读类命令前使用）

---

## 4. BMC 下发单条命令的标准流程

对 **需要附带数据** 的命令（Root Key、PCH/BMC offset），推荐顺序：

```text
1. （可选）写 UfmCmdTriggerValue = FLUSH_WRITE_FIFO，清空写 FIFO
2. 按字节顺序写入 UfmWriteFIFO（见下表长度）
3. 写 UfmCommand = 命令号
4. 写 UfmCmdTriggerValue = EXECUTE_UFM_COMMAND
5. 轮询 UfmStatusValue，等待 COMMAND_DONE；若出现 COMMAND_ERROR 则失败
```

对 **无附带数据** 的命令（如 `ERASE_CURRENT`、`LOCK_UFM`），可省略步骤 1～2，直接写 `UfmCommand` 再触发执行。

状态机在 `UNPROVISIONED` 下收到触发后执行 `process_provision_command()`，将数据写入 UFM Flash。

---

## 5. 推荐配置顺序（当前工程）

BMC 在产线或首次部署时，建议 **严格按下列顺序** 执行（与 `intel_pfr_provision` 中 `UFM_STATUS_PROVISIONED_BIT_MASK` 判定一致）：


| 顺序  | 命令                     | 值      | 写 FIFO 长度 | 说明                                          |
| --- | ---------------------- | ------ | --------- | ------------------------------------------- |
| 1   | `ERASE_CURRENT`        | `0x00` | 无         | 擦除当前 UFM provision 数据（重做配置时使用）              |
| 2   | `PROVISION_ROOT_KEY`   | `0x01` | **48 字节** | Root **公钥** 的 hash（SHA-384 长度），非私钥          |
| 3   | `PROVISION_PCH_OFFSET` | `0x05` | **12 字节** | PCH：Active PFM、Recovery、Staging 三个 Flash 偏移 |
| 4   | `PROVISION_BMC_OFFSET` | `0x06` | **12 字节** | BMC：Active PFM、Recovery、Staging 三个 Flash 偏移 |
| 5   | `LOCK_UFM`             | `0x07` | 无         | 锁定 UFM；要求步骤 2～4 均已成功写入                      |
| 6   | —                      | —      | —         | **复位** ROT / 平台，重新进入校验流程                    |


### 5.1 12 字节 offset 的布局

每个 offset 为 **小端 `uint32_t`**，共 3 个，顺序固定：

```text
[0..3]   Active PFM 区起始地址（认证时读 PFM 的起点）
[4..7]   Recovery 区起始地址
[8..11]  Staging 区起始地址
```

BMC 侧填写的三个地址须与 **实际烧录在 BMC Flash / PCH Flash 上的 PFR 镜像布局** 一致（与主机打包工具中的分区规划对应，但不必在本文档中维护 JSON 映射表）。

### 5.2 判定“已 provision”

固件在 UFM `UFM_STATUS` 中检查以下位（均置位即视为基本 provision 完成）：

- Root Key Hash 已配置
- PCH offsets 已配置
- BMC offsets 已配置

此后认证流程会从 UFM 读取 `BMC_ACTIVE_PFM_OFFSET` / `PCH_ACTIVE_PFM_OFFSET` 等，作为 `manifest->address` 做 Block0/Block1 与 PFM 校验。

### 5.3 `LOCK_UFM` 之后

- 写类 provision 命令被拒绝（`UFM_STATUS` 含 lock 位）。
- `READ_ROOT_KEY`、`READ_PCH_OFFSET`、`READ_BMC_OFFSET` 等读命令仍可使用，便于 BMC 回读确认。

---

## 6. 写入 UFM 的数据摘要


| UFM 项                        | 偏移（UFM 内） | 长度  |
| ---------------------------- | --------- | --- |
| `UFM_STATUS`                 | `0x000`   | 4   |
| `ROOT_KEY_HASH`              | `0x004`   | 48  |
| `PCH_ACTIVE_PFM_OFFSET`      | `0x034`   | 4   |
| `PCH_RECOVERY_REGION_OFFSET` | `0x038`   | 4   |
| `PCH_STAGING_REGION_OFFSET`  | `0x03c`   | 4   |
| `BMC_ACTIVE_PFM_OFFSET`      | `0x040`   | 4   |
| `BMC_RECOVERY_REGION_OFFSET` | `0x044`   | 4   |
| `BMC_STAGING_REGION_OFFSET`  | `0x048`   | 4   |


（`PIT_PASSWORD`、`AFM_STAGING_REGION_OFFSET` 等项在本工程未启用，可忽略。）

**Root Key Hash**：须与后续签名 PFM/Capsule 中 Block1 `RootEntry` 公钥一致，否则认证失败。

**Offsets**：须与 Flash 上 active / recovery / staging 真实位置一致，否则校验或恢复会读错区域。

---

## 7. 未启用命令（仅供对照协议）

以下命令在 **开启对应 Kconfig** 时才会出现在固件中；**当前工程无需下发**：


| 命令                                       | 依赖                            |
| ---------------------------------------- | ----------------------------- |
| `PROVISION_PIT_KEY` (`0x02`)             | `CONFIG_PIT_PROTECTION`       |
| `ENABLE_PIT_LEVEL_1_PROTECTION` (`0x10`) | `CONFIG_PIT_PROTECTION`       |
| `ENABLE_PIT_LEVEL_2_PROTECTION` (`0x11`) | `CONFIG_PIT_PROTECTION`       |
| `PROVISION_AFM_OFFSET` (`0x09`)          | `CONFIG_PFR_SPDM_ATTESTATION` |
| `READ_AFM_OFFSET` (`0x0a`)               | `CONFIG_PFR_SPDM_ATTESTATION` |
| `ENABLE_DEVICE_ATTESTATION_REQUESTS` 等   | `CONFIG_PFR_SPDM_ATTESTATION` |


---

## 8. 配置完成后的启动关系

Provision 写入后 **不会** 立即跳过校验进入 runtime，通常需要 **复位** 后：

1. 不再进入 `UNPROVISIONED`
2. 从 UFM 读取 BMC/PCH active PFM offset
3. 执行 Intel PFR 认证（Block1 → Block0 → 活动 PFM 时还有 SPI region 校验）
4. 通过后进入 `RUNTIME`

与 Cerberus PFR 不同：Intel 路径在 `UNPROVISIONED` 下 **不依赖** provisioning image 更新，只依赖 Mailbox 命令。

---

## 9. 相关源码


| 文件                             | 内容                                         |
| ------------------------------ | ------------------------------------------ |
| `Smbus_mailbox.c`              | FIFO、`process_provision_command()`         |
| `SmbusMailBoxCom.h`            | 命令号与触发位                                    |
| `AspeedStateMachine.c`         | `UNPROVISIONED`、`handle_provision_event()` |
| `intel_pfr_provision.h` / `.c` | UFM 布局与写入实现                                |
| `intel_pfr_authentication.c`   | 认证时读取 active PFM offset                    |


