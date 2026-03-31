# Seamless Update 流程梳理

## 目的

本文从两个父入口函数展开：

- `do_seamless_update()`
- `do_seamless_verify()`

重点说明：

- 无缝升级在状态机中的进入条件
- 两个入口各自调用链、关键函数和分支条件
- 成功/失败后状态机如何跳转
- 与 Mailbox ACK、SPI MUX、镜像认证之间的关系

---

## 1. 状态机入口总览

`SEAMLESS_UPDATE` / `SEAMLESS_VERIFY` 仅在 `CONFIG_SEAMLESS_UPDATE` 使能时存在。

状态定义见：

- `apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.h`
- `apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c`

核心状态：

- `RUNTIME`
- `SEAMLESS_UPDATE`
- `SEAMLESS_VERIFY`

核心事件：

- `UPDATE_INTENT_2_REQUESTED`
- `SEAMLESS_UPDATE_DONE`
- `SEAMLESS_UPDATE_FAILED`
- `SEAMLESS_VERIFY_DONE`
- `SEAMLESS_VERIFY_FAILED`

### 1.1 进入条件（从 RUNTIME）

在 `RUNTIME` 状态收到 `UPDATE_INTENT_2_REQUESTED` 后：

- 如果 `bit8[1]` 带 `SeamlessUpdate` 位，则切到 `SEAMLESS_UPDATE`

对应代码：

```2270:2282:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
case UPDATE_INTENT_2_REQUESTED:
	...
#if defined(CONFIG_SEAMLESS_UPDATE)
	else if (fifo_in->data.bit8[1] & SeamlessUpdate)
		next_state = &state_table[SEAMLESS_UPDATE];
#endif
```

### 1.2 状态跳转图

```mermaid
flowchart TD
    A[RUNTIME] -->|UPDATE_INTENT_2_REQUESTED & SeamlessUpdate| B[SEAMLESS_UPDATE]
    B -->|SEAMLESS_UPDATE_DONE| C[SEAMLESS_VERIFY]
    B -->|SEAMLESS_UPDATE_FAILED| A
    C -->|SEAMLESS_VERIFY_DONE| A
    C -->|SEAMLESS_VERIFY_FAILED| A
```

---

## 2. 父入口一：`do_seamless_update()`

函数很薄，只做转发：

```2060:2066:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
void do_seamless_update(void *o)
{
	LOG_DBG("Start");
	handle_seamless_update_requested(o);
	LOG_DBG("End");
}
```

真正逻辑在 `handle_seamless_update_requested()`。

---

## 3. `handle_seamless_update_requested()` 详细流程

位置：

- `apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c`

### 3.1 输入与预处理

关键输入来自 `evt_ctx->data.bit8[]`：

- `bit8[0]`：intent 来源（`PchUpdateIntent2` / `BmcUpdateIntent2`）
- `bit8[1]`：intent bitmask（含 `SeamlessUpdate`）

初始化：

- `update_region = evt_ctx->data.bit8[1] & 0x3f`
- `pfr_manifest->update_intent2 = 0`

然后按 `bit8[0]` 分支：

1) `PchUpdateIntent2`  
- 若 `bit8[1] & BIT(0)`，保留 `SeamlessUpdate` 位并记录到 `update_intent2`

2) `BmcUpdateIntent2`  
- 同样判断 `BIT(0)`  
- 另外会把 `cpld_update_status.BmcToPchStatus` 写成 `1`（写回 UFM）  
- 表示后续可能需要把 BMC staging 中的 PCH capsule 搬运到 PCH staging

对应代码：

```1760:1774:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
switch (evt_ctx->data.bit8[0]) {
	case PchUpdateIntent2:
		...
		break;
	case BmcUpdateIntent2:
		...
		cpld_update_status.BmcToPchStatus = 1;
		ufm_write(...);
		break;
	default:
		break;
}
```

### 3.2 选择升级目标并调用执行函数

当前实现只支持 PCH seamless：

- 命中 `update_region & SeamlessUpdate`
- 设置 `evt_ctx_wrap.operation = SEAMLESS_UPDATE_OP`
- `SetPlatformState(PCH_SEAMLESS_UPDATE)`
- `image_type = PCH_TYPE`

然后调用：

- `perform_seamless_update(image_type, ao_data_wrap, &evt_ctx_wrap)`

并根据返回值发事件：

- 成功 -> `SEAMLESS_UPDATE_DONE`
- 失败 -> `SEAMLESS_UPDATE_FAILED`

对应代码：

