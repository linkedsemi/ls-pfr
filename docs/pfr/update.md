# Update 流程梳理（以 `handle_update_at_reset` 为入口）

## 目的

本文聚焦三个问题：

- `handle_update_at_reset()` 是什么角色
- 它和 `do_update()` / `handle_update_requested()` 怎么关联
- 整个 firmware update（active/recovery）是怎样闭环的

主要参考：

- `apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c`
- `apps/aspeed-pfr/src/intel_pfr/intel_pfr_update.c`
- `apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.h`

---

## 1. 先说结论：两条更新路径

当前实现里，`UPDATE_REQUESTED` 在 `RUNTIME` 有两种处理方式：

1. **Update-at-reset（延后执行）**

- 条件：`UpdateAtReset` 位置 1  
- 行为：只执行 `handle_update_at_reset()`，把更新目标记录到 UFM `UPDATE_STATUS`，不立刻进入 `FIRMWARE_UPDATE`

1. **Immediate update（立即执行）**

- 条件：`UpdateAtReset` 位为 0  
- 行为：状态机跳到 `FIRMWARE_UPDATE`，执行 `do_update()` -> `handle_update_requested()`

对应状态机逻辑：

```2235:2248:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
case UPDATE_REQUESTED:
	...
	if (fifo_in->data.bit8[1] & PchBmcHROTActiveAndRecoveryUpdate) {
		if (fifo_in->data.bit8[1] & UpdateAtReset) {
			/* Update at reset, just set the status and don't go Tmin1 */
			run_state = true;
		} else {
			/* Immediate update */
			next_state = &state_table[FIRMWARE_UPDATE];
		}
	}
```

---

## 2. `handle_update_at_reset()` 入口职责

函数位置：

- `apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c`

入口关系：

```text
RUNTIME + UPDATE_REQUESTED + UpdateAtReset=1
    -> do_runtime()
    -> handle_update_at_reset()
```

`do_runtime()` 里直接调用：

```2044:2046:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
case UPDATE_REQUESTED:
	handle_update_at_reset(o);
	break;
```

---

## 3. `handle_update_at_reset()` 做了什么

核心逻辑可以概括为：**解析 intent -> 落 UFM 状态 -> 等后续 reset/boot 流程消费**。

### 3.1 校验来源与 intent 类型

- `PchUpdateIntent`：要求 intent 合法（`PchActiveRecoveryDynamicUpdateAtReset`）
- `BmcUpdateIntent`：默认走 BMC 类型 update-at-reset

### 3.2 清空旧状态，写入新目标

它会先读 `UPDATE_STATUS_UFM`，再调用 `init_cpld_region_update_status()` 清空旧标志，然后按 bit 位写入：

- `PchActiveUpdate` / `PchRecoveryUpdate`
- `BmcActiveUpdate` / `BmcRecoveryUpdate`
- `HROTActiveUpdate`（ROT active）
- 同时保留 `DynamicUpdate` 位（如果有）

最后 `ufm_write(UPDATE_STATUS_UFM, UPDATE_STATUS_ADDRESS, ...)`。

关键代码：

```1974:2026:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
void handle_update_at_reset(void *o)
{
	...
	ufm_read(UPDATE_STATUS_UFM, UPDATE_STATUS_ADDRESS, ...);
	init_cpld_region_update_status(&cpld_update_status);
	...
	if (evt_ctx->data.bit8[1] & PchActiveUpdate) { ... }
	if (evt_ctx->data.bit8[1] & PchRecoveryUpdate) { ... }
	if (evt_ctx->data.bit8[1] & HROTActiveUpdate) { ... }
	if (evt_ctx->data.bit8[1] & BmcActiveUpdate) { ... }
	if (evt_ctx->data.bit8[1] & BmcRecoveryUpdate) { ... }
	...
	ufm_write(UPDATE_STATUS_UFM, UPDATE_STATUS_ADDRESS, ...);
}
```

### 3.3 重点理解

`handle_update_at_reset()` **不执行镜像解包、不写 active/recovery flash**。  
它只是“登记任务”。

