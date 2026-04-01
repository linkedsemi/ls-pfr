# Intel Recovery Flow Notes

## 目的

本文档从 `recover_image()` 作为入口，梳理 Intel PFR 固件恢复逻辑，重点说明：

- `recover_image()` 从哪里被调用
- 它内部如何按 `BMC / PCH / AFM / CPLD` 分支
- 它依赖哪些状态字段和 UFM provision 数据
- 它调用了哪些恢复相关函数
- 每个分支在什么条件下走向 `Failure / VerifyRecovery / VerifyActive / Success`
- 状态机如何消费这些返回值

本文档主要参考以下文件：

- `apps/aspeed-pfr/src/pfr/pfr_recovery.c`
- `apps/aspeed-pfr/src/intel_pfr/intel_pfr_recovery.c`
- `apps/aspeed-pfr/src/intel_pfr/intel_pfr_update.c`
- `apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c`
- `apps/aspeed-pfr/src/intel_pfr/intel_pfr_provision.h`
- `apps/aspeed-pfr/src/pfr/pfr_common.h`

---

## 1. 总览

`recover_image()` 是恢复逻辑的统一入口。虽然函数定义放在 `pfr/pfr_recovery.c`，但在 `CONFIG_INTEL_PFR` 下，它的大量实际动作会调用 Intel PFR 专用实现，例如：

- `pfr_recover_active_region()` -> `intel_pfr_recovery.c`
- `does_staged_fw_image_match_active_fw_image()` -> `intel_pfr_recovery.c`
- `pfr_staging_pch_staging()` -> `intel_pfr_recovery.c`
- `pfr_staging_verify()` -> `intel_pfr_update.c`

所以可以把它理解成：

```text
recover_image() = 通用恢复调度入口
                + Intel PFR 专用恢复实现
```

---

## 2. 调用关系总图

```mermaid
flowchart TD
    A[AspeedStateMachine.c / do_recovery] --> B[recover_image]
    B --> C[根据 EventData.image 设置 image_type]
    C --> D{RecoveryImageStatus != Success?}
    D -->|是| E[verify staging capsule]
    E --> F{staging verify success?}
    F -->|否, active 也坏| G[特殊失败/复制 BMC staging 到 PCH staging]
    F -->|否, active 好| H[RestrictActiveUpdate = 1, return VerifyActive]
    F -->|是| I{active 是否也成功?}
    I -->|是| J[对比 staging 与 active 是否同版本]
    J -->|不一致| K[RestrictActiveUpdate = 1, return VerifyActive]
    J -->|一致| L[staging -> recovery]
    I -->|否| L
    L --> M[RecoveryImageStatus = Success, return VerifyRecovery]

    D -->|否| N{ActiveImageStatus != Success?}
    N -->|是| O[recovery -> active]
    O --> P[ActiveImageStatus = Success, return VerifyActive]
    N -->|否| Q{InternalAFMStatus != Success?}
    Q -->|是| R[recover internal AFM]
    R --> S[return Success]
    Q -->|否| T[return Success]
```

---

## 3. `recover_image()` 的入口位置

`recover_image()` 由状态机在 `FIRMWARE_RECOVERY` 路径中调用。

调用点在 `AspeedStateMachine.c`：

```916:1019:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
case VERIFY_FAILED:
	...
	if (state->bmc_active_object.RecoveryImageStatus == Failure) {
		evt_wrap.image = BMC_EVENT;
		ret = recover_image(&state->bmc_active_object, &evt_wrap);
		...
	}

	if (state->bmc_active_object.ActiveImageStatus == Failure) {
		evt_wrap.image = BMC_EVENT;
		ret = recover_image(&state->bmc_active_object, &evt_wrap);
		...
	}

	if (state->pch_active_object.RecoveryImageStatus == Failure) {
		evt_wrap.image = PCH_EVENT;
		ret = recover_image(&state->pch_active_object, &evt_wrap);
		...
	}

	if (state->pch_active_object.ActiveImageStatus == Failure) {
		evt_wrap.image = PCH_EVENT;
		ret = recover_image(&state->pch_active_object, &evt_wrap);
		...
	}
```

从这里可以看出两点：

1. `recover_image()` 不是只处理 active 恢复，它也处理 recovery 区修复  
2. 状态机会针对 **每个 image object** 的 `ActiveImageStatus / RecoveryImageStatus` 分别调用它

---

## 4. `recover_image()` 的输入参数

函数定义：

```35:42:aspeed-zephyr-project/apps/aspeed-pfr/src/pfr/pfr_recovery.c
int recover_image(void *AoData, void *EventContext)
{
	AO_DATA *ActiveObjectData = (AO_DATA *) AoData;
	EVENT_CONTEXT *EventData = (EVENT_CONTEXT *) EventContext;
	...
	struct pfr_manifest *pfr_manifest = get_pfr_manifest();
```

### 4.1 `AO_DATA *ActiveObjectData`

这个对象里最关键的字段是：

- `ActiveImageStatus`
- `RecoveryImageStatus`
- `RestrictActiveUpdate`
- `InternalAFMStatus`

这几个状态位共同决定 `recover_image()` 走哪条分支。

### 4.2 `EVENT_CONTEXT *EventData`

这里最关键的是 `EventData->image`，它决定当前恢复目标是谁：

- `BMC_EVENT`
- `PCH_EVENT`
- `AFM_EVENT`
- `AFM_EVENT3`
- `CPLD_EVENT`

---

## 5. 第一层分支：根据 `EventData->image` 设置恢复上下文

在进入真正恢复前，`recover_image()` 先根据 `EventData->image` 设置：

- `pfr_manifest->image_type`
- `pfr_manifest->address`
- `pfr_manifest->recovery_address`
- `pfr_manifest->active_pfm_addr`

关键代码：

```46:105:aspeed-zephyr-project/apps/aspeed-pfr/src/pfr/pfr_recovery.c
if (EventData->image == BMC_EVENT) {
	pfr_manifest->image_type = BMC_TYPE;
	...
} else if (EventData->image == PCH_EVENT) {
	pfr_manifest->image_type = PCH_TYPE;
	...
}
#if defined(CONFIG_PFR_SPDM_ATTESTATION)
else if (EventData->image == AFM_EVENT) {
	pfr_manifest->image_type = AFM_TYPE;
	...
} else if (EventData->image == AFM_EVENT3) {
	LOG_INF("Image Type: internal AFM");
}
#endif
#if defined(CONFIG_INTEL_PFR_CPLD_UPDATE)
else if (EventData->image == CPLD_EVENT) {
	pfr_manifest->image_type = CPLD_TYPE;
	...
}
#endif
else {
	return Failure;
}
```

### 这一层的作用

它相当于给后续恢复逻辑“选目标”：

- 恢复 BMC
- 恢复 PCH
- 恢复 AFM
- 恢复 Intel CPLD

### 依赖的数据来源

对于 BMC / PCH / AFM，这些地址大多来自 UFM provision：

- `BMC_ACTIVE_PFM_OFFSET`
- `BMC_RECOVERY_REGION_OFFSET`
- `BMC_STAGING_REGION_OFFSET`
- `PCH_ACTIVE_PFM_OFFSET`
- `PCH_RECOVERY_REGION_OFFSET`
- `PCH_STAGING_REGION_OFFSET`
- `AFM_STAGING_REGION_OFFSET`

这些布局定义在：

```18:42:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_provision.h
enum {
	UFM_STATUS,
	ROOT_KEY_HASH = 0x004,
	PCH_ACTIVE_PFM_OFFSET = 0x034,
	PCH_RECOVERY_REGION_OFFSET = 0x038,
	PCH_STAGING_REGION_OFFSET = 0x03c,
	BMC_ACTIVE_PFM_OFFSET = 0x040,
	BMC_RECOVERY_REGION_OFFSET = 0x044,
	BMC_STAGING_REGION_OFFSET = 0x048,
	...
	AFM_STAGING_REGION_OFFSET = 0x154,
};
```

---

## 6. 第二层分支：先看 Recovery 区是否完好

`recover_image()` 的第一大判断是：

```107:165:aspeed-zephyr-project/apps/aspeed-pfr/src/pfr/pfr_recovery.c
if (ActiveObjectData->RecoveryImageStatus != Success) {
	status = pfr_manifest->update_fw->base->verify((struct firmware_image *)pfr_manifest, NULL);
	...
}
```

也就是说：

- 如果 **Recovery 区本身已经坏了**
- 先尝试从 staging 修 recovery

这里调用的是：

- `pfr_manifest->update_fw->base->verify(...)`
- 在 Intel PFR 下会落到 `intel_pfr_update_verify()`
- 再进入 `pfr_staging_verify()`

调用链如下：

```mermaid
flowchart LR
    A[recover_image]
    --> B[pfr_manifest->update_fw->base->verify]
    --> C[intel_pfr_update_verify]
    --> D[pfr_staging_verify]
```

---

## 7. `pfr_staging_verify()` 做了什么

`pfr_staging_verify()` 位于 `intel_pfr_update.c`，它负责验证 staging 区胶囊是否合法。

核心动作：

1. 根据 image type 找到 staging 地址
2. 读取 capsule `pc_type`
3. 校验 capsule 类型是否与当前 update intent 匹配
4. 校验 capsule 签名
5. 校验 PFM 签名
6. 对 PCH 额外校验 FVM/FVMS

关键片段：

```40:178:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_update.c
int pfr_staging_verify(struct pfr_manifest *manifest)
{
	...
	LOG_INF("Verifying capsule signature, address=0x%08x", manifest->address);
	...
	status = manifest->base->verify((struct manifest *)manifest, ...);
	...
	LOG_INF("Verifying PFM signature, address=0x%08x", manifest->address);
	status = manifest->base->verify((struct manifest *)manifest, ...);
	...
	if (status == Success)
		LOG_INF("Staging area verification successful");
}
```

如果 staging verify 失败，`recover_image()` 会继续根据 active / recovery 状态再决定下一步。

---

## 8. Recovery 区损坏时的分支矩阵

Recovery 区坏掉时，`recover_image()` 的逻辑可以拆成 4 类。

## 8.1 情况 A：Recovery 坏，staging 也坏，active 也坏

对应条件：

- `RecoveryImageStatus != Success`
- `staging verify != Success`
- `ActiveImageStatus != Success`

分支代码：

```111:128:aspeed-zephyr-project/apps/aspeed-pfr/src/pfr/pfr_recovery.c
if (ActiveObjectData->ActiveImageStatus != Success) {
	...
	if (pfr_manifest->image_type == PCH_TYPE) {
		status = pfr_staging_pch_staging(pfr_manifest);
		if (status != Success)
			return Failure;
	} else
		return Failure;
}
```

### 结果

- **BMC / AFM / CPLD**：直接 `Failure`
- **PCH**：还有一个特殊兜底，尝试 `pfr_staging_pch_staging()`

### `pfr_staging_pch_staging()` 的作用

它会把 **BMC staging 里的 PCH capsule** 复制到 **PCH staging**，用于 PCH 特殊更新场景。

这说明：

- PCH 的恢复链路比 BMC 多一个“从 BMC 帮 PCH 转运 staging”的分支

---

## 8.2 情况 B：Recovery 坏，staging 也坏，但 active 还好

对应条件：

- `RecoveryImageStatus != Success`
- `staging verify != Success`
- `ActiveImageStatus == Success`

分支代码：

```129:147:aspeed-zephyr-project/apps/aspeed-pfr/src/pfr/pfr_recovery.c
else {
	ActiveObjectData->RestrictActiveUpdate = 1;
	return VerifyActive;
}
```

### 含义

这时系统认为：

- active 还能跑
- 但 recovery 和 staging 都不可信

所以它不会立刻把 active 判死，而是：

- 置 `RestrictActiveUpdate = 1`
- 返回 `VerifyActive`

### 结果

后续让状态机重新验证 active，并限制 active update。

---

## 8.3 情况 C：Recovery 坏，staging 好，active 好

对应条件：

- `RecoveryImageStatus != Success`
- `staging verify == Success`
- `ActiveImageStatus == Success`

这时还要继续检查：

- staging 和 active 是否其实是同一个版本

调用：

```144:147:aspeed-zephyr-project/apps/aspeed-pfr/src/pfr/pfr_recovery.c
status = does_staged_fw_image_match_active_fw_image(pfr_manifest);
if (status != Success) {
	ActiveObjectData->RestrictActiveUpdate = 1;
	return VerifyActive;
}
```

### `does_staged_fw_image_match_active_fw_image()` 的作用

它不是比对整镜像，而是对比：

- active PFM 的 hash
- staging PFM 的 hash

如果 hash 一致，就认为 staging 与 active 是同一固件版本。

关键代码：

```52:189:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_recovery.c
int does_staged_fw_image_match_active_fw_image(struct pfr_manifest *manifest)
{
	...
	if (memcmp(act_pfm_hash, staging_pfm_hash, digest_length)) {
		LOG_ERR("Staged firmware does not match active firmware");
		return Failure;
	}
	...
	return Success;
}
```

### 如果匹配

就执行：

- `pfr_recover_recovery_region(...)`

也就是：

- staging -> recovery

然后：

- `RecoveryImageStatus = Success`
- 返回 `VerifyRecovery`

---

## 8.4 情况 D：Recovery 坏，staging 好，active 也坏

对应条件：

- `RecoveryImageStatus != Success`
- `staging verify == Success`
- `ActiveImageStatus != Success`

这时直接执行：

```151:164:aspeed-zephyr-project/apps/aspeed-pfr/src/pfr/pfr_recovery.c
status = pfr_recover_recovery_region(
		pfr_manifest->image_type,
		pfr_manifest->address,
		pfr_manifest->recovery_address);
...
ActiveObjectData->RecoveryImageStatus = Success;
return VerifyRecovery;
```

### 含义

先把 recovery 区修好，再让状态机重新进入验证路径，后续再看是否需要 recovery -> active。

---

## 9. 第三层分支：如果 Recovery 已经好，再修 Active

如果 `RecoveryImageStatus == Success`，则继续判断：

```167:179:aspeed-zephyr-project/apps/aspeed-pfr/src/pfr/pfr_recovery.c
if (ActiveObjectData->ActiveImageStatus != Success) {
	status = pfr_recover_active_region(pfr_manifest);
	if (status != Success)
		return Failure;

	ActiveObjectData->ActiveImageStatus = Success;
	return VerifyActive;
}
```

这条分支含义非常直接：

- recovery 区可信
- active 区损坏
- 就用 recovery 去修 active

也就是：

```text
recovery -> active
```

---

## 10. `pfr_recover_active_region()` 做了什么

这个函数在 `intel_pfr_recovery.c`，是 Intel PFR 的核心恢复动作之一。

它按 image type 分不同实现。

## 10.1 BMC / PCH 常规路径

对于 BMC/PCH：

1. 从 UFM 读取 recovery / staging / active_pfm 地址
2. 设置 `manifest->recovery_address / staging_address / active_pfm_addr`
3. 从 recovery 区读取 PFM block0，得到 `pc_length`
4. 调用 `decompress_capsule(manifest, ...)`

关键片段：

```192:339:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_recovery.c
int pfr_recover_active_region(struct pfr_manifest *manifest)
{
	...
	manifest->recovery_address = read_address;
	manifest->staging_address = staging_address;
	manifest->active_pfm_addr = act_pfm_offset;
	manifest->address = read_address;
	...
	if (decompress_capsule(manifest, DECOMPRESSION_STATIC_AND_DYNAMIC_REGIONS_MASK)) {
		LOG_ERR("Repair Failed");
		return Failure;
	}
	...
	return Success;
}
```

### 这一步的本质

对于 BMC/PCH，active 恢复不是简单 memcpy，而是：

- 解析 recovery capsule
- 按 PBC / 压缩规则把内容重新展开回 active 区

---

## 10.2 AFM 路径

AFM 的 active 恢复不走 `decompress_capsule()`。

而是：

- 直接根据 recovery AFM 的 `pc_length`
- 调 `update_afm(...)`

```227:253:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_recovery.c
else if (manifest->image_type == AFM_TYPE) {
	...
	if (update_afm(AFM_PART_ACT_1, manifest->address, manifest->pc_length))
		return Failure;
	...
	return Success;
}
```

---

## 10.3 Intel CPLD 路径

Intel CPLD 的 active 恢复也有独立路径：

1. 验证 recovery CFM
2. 擦除 CPLD active region
3. recovery CPLD -> active CPLD
4. 调 `update_cpld_image(manifest)`

```256:301:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_recovery.c
else if(manifest->image_type == CPLD_TYPE) {
	...
	if(manifest->pfr_authentication->cfms_verify(manifest)) {
		return Failure;
	}
	...
	if (pfr_spi_region_read_write_between_spi(ROT_EXT_CPLD_RC, 0,
				ROT_EXT_CPLD_ACT, 0, region_size)) {
		return Failure;
	}
	...
	if (update_cpld_image(manifest)) {
		return Failure;
	}
	return Success;
}
```

---

## 11. 第四层分支：Internal AFM 的专用恢复

如果：

- `ActiveImageStatus == Success`
- `RecoveryImageStatus == Success`
- 但 `InternalAFMStatus != Success`

还会额外走：

```181:190:aspeed-zephyr-project/apps/aspeed-pfr/src/pfr/pfr_recovery.c
if (ActiveObjectData->InternalAFMStatus != Success) {
	status = pfr_recover_internal_afm(pfr_manifest);
	if (status != Success)
		return Failure;
	ActiveObjectData->InternalAFMStatus = Success;
}
return Success;
```

`pfr_recover_internal_afm()` 位于 `intel_pfr_recovery.c`，会恢复：

- BMC internal AFM
- CPU0 internal AFM

---

## 12. `recover_image()` 的返回值语义

在当前实现里，最重要的 4 个返回值是：

| 返回值 | 含义 |
|---|---|
| `Failure` | 恢复动作失败，当前分支未修复成功 |
| `VerifyRecovery` | recovery 区被修复，后续应该重新验证 |
| `VerifyActive` | active 区被修复，或需回退到 active 验证 |
| `Success` | 当前恢复动作完成，无需额外标记 |

这些值定义在：

```11:14:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/common_smc.h
enum {
	Success,
	Failure,
	VerifyRecovery,
	VerifyActive,
	...
};
```

---

## 13. 返回值如何被状态机消费

状态机不会细分 `VerifyRecovery` 和 `VerifyActive` 到不同状态，而是把它们都当作“恢复已有结果，需要继续往下走”。

```928:1019:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
ret = recover_image(...);
...
if (ret == Success || ret == VerifyActive || ret == VerifyRecovery)
	recovery_done = 1;
...
if (recovery_done)
	GenerateStateMachineEvent(RECOVERY_DONE, data.ptr);
else
	GenerateStateMachineEvent(RECOVERY_FAILED, NULL);
```

然后在状态机表中：

- `FIRMWARE_RECOVERY + RECOVERY_DONE` -> `FIRMWARE_VERIFY`

也就是说：

```text
recover_image()
    -> Success / VerifyActive / VerifyRecovery
    -> RECOVERY_DONE
    -> 回到 FIRMWARE_VERIFY 重新验证
```

---

## 14. 完整调用关系图

```mermaid
flowchart TD
    A[AspeedStateMachine.c / do_recovery] --> B[recover_image<br/>pfr/pfr_recovery.c]

    B --> C1[按 EventData.image 选择 BMC/PCH/AFM/CPLD]
    C1 --> C2[设置 pfr_manifest 上下文]

    C2 --> D{RecoveryImageStatus != Success}
    D -->|是| E[pfr_manifest->update_fw->base->verify]
    E --> F[intel_pfr_update_verify<br/>intel_pfr_update.c]
    F --> G[pfr_staging_verify<br/>intel_pfr_update.c]

    G --> H{staging verify 成功?}
    H -->|否| I{ActiveImageStatus != Success?}
    I -->|是, PCH| J[pfr_staging_pch_staging<br/>intel_pfr_recovery.c]
    I -->|是, 非PCH| K[return Failure]
    I -->|否| L[RestrictActiveUpdate=1<br/>return VerifyActive]

    H -->|是| M{ActiveImageStatus == Success?}
    M -->|是| N[does_staged_fw_image_match_active_fw_image<br/>intel_pfr_recovery.c]
    N -->|不匹配| L
    N -->|匹配| O[pfr_recover_recovery_region<br/>pfr/pfr_recovery.c]
    M -->|否| O
    O --> P[RecoveryImageStatus = Success<br/>return VerifyRecovery]

    D -->|否| Q{ActiveImageStatus != Success}
    Q -->|是| R[pfr_recover_active_region<br/>intel_pfr_recovery.c]
    R --> S[ActiveImageStatus = Success<br/>return VerifyActive]
    Q -->|否| T{InternalAFMStatus != Success}
    T -->|是| U[pfr_recover_internal_afm<br/>intel_pfr_recovery.c]
    U --> V[return Success]
    T -->|否| V
```

---

## 15. 分支条件速查表

| 条件 | 进入分支 | 主要动作 | 返回 |
|---|---|---|---|
| `RecoveryImageStatus != Success` 且 staging 坏且 active 坏 | Recovery 修复失败路径 | 非 PCH 失败；PCH 尝试 `pfr_staging_pch_staging` | `Failure` 或继续 |
| `RecoveryImageStatus != Success` 且 staging 坏但 active 好 | Active 保留路径 | `RestrictActiveUpdate = 1` | `VerifyActive` |
| `RecoveryImageStatus != Success` 且 staging 好且 active 好且 staging=active | 重建 recovery | `staging -> recovery` | `VerifyRecovery` |
| `RecoveryImageStatus != Success` 且 staging 好且 active 坏 | 重建 recovery | `staging -> recovery` | `VerifyRecovery` |
| `RecoveryImageStatus == Success` 且 `ActiveImageStatus != Success` | 重建 active | `recovery -> active` | `VerifyActive` |
| `InternalAFMStatus != Success` | 内部 AFM 修复 | `pfr_recover_internal_afm` | `Success` |
| 其他都正常 | 不需要额外恢复 | 无 | `Success` |

---

## 16. 与 UFM provision 的关系

`recover_image()` 强依赖 provision 写入的 offset。

如果这些值不对，恢复逻辑会：

- 读错 PFM 地址
- 读错 staging 地址
- 读错 recovery 地址

然后表现成：

- verify 失败
- recover 失败
- staging/active hash 对不上

最关键的 UFM 项包括：

- `BMC_ACTIVE_PFM_OFFSET`
- `BMC_RECOVERY_REGION_OFFSET`
- `BMC_STAGING_REGION_OFFSET`
- `PCH_ACTIVE_PFM_OFFSET`
- `PCH_RECOVERY_REGION_OFFSET`
- `PCH_STAGING_REGION_OFFSET`
- `AFM_STAGING_REGION_OFFSET`

所以如果要调 Intel recovery，**先确认 provision 数据，再看 recovery 代码**。

---

## 17. 调试建议

排查 `recover_image()` 问题时，建议按下面顺序看：

1. 看 `EventData->image`
   - 当前恢复的是 BMC/PCH/AFM/CPLD 哪一个
2. 看 `AO_DATA`
   - `ActiveImageStatus`
   - `RecoveryImageStatus`
   - `InternalAFMStatus`
3. 看 UFM provision
   - active/recovery/staging offset 是否正确
4. 看 staging verify
   - `pfr_staging_verify()` 是否通过
5. 看恢复动作
   - `pfr_recover_recovery_region()`
   - `pfr_recover_active_region()`
6. 看状态机是否收到
   - `RECOVERY_DONE`
   - `RECOVERY_FAILED`

常见日志关键字：

- `PFR Staging Area Corrupted`
- `Staged firmware does not match active firmware`
- `Recovery region update completed`
- `Firmware recovery completed`
- `Repair success`

---

## 18. 总结

从 `recover_image()` 作为入口看，Intel PFR 恢复逻辑可以总结为：

1. 先确定恢复目标是谁：BMC / PCH / AFM / CPLD
2. 优先保证 recovery 区可信
3. recovery 区可信后，再修 active 区
4. 某些路径（AFM/CPLD）有专用恢复实现
5. 返回值不是“结束状态”，而是给状态机的下一步提示
6. 状态机最终会重新回到 `FIRMWARE_VERIFY` 做闭环验证

所以它不是“复制一份镜像就完了”，而是一个完整的：

```text
识别损坏区域
-> 校验 staging
-> 修 recovery
-> 修 active
-> 回到 verify
```

的恢复闭环。