```1783:1804:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
while (update_region) {
	...
	if (update_region & SeamlessUpdate) {
		evt_ctx_wrap.operation = SEAMLESS_UPDATE_OP;
		SetPlatformState(PCH_SEAMLESS_UPDATE);
		image_type = PCH_TYPE;
		...
	}

	if (evt_ctx_wrap.operation == SEAMLESS_UPDATE_OP) {
		ret = perform_seamless_update(image_type, ao_data_wrap, &evt_ctx_wrap);
		SetPlatformState(PCH_SEAMLESS_UPDATE_DONE);
		if (ret != Success)
			GenerateStateMachineEvent(SEAMLESS_UPDATE_FAILED, ...);
		else
			GenerateStateMachineEvent(SEAMLESS_UPDATE_DONE, ...);
	}
}
```

---

## 4. `perform_seamless_update()` 详细流程

位置：

- `apps/aspeed-pfr/src/intel_pfr/intel_pfr_update.c`

这是 seamless 真正执行体。

### 4.1 入口约束

函数开头直接限制：

- 仅支持 `image_type == PCH_TYPE`
- 否则 `return Failure`

```986:989:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_update.c
// Currently, only support pch seamless update.
if (image_type != PCH_TYPE) {
	return Failure;
}
```

### 4.2 初始化上下文

从 UFM 读取：

- `PCH_STAGING_REGION_OFFSET` -> `source_address`
- `PCH_ACTIVE_PFM_OFFSET` -> `act_pfm_offset`

并设置 `pfr_manifest`：

- `state = SEAMLESS_UPDATE`
- `image_type = PCH_TYPE`
- `staging_address = source_address`
- `active_pfm_addr = act_pfm_offset`

### 4.3 切 PCH SPI MUX 给 ROT

先把 PCH SPI 控制权切到 ROT，以便执行读写与校验：

```1011:1015:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_update.c
switch_spim_mux(PCH_SPI_MONITOR, SPIM_EXT_MUX_ROT);
#if defined(CONFIG_CPU_DUAL_FLASH)
switch_spim_mux(PCH_SPI_MONITOR_2, SPIM_EXT_MUX_ROT);
#endif
```

### 4.4 关键分支：`BmcToPchStatus`

如果 `cpld_update_status.BmcToPchStatus == 1`，走“BMC 代转运”分支：

1. 清掉 `BmcToPchStatus` 并写回 UFM  
2. 读取 `BMC_STAGING_REGION_OFFSET`  
3. 切 BMC SPI MUX 给 ROT  
4. 检查 BMC staging capsule 类型：
   - 若是 Key Cancellation：`ast1060_update(...)`
   - 否则：调用 `pfr_staging_pch_staging(...)`，把 BMC staging 的 PCH capsule 复制到 PCH staging  
5. 释放 BMC SPI MUX

如果 `BmcToPchStatus != 1`：

- 直接检查当前 staging capsule 类型
- 若为 Key Cancellation，执行 `ast1060_update(...)` 后返回

### 4.5 staging 校验 + 解包写入（无缝升级核心）

后续主路径：

1. `pfr_manifest->address = source_address`
2. 调 `pfr_manifest->update_fw->base->verify(...)` 做 staging 验证
3. 成功后调用 `decompress_fv_capsule(pfr_manifest)` 解包并更新目标 FV

对应代码：

```1072:1085:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_update.c
pfr_manifest->address = source_address;
LOG_INF("Staging Area verification");
status = pfr_manifest->update_fw->base->verify((struct firmware_image *)pfr_manifest, NULL);
if (status != Success) {
	...
}

LOG_INF("Decompressing seamless capsule");
status = decompress_fv_capsule(pfr_manifest);
if (status != Success)
	LOG_ERR("Failed to decompress seamless capsule");
```

这里 `verify()` 最终会进入 `pfr_staging_verify()`，在 `manifest->state == SEAMLESS_UPDATE` 条件下，对 PCH 会走 `fvm_verify` 路径（而不是普通 `fvms_verify` 路径）。

### 4.6 ACK 监控与超时防护

升级完成后检查 BMC intent2 的 ACK 位：

- 若 `GetBmcUpdateIntent2() & SeamlessUpdateAck` 仍为 1
- 启动 BMC timer（30s）等待 ACK 清除

对应代码：

```1087:1092:aspeed-zephyr-project/apps/aspeed-pfr/src/intel_pfr/intel_pfr_update.c
if (GetBmcUpdateIntent2() & SeamlessUpdateAck)
	pfr_start_timer(BMC_TIMER, 30000);
```

与 mailbox 侧联动逻辑：

- 在 `Smbus_mailbox.c` 收到 BMC Update Intent2 时会处理 ACK 位
- ACK 清除后会停止 timer；否则超时会触发保护动作（日志中注明可能执行 BMC reset）

---

## 5. 父入口二：`do_seamless_verify()`

同样是薄封装：

```2068:2073:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
void do_seamless_verify(void *o)
{
	LOG_DBG("Start");
	handle_seamless_update_verification(o);
	LOG_DBG("End");
}
```

真正验证流程在 `handle_seamless_update_verification()`。

---

## 6. `handle_seamless_update_verification()` 详细流程

位置：

- `apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c`

### 6.1 固定构造验证上下文

函数内部固定验证 PCH active：

- `evt_wrap.image = PCH_EVENT`
- `evt_wrap.operation = VERIFY_ACTIVE`
- `evt_wrap.flash = PRIMARY_FLASH_REGION`

### 6.2 切 PCH SPI MUX 给 ROT并认证

流程：

1. `switch_spim_mux(..., SPIM_EXT_MUX_ROT)`  
2. 调 `authentication_image(NULL, &evt_wrap)` 对 host active 认证  
3. 认证成功：应用 SPI 保护 `apply_pfm_protection(PCH_SPI)` 并发 `SEAMLESS_VERIFY_DONE`  
4. 认证失败：记录 `SEAMLESS_AUTH_FAILED_AFTER_UPDATE` 并发 `SEAMLESS_VERIFY_FAILED`  
5. 最后把 PCH SPI MUX 切回 PCH/BMC

对应代码：

```1815:1844:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
evt_wrap.image = PCH_EVENT;
evt_wrap.operation = VERIFY_ACTIVE;
evt_wrap.flash = PRIMARY_FLASH_REGION;
...
ret = authentication_image(NULL, &evt_wrap);
...
if (ret == 0) {
	apply_pfm_protection(PCH_SPI);
	GenerateStateMachineEvent(SEAMLESS_VERIFY_DONE, NULL);
}
else {
	LogUpdateFailure(SEAMLESS_AUTH_FAILED_AFTER_UPDATE, 0);
	GenerateStateMachineEvent(SEAMLESS_VERIFY_FAILED, NULL);
}
...
switch_spim_mux(PCH_SPI_MONITOR, SPIM_EXT_MUX_BMC_PCH);
```

---

## 7. 两个父入口的调用关系图

```mermaid
flowchart TD
    A[SEAMLESS_UPDATE state] --> B[do_seamless_update]
    B --> C[handle_seamless_update_requested]
    C --> D[perform_seamless_update<br/>intel_pfr_update.c]
    D --> E{返回值}
    E -->|Success| F[Generate SEAMLESS_UPDATE_DONE]
    E -->|Failure| G[Generate SEAMLESS_UPDATE_FAILED]

    F --> H[SEAMLESS_VERIFY state]
    H --> I[do_seamless_verify]
    I --> J[handle_seamless_update_verification]
    J --> K[authentication_image]
    K --> L{认证结果}
    L -->|成功| M[apply_pfm_protection + SEAMLESS_VERIFY_DONE]
    L -->|失败| N[LogUpdateFailure + SEAMLESS_VERIFY_FAILED]
    M --> O[RUNTIME]
    N --> O
    G --> O
```

---

## 8. `do_seamless_update` 分支流程图（细化）

```mermaid
flowchart TD
    A[do_seamless_update] --> B[handle_seamless_update_requested]
    B --> C{intent2 来源?}
    C -->|PchUpdateIntent2| D[检查 BIT0/SeamlessUpdate]
    C -->|BmcUpdateIntent2| E[检查 BIT0 + BmcToPchStatus=1]
    C -->|其他| F[无有效目标]

    D --> G{update_region 含 SeamlessUpdate?}
    E --> G
    G -->|否| F
    G -->|是| H[operation=SEAMLESS_UPDATE_OP,image=PCH]
    H --> I[SetPlatformState PCH_SEAMLESS_UPDATE]
    I --> J[perform_seamless_update]
    J --> K[SetPlatformState PCH_SEAMLESS_UPDATE_DONE]
    K --> L{ret==Success?}
    L -->|是| M[Generate SEAMLESS_UPDATE_DONE]
    L -->|否| N[Generate SEAMLESS_UPDATE_FAILED]
```

---

## 9. `do_seamless_verify` 分支流程图（细化）

```mermaid
flowchart TD
    A[do_seamless_verify] --> B[handle_seamless_update_verification]
    B --> C[构造 evt_wrap: PCH_EVENT + VERIFY_ACTIVE]
    C --> D[切 PCH SPI MUX -> ROT]
    D --> E[authentication_image]
    E --> F{ret == 0?}
    F -->|是| G[apply_pfm_protection PCH_SPI]
    G --> H[Generate SEAMLESS_VERIFY_DONE]
    F -->|否| I[LogUpdateFailure SEAMLESS_AUTH_FAILED_AFTER_UPDATE]
    I --> J[Generate SEAMLESS_VERIFY_FAILED]
    H --> K[切 PCH SPI MUX -> BMC/PCH]
    J --> K
```

---

## 10. 状态机如何处理 seamless 事件

`SEAMLESS_UPDATE` 状态：

- `SEAMLESS_UPDATE_DONE` -> `SEAMLESS_VERIFY`
- `SEAMLESS_UPDATE_FAILED` -> `RUNTIME`（跳过 verify，等待下次启动流程恢复）

`SEAMLESS_VERIFY` 状态：

- `SEAMLESS_VERIFY_DONE` -> `RUNTIME`
- `SEAMLESS_VERIFY_FAILED` -> `RUNTIME`

对应代码：

```2377:2399:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
else if (current_state == &state_table[SEAMLESS_UPDATE]) {
	switch (fifo_in->event) {
		case SEAMLESS_UPDATE_DONE:
			next_state = &state_table[SEAMLESS_VERIFY];
			break;
		case SEAMLESS_UPDATE_FAILED:
			next_state = &state_table[RUNTIME];
			break;
	}
} else if (current_state == &state_table[SEAMLESS_VERIFY]) {
	switch (fifo_in->event) {
		case SEAMLESS_VERIFY_DONE:
		case SEAMLESS_VERIFY_FAILED:
			next_state = &state_table[RUNTIME];
			break;
	}
}
```

---

## 11. 关键“进入什么分支”的条件清单

1. **从 RUNTIME 进入 SEAMLESS_UPDATE**
   - 事件是 `UPDATE_INTENT_2_REQUESTED`
   - `data.bit8[1]` 含 `SeamlessUpdate`

2. **`handle_seamless_update_requested` 是否真的执行 update**
   - `update_region & SeamlessUpdate` 必须成立

3. **`perform_seamless_update` 的第一道门**
   - `image_type` 必须是 `PCH_TYPE`

4. **是否走 BMC->PCH 搬运分支**
   - `cpld_update_status.BmcToPchStatus == 1`

5. **是否触发 Key Cancellation 快速路径**
   - `check_rot_capsule_type(...) == KEY_CANCELLATION_CAPSULE`

6. **是否进入解包写入**
   - staging verify 成功，才会 `decompress_fv_capsule(...)`

7. **verify 阶段成功/失败**
   - `authentication_image(...) == 0` -> `SEAMLESS_VERIFY_DONE`
   - 否则 `SEAMLESS_VERIFY_FAILED`

---

## 12. 调试建议（按函数入口）

### A. 调 `do_seamless_update()` 时重点看

- `SEAMLESS_UPDATE Event Data xx xx`
- `PCH Seamless Update in Progress`
- `Staging Area verification`
- `Decompressing seamless capsule`
- `Seamless update completed`

如果失败，优先定位：

- `BmcToPchStatus` 是否被正确置位/清位
- `PCH_STAGING_REGION_OFFSET` / `BMC_STAGING_REGION_OFFSET` 是否正确
- capsule `pc_type` 是否符合 seamless 预期
- SPI MUX 是否在异常路径被正确释放

### B. 调 `do_seamless_verify()` 时重点看

- `authentication_image host active return x`
- `Applying PCH SPI Region protection`
- `SEAMLESS_AUTH_FAILED_AFTER_UPDATE`

如果 verify 失败，通常要继续查：

- seamless 解包后的 active 区内容是否与签名链一致
- PFM/FVM 关联区域是否被正确更新

---

## 13. 一页版总结

无缝升级在这里是一个“两阶段”流程：

1) **SEAMLESS_UPDATE 阶段**
- 解析 intent2
- 执行 `perform_seamless_update`
- 做 staging verify + FV 解包更新
- 发 `SEAMLESS_UPDATE_DONE/FAILED`

2) **SEAMLESS_VERIFY 阶段**
- 对更新后的 PCH active 再做一次 `authentication_image`
- 成功则加保护并发 `SEAMLESS_VERIFY_DONE`
- 失败则记失败码并发 `SEAMLESS_VERIFY_FAILED`

最终无论 verify 成功或失败，状态机会回到 `RUNTIME`。