---

## 4. `handle_update_at_reset` 与 `do_update` 的关联

两者关系不是“直接函数调用”，而是通过 **状态机 + UFM 状态** 关联。

### 4.1 关联方式

1. `handle_update_at_reset()` 把待更新区域记到 `UPDATE_STATUS_UFM`
2. 后续在 reset/boot 后进入验证与更新流程时，状态机会根据事件切入 `FIRMWARE_UPDATE`
3. `FIRMWARE_UPDATE` 状态调用 `do_update()`
4. `do_update()` 再调用 `hdandle_update_requeste()` 执行真实更新

`do_update()` 本体：

```2053:2057:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
void do_update(void *o)
{
	LOG_DBG("Start");
	handle_update_requested(o);
	LOG_DBG("End");
}
```

---

## 5. `handle_update_requested()`（真实更新调度器）

函数位置：

- `apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c`

它是 firmware update 的总调度入口，主要做：

1. 解析 update intent（`PchUpdateIntent/BmcUpdateIntent/BmcUpdateIntent2`）
2. 构造 `update_region` 位图（BMC/PCH/HROT/AFM/CPLD）
3. 根据每个 region 选择 `image_type` 与 `ao_data_wrap`
4. 处理 recovery pending（`handle_recovery_requested()`）
5. 调 `update_firmware_image(...)` 执行具体更新
6. 汇总结果，发 `UPDATE_DONE` 或 `UPDATE_FAILED`
7. 回写 `UPDATE_STATUS_UFM`

入口代码：

```1522:1539:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
void handle_update_requested(void *o)
{
	...
	update_region = evt_ctx->data.bit8[1] & PchBmcHROTActiveAndRecoveryUpdate;
	ufm_read(UPDATE_STATUS_UFM, UPDATE_STATUS_ADDRESS, ...);
	memcpy(&cpld_update_status, &cached_status, sizeof(CPLD_STATUS));
```

---

## 6. `update_firmware_image()`（具体执行层）

位置：

- `apps/aspeed-pfr/src/intel_pfr/intel_pfr_update.c`

这个函数是单区域更新执行器，核心步骤如下：

1. 根据 `image_type` 定位 staging/active/recovery 地址
2. `check_rot_capsule_type()` 识别 capsule 类型（普通更新、key cancellation、decommission 等）
3. 必要时处理 BMC->PCH staging 搬运
4. staging 验签：`pfr_manifest->update_fw->base->verify(...)`
5. SVN anti-rollback 校验
6. 按 `flash_select` 分两条路径：
  - `PRIMARY_FLASH_REGION`：active 更新（`decompress_capsule`）
  - `SECONDARY_FLASH_REGION`：recovery 更新（`update_recovery_region`）

关键片段：

```696:716:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_update.c
int update_firmware_image(uint32_t image_type, void *AoData, void *EventContext, ...)
{
	...
	pfr_manifest->state = FIRMWARE_UPDATE;
	pfr_manifest->image_type = image_type;
	pfr_manifest->flash_id = flash_select;
```

```852:867:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_update.c
LOG_INF("Staging Area verification");
status = pfr_manifest->update_fw->base->verify((struct firmware_image *)pfr_manifest, NULL);
if (status != Success) {
	...
	return Failure;
}
```

```892:919:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_update.c
if (flash_select == PRIMARY_FLASH_REGION) {
	/* Active Region Update */
	...
	if (decompress_capsule(pfr_manifest, decomp_event)) {
		...
		return Failure;
	}
}
```

```920:961:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_update.c
else {
	/* Recovery Region Update */
	...
	status = update_recovery_region(...);
	...
	return status;
}
```

---

## 7. 全流程图（从 `handle_update_at_reset` 到完整更新）

