# Intel Provision Flow Notes

## 目的

本文档基于 `apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c` 的状态机逻辑，
整理 Intel PFR 模式下的 provision 配置流程，重点回答下面几个问题：

- 设备什么时候进入 `UNPROVISIONED`
- Intel provision 是通过什么接口触发的
- UFM 里到底写了哪些关键数据
- 哪些步骤是必须的，哪些是可选的
- provision 完成后，后续认证和启动如何使用这些数据

本文主要参考以下代码：

- `apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c`
- `apps/aspeed-pfr/src/Smbus_mailbox/Smbus_mailbox.c`
- `apps/aspeed-pfr/src/Smbus_mailbox/Smbus_mailbox.h`
- `apps/aspeed-pfr/src/intel_pfr/intel_pfr_provision.h`
- `apps/aspeed-pfr/src/intel_pfr/intel_pfr_provision.c`
- `apps/aspeed-pfr/src/intel_pfr/intel_pfr_authentication.c`

## 先说结论

Intel PFR 的 provision 流程，核心不是“刷一个 provisioning capsule”，而是：

1. 启动后进入镜像校验流程
2. 如果发现 UFM 里还没有完成 provision，状态机切到 `UNPROVISIONED`
3. BMC/CPU 通过 SMBus mailbox 写入 UFM 命令和数据
4. 状态机在 `UNPROVISIONED` 状态处理这些命令，把 root key hash、BMC/PCH offset 等信息写入 UFM
5. 可选地再写 AFM offset、PIT password 等
6. 所有必需字段完成后执行 `LOCK_UFM`
7. 下一次 reset 或重新进入校验流程时，系统按 provision 后的配置做 Intel PFR 认证和启动

也就是说，**Intel provision 的本质是“通过 mailbox 把启动认证所需的根信任和分区布局写进 UFM”**。

---

## 总体流程图

```mermaid
flowchart TD
    A[上电/复位] --> B[FIRMWARE_VERIFY]
    B -->|UFM 未 provision| C[UNPROVISIONED]
    B -->|UFM 已 provision| D[正常认证与启动]

    C --> E[BMC/CPU 写 UfmWriteFIFO]
    E --> F[设置 UfmCommand]
    F --> G[设置 UfmCmdTriggerValue = EXECUTE_UFM_COMMAND]
    G --> H[mailbox 线程生成 PROVISION_CMD 事件]
    H --> I[状态机 handle_provision_event]
    I --> J[process_provision_command]

    J --> J1[写 Root Key Hash]
    J --> J2[写 PCH offsets]
    J --> J3[写 BMC offsets]
    J --> J4[可选: 写 AFM offset]
    J --> J5[可选: 写 PIT password / enable PIT]
    J --> J6[LOCK_UFM]

    J6 --> K[复位或重新进入 FIRMWARE_VERIFY]
    K --> L[认证时从 UFM 读取 root hash / offsets]
    L --> D
```

---

## 状态机视角的 provision 流程

## 1. 什么时候进入 `UNPROVISIONED`

状态机在 `FIRMWARE_VERIFY` 阶段会先检查 UFM 里的 provision 状态。

如果没有 provision 完成，会生成 `VERIFY_UNPROVISIONED` 事件，并切换到 `UNPROVISIONED` 状态。

关键逻辑：

- `AspeedStateMachine.c`
- `handle_image_verification()`
- `GetUfmStatusValue()`
- `GenerateStateMachineEvent(VERIFY_UNPROVISIONED, ...)`

也就是说，**是否 provision 完成，不是靠外部工具维护状态机，而是启动时固件自己读 UFM 判断**。

## 2. `UNPROVISIONED` 状态下接受哪些事件

在 `do_unprovisioned()` 里，和 Intel provision 最相关的是：

- `PROVISION_CMD`
- `WDT_CHECKPOINT`
- `RESET_DETECTED`

其中：

- `PROVISION_CMD`：真正执行 mailbox/UFM provision 命令
- `WDT_CHECKPOINT`：仅更新未 provision 场景下的 BMC boot checkpoint
- `RESET_DETECTED`：重新走 `FIRMWARE_VERIFY`

注意：

- `UPDATE_REQUESTED` 在 `UNPROVISIONED` 下只有 `CONFIG_CERBERUS_PFR` 条件编译时才处理 provisioning image
- 对 Intel PFR 来说，**主路径是 mailbox/UFM 命令，不是 provisioning capsule**

---

## mailbox 触发路径

## 1. 关键 mailbox 寄存器

在 `Smbus_mailbox.h` 里，provision 相关的 mailbox 寄存器是：

| 寄存器 | 地址 | 作用 |
|---|---:|---|
| `UfmStatusValue` | `0x0a` | 返回当前 UFM/provision 状态 |
| `UfmCommand` | `0x0b` | provision 命令号 |
| `UfmCmdTriggerValue` | `0x0c` | 触发执行/清 FIFO |
| `UfmWriteFIFO` | `0x0d` | 主机写入 provision 数据 |
| `UfmReadFIFO` | `0x0e` | 固件返回读取结果 |

## 2. mailbox 线程如何把寄存器写入变成状态机事件

`Smbus_mailbox.c` 中有一个轮询线程，监听多个 semaphore。

当 `UfmCmdTriggerValue` 被写入后：

1. `ufm_provision_trigger_sem` 被唤醒
2. mailbox 线程读取 `UfmCmdTriggerValue`
3. 通过 `GenerateStateMachineEvent(PROVISION_CMD, ...)`
4. 把这个命令送进状态机

所以从系统视角来看，链路是：

```text
主机写 mailbox -> mailbox 驱动捕获 -> 生成 PROVISION_CMD 事件 -> 状态机处理
```

---

## 状态机里真正执行 provision 的路径

## 1. `handle_provision_event()`

状态机收到 `PROVISION_CMD` 以后，会调用 `handle_provision_event()`。

它会先做几件事：

1. 清掉旧的 UFM command status 位
2. 清空 trigger 位
3. 设置 `COMMAND_BUSY`
4. 根据 trigger 类型执行：
   - `EXECUTE_UFM_COMMAND`
   - `FLUSH_WRITE_FIFO`
   - `FLUSH_READ_FIFO`
5. 完成后清 `COMMAND_BUSY`，置 `COMMAND_DONE`

这一步的作用可以理解成：

- 把 mailbox 协议层面的“触发”
- 转成一次原子化的 UFM 操作

## 2. `process_provision_command()`

真正的 provision 逻辑在 `process_provision_command()` 中。

它先读 `UfmCommand`，再根据命令号执行相应动作。

支持的主要命令如下：

| 命令 | 值 | 作用 |
|---|---:|---|
| `ERASE_CURRENT` | `0x00` | 擦除当前 provision 数据 |
| `PROVISION_ROOT_KEY` | `0x01` | 写入 root key hash |
| `PROVISION_PIT_KEY` | `0x02` | 写入 PIT password |
| `PROVISION_PCH_OFFSET` | `0x05` | 写入 PCH 的 3 个 offset |
| `PROVISION_BMC_OFFSET` | `0x06` | 写入 BMC 的 3 个 offset |
| `LOCK_UFM` | `0x07` | 锁定 UFM |
| `READ_ROOT_KEY` | `0x08` | 从 UFM 读 root key hash |
| `PROVISION_AFM_OFFSET` | `0x09` | 写入 AFM staging offset |
| `READ_AFM_OFFSET` | `0x0a` | 读取 AFM offset |
| `READ_PCH_OFFSET` | `0x0c` | 读取 PCH offsets |
| `READ_BMC_OFFSET` | `0x0d` | 读取 BMC offsets |
| `ENABLE_PIT_LEVEL_1_PROTECTION` | `0x10` | 使能 PIT L1 |
| `ENABLE_PIT_LEVEL_2_PROTECTION` | `0x11` | 使能 PIT L2 |
| `ENABLE_DEVICE_ATTESTATION_REQUESTS` | `0x12` | 使能 SPDM attestation |
| `READ_DEVICE_ID_PUBLIC_KEY` | `0x13` | 读取 Device ID 公钥 |
| `DISABLE_DEVICE_ATTESTATION_REQUESTS` | `0x14` | 禁用 SPDM attestation |

---

## UFM 中到底写了什么

Intel provision 的关键数据布局定义在 `intel_pfr_provision.h`。

## 1. 核心 UFM 布局

| 名称 | UFM 偏移 | 说明 |
|---|---:|---|
| `UFM_STATUS` | `0x000` | UFM 状态位 |
| `ROOT_KEY_HASH` | `0x004` | Root 公钥 hash |
| `PCH_ACTIVE_PFM_OFFSET` | `0x034` | PCH active PFM offset |
| `PCH_RECOVERY_REGION_OFFSET` | `0x038` | PCH recovery offset |
| `PCH_STAGING_REGION_OFFSET` | `0x03c` | PCH staging offset |
| `BMC_ACTIVE_PFM_OFFSET` | `0x040` | BMC active PFM offset |
| `BMC_RECOVERY_REGION_OFFSET` | `0x044` | BMC recovery offset |
| `BMC_STAGING_REGION_OFFSET` | `0x048` | BMC staging offset |
| `PIT_PASSWORD` | `0x04c` | PIT 密码 |
| `AFM_STAGING_REGION_OFFSET` | `0x154` | AFM staging offset，可选 |

## 2. 数据长度

| 项目 | 长度 |
|---|---:|
| Root key hash | 48 字节 |
| PCH offsets | 12 字节 |
| BMC offsets | 12 字节 |
| AFM offset | 4 字节 |

其中：

- PCH offsets = `active_pfm + recovery + staging`
- BMC offsets = `active_pfm + recovery + staging`

每个 offset 都是 4 字节，因此总共 12 字节。

---

## provision 过程中的必做步骤

对 Intel PFR 来说，**最小可启动的必需步骤**是：

1. `PROVISION_ROOT_KEY`
2. `PROVISION_PCH_OFFSET`
3. `PROVISION_BMC_OFFSET`
4. `LOCK_UFM`

代码里把下面三个位都配置完成时视为“已 provision”：

- `UFM_STATUS_PROVISIONED_ROOT_KEY_HASH_BIT_MASK`
- `UFM_STATUS_PROVISIONED_PCH_OFFSETS_BIT_MASK`
- `UFM_STATUS_PROVISIONED_BMC_OFFSETS_BIT_MASK`

对应组合位：

```text
UFM_STATUS_PROVISIONED_BIT_MASK = 0b000001110
```

也就是说，**root key hash + PCH offsets + BMC offsets 三项齐全，系统才认为基本 provision 完成**。

## 推荐执行顺序

```text
1. ERASE_CURRENT
2. PROVISION_ROOT_KEY
3. PROVISION_PCH_OFFSET
4. PROVISION_BMC_OFFSET
5. 可选: PROVISION_AFM_OFFSET
6. 可选: PROVISION_PIT_KEY
7. 可选: ENABLE_PIT_LEVEL_1_PROTECTION
8. 可选: ENABLE_PIT_LEVEL_2_PROTECTION
9. LOCK_UFM
10. 复位系统
```

---

## 关键操作说明

## 1. Root key hash

`PROVISION_ROOT_KEY` 写入的是 **Root 公钥的 hash**，不是私钥，也不是完整公钥本身。

后续认证时，`verify_root_key_entry()` / `verify_root_key_hash()` 会：

1. 从 PFM/胶囊的 Block1 里取 Root Entry
2. 提取公钥
3. 重新计算公钥 hash
4. 和 UFM 里的 `ROOT_KEY_HASH` 比较

匹配成功，才认为这个签名链的根信任有效。

因此这一步决定了：

- 设备未来信任哪一套 Root Key

## 2. BMC/PCH offsets

`PROVISION_BMC_OFFSET` 和 `PROVISION_PCH_OFFSET` 写入的，是后续认证和恢复要访问的布局地址。

后续在 `intel_pfr_authentication.c` 的 `pfr_active_verify()` 中，会先从 UFM 读：

- `BMC_ACTIVE_PFM_OFFSET`
- `PCH_ACTIVE_PFM_OFFSET`

然后以这个地址作为 PFM 起点进行认证。

这意味着：

- 如果 offset 配错，后续认证会直接读错位置
- 结果通常是验证失败、进入 recovery，甚至 lock down

## 3. `LOCK_UFM`

`lock_provision_flash()` 会检查：

- root key hash
- PCH offsets
- BMC offsets

是否都已经配置完成。

只有全部满足，才允许把 UFM 置为 lock。

一旦 lock：

- 写类命令会被拒绝
- 读类命令仍然允许

这是为了保证启动认证依赖的根信任和布局不再被随意改动。

---

## 与 `bhs_pfr_bmc_manifest.json` 的关系

`tools/intel/bhs_pfr_bmc_manifest.json` 是**主机侧构建 BMC PFR 镜像**的配置文件。

它定义了 BMC 镜像的布局，例如：

- `pfm` offset = `0x4000000`
- `rc-image` offset = `0x4220000`
- `image-stg` offset = `0x8000000`

这些值最终就应该成为设备 provision 时写入的 BMC offsets。

因此可以这样理解两者关系：

- `bhs_pfr_bmc_manifest.json`：告诉主机“镜像怎么生成”
- UFM provision：告诉设备“将来从哪里验证、恢复、更新这些镜像”

对于 BMC 来说，常见映射关系就是：

```text
BMC Active PFM Offset      = pfm
BMC Recovery Region Offset = rc-image
BMC Staging Region Offset  = image-stg
```

PCH 也同理，只是它的 offset 通常来自对应的 PCH/BIOS 布局配置。

---

## provision 完成后，系统如何继续启动

## 1. provision 结束不会自动变成 runtime

状态机不会因为你刚写完 UFM 就立即“切换为 provision 完成”。

通常要通过：

- 一次 reset
- 或重新回到 `FIRMWARE_VERIFY`

来重新走完整的认证路径。

## 2. 下一次认证时读取 UFM

进入 `FIRMWARE_VERIFY` 后：

1. 不再触发 `VERIFY_UNPROVISIONED`
2. 读取 UFM 中的 BMC/PCH active PFM offset
3. 从这些 offset 开始验证 PFM、Block1、签名链
4. 验证 Root 公钥 hash 是否与 UFM 中 provision 的 hash 一致
5. 全部通过后进入 `RUNTIME`

---

## 可选功能

## 1. AFM offset

如果开启 `CONFIG_PFR_SPDM_ATTESTATION`，还可以 provision `AFM_STAGING_REGION_OFFSET`。

这会影响：

- AFM capsule 的定位
- SPDM 设备认证相关流程

## 2. PIT

如果开启 `CONFIG_PIT_PROTECTION`，还可以配置：

- `PROVISION_PIT_KEY`
- `ENABLE_PIT_LEVEL_1_PROTECTION`
- `ENABLE_PIT_LEVEL_2_PROTECTION`

PIT L1/L2 属于更高层次的保护机制，不是 Intel provision 的最小必需项，但在量产方案里通常会一起考虑。

---

## 调试与检查建议

## 1. 查看当前 provision 数据

工程里提供了 shell 命令：

```bash
provision show
```

它会打印：

- BMC Active/Recovery/Staging offset
- PCH Active/Recovery/Staging offset
- AFM offset（如果启用）
- Root Key Hash
- UFM 状态值

## 2. 常见排查点

### 情况 A：设备总是回到 `UNPROVISIONED`

优先检查：

- root key hash 是否已写入
- PCH offsets 是否已写入
- BMC offsets 是否已写入
- 对应状态位是否真的置位

### 情况 B：provision 完成但验证失败

优先检查：

- Root key hash 是否和签名镜像中的 root key 对应
- BMC/PCH 的 active PFM offset 是否写对
- recovery / staging offset 是否和实际 flash layout 一致

### 情况 C：锁定后无法再次写入

这是预期行为。`LOCK_UFM` 后，写命令会被拒绝。

如果确实要重做 provision，需要先走擦除/重置流程，并确保平台允许重新配置 UFM。

---

## 一页版操作清单

### 主机侧准备

1. 生成或确认 Root Key / CSK
2. 生成 BMC/PCH PFR 镜像
3. 确认 BMC/PCH 的 active PFM、recovery、staging offset
4. 计算 Root 公钥 hash

### 设备侧 provision

1. 通过 mailbox 发送 `ERASE_CURRENT`
2. 发送 `PROVISION_ROOT_KEY`
3. 发送 `PROVISION_PCH_OFFSET`
4. 发送 `PROVISION_BMC_OFFSET`
5. 按需发送 `PROVISION_AFM_OFFSET`
6. 按需发送 `PROVISION_PIT_KEY`
7. 发送 `LOCK_UFM`
8. reset

### 启动验证

1. 状态机重新进入 `FIRMWARE_VERIFY`
2. 从 UFM 读取 root key hash 与 offsets
3. 验证 PFM / Block1 / 签名链
4. 通过后进入 `RUNTIME`

---

## 补充说明

从当前代码实现看，Intel PFR 的 provision 逻辑与 Cerberus PFR 有明显区别：

- Intel PFR：以 mailbox/UFM 命令为主
- Cerberus PFR：还存在 provisioning image / key manifest 等镜像流

因此在阅读 `AspeedStateMachine.c` 时，看到 `UNPROVISIONED` 中的 `UPDATE_REQUESTED` 处理，不要直接套用到 Intel 路径上。对 Intel 来说，真正要关注的是：

- `PROVISION_CMD`
- `process_provision_command()`
- `UFM_STATUS`
- `ROOT_KEY_HASH`
- `BMC/PCH/AFM offsets`