```mermaid
flowchart TD
    A[RUNTIME 收到 UPDATE_REQUESTED] --> B{UpdateAtReset 位?}

    B -->|是| C[do_runtime -> handle_update_at_reset]
    C --> D[写 UPDATE_STATUS_UFM<br/>登记 Active/Recovery 目标]
    D --> E[等待后续 reset/boot 触发更新流程]

    B -->|否| F[状态切到 FIRMWARE_UPDATE]
    E --> F

    F --> G[do_update]
    G --> H[handle_update_requested]
    H --> I[按 intent 拆 region:BMC/PCH/HROT/AFM/CPLD]
    I --> J[必要时 handle_recovery_requested]
    J --> K[update_firmware_image]
    K --> L{PRIMARY 还是 SECONDARY}
    L -->|PRIMARY| M[active更新: verify + SVN + decompress_capsule]
    L -->|SECONDARY| N[recovery更新: verify + SVN + update_recovery_region]
    M --> O{全部区域成功?}
    N --> O
    O -->|是| P[Generate UPDATE_DONE]
    O -->|否| Q[Generate UPDATE_FAILED]
    P --> R[FIRMWARE_VERIFY 或 SYSTEM_REBOOT]
    Q --> S[FIRMWARE_VERIFY]
```



---

## 8. 状态机事件收敛（更新完成后）

当状态机处于 `FIRMWARE_UPDATE`：

- `UPDATE_DONE`：
  - 若是 `BmcUpdateIntent` 且处理了 `HROTActiveUpdate` -> `SYSTEM_REBOOT`
  - 否则 -> `FIRMWARE_VERIFY`
- `UPDATE_FAILED` -> `FIRMWARE_VERIFY`

代码：

```2207:2222:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
} else if (current_state == &state_table[FIRMWARE_UPDATE]) {
	switch (fifo_in->event) {
	case UPDATE_DONE:
		...
		if (fifo_in->data.bit8[0] == BmcUpdateIntent && fifo_in->data.bit8[3] & HROTActiveUpdate)
			next_state = &state_table[SYSTEM_REBOOT];
		else
			next_state = &state_table[FIRMWARE_VERIFY];
		break;
	case UPDATE_FAILED:
		next_state = &state_table[FIRMWARE_VERIFY];
		break;
```

---

## 9. 分支条件速查（什么时候进哪条路）

1. **仅记录，不立即升级**
  - `RUNTIME + UPDATE_REQUESTED + UpdateAtReset=1`
  - 执行 `handle_update_at_reset()`
2. **立即进入升级状态**
  - `RUNTIME + UPDATE_REQUESTED + UpdateAtReset=0`
  - 进入 `FIRMWARE_UPDATE` -> `do_update()`
3. **active 更新路径**
  - `evt_ctx_wrap.flash = PRIMARY_FLASH_REGION`
  - `decompress_capsule(...)`
4. **recovery 更新路径**
  - `evt_ctx_wrap.flash = SECONDARY_FLASH_REGION`
  - `update_recovery_region(...)`
5. **PCH 从 BMC staging 搬运场景**
  - `cpld_update_status.BmcToPchStatus == 1`
  - 走 `pfr_staging_pch_staging(...)`
6. **拒绝 active 更新**
  - `ActiveObjectData->RestrictActiveUpdate == 1`
  - 返回失败并记录 `UPD_NOT_ALLOWED`

---

## 10. 调试建议（最短路径）

按这个顺序看日志最省时间：

1. `RUNTIME` 是否收到 `UPDATE_REQUESTED`
2. `UpdateAtReset` 位是否置位（决定走 `handle_update_at_reset` 还是 `do_update`）
3. `FIRMWARE_UPDATE Event Data` 是否出现
4. `Staging Area verification` 是否通过
5. 是否命中 `Anti rollback` / `Restrict Active Update`
6. 最终是否发出 `UPDATE_DONE` 或 `UPDATE_FAILED`

---

## 11. 一句话总结

`handle_update_at_reset()` 是“**登记更新任务到 UFM**”的入口，`do_update()` 是“**执行更新任务**”的入口；两者通过状态机事件和 `UPDATE_STATUS_UFM` 状态衔接，最终完成 active/recovery 更新并回到 `FIRMWARE_VERIFY`（或需要时重启）。  