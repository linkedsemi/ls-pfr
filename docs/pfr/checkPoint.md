# Checkpoint 机制说明

## 文档目的

本文档整理 `apps/aspeed-pfr` 中 checkpoint 机制的作用、触发路径、和 watchdog / recovery 的关系。

重点回答两个问题：

1. checkpoint 在代码里到底是干什么的
2. 如果没有及时发送 checkpoint，会有什么后果

主要参考代码：

- `apps/aspeed-pfr/src/Smbus_mailbox/Smbus_mailbox.h`
- `apps/aspeed-pfr/src/Smbus_mailbox/Smbus_mailbox.c`
- `apps/aspeed-pfr/src/watchdog_timer/wdt_handler.c`
- `apps/aspeed-pfr/src/watchdog_timer/wdt_utils.c`
- `apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c`

---

## 一句话总结

Checkpoint 本质上是 **BMC / ACM / BIOS 向 ROT/PFR 汇报启动进度的阶段信号**。

它不是普通日志，也不是单纯状态寄存器，而是同时承担下面几件事：

- 给状态机同步启动阶段
- 驱动 boot watchdog 的启停
- 作为“固件仍在正常推进”的活性证明
- 在异常时触发 recovery 或 lockdown

如果没有及时发送 checkpoint，系统会认为固件：

- 卡死
- 启动过程异常
- 或认证失败

然后触发 `WDT_TIMEOUT`，进一步进入 recovery，严重时可能进入 lockdown。

---

## 1. Checkpoint 是什么

在 mailbox 定义中，系统为不同启动链路预留了 checkpoint 寄存器：

- `BmcCheckpoint`
- `AcmCheckpoint`
- `BiosCheckpoint`

checkpoint 值本身定义在 `EXECUTION_CHECKPOINT`：

```1:12:77:89:aspeed-zephyr-project/apps/aspeed-pfr/src/Smbus_mailbox/Smbus_mailbox.h
typedef enum _EXECUTION_CHECKPOINT {
	ExecutionBlockStrat = 0x01,
	NextExeBlockAuthenticationPass,
	NextExeBlockAuthenticationFail,
	ExitingPlatformManufacturerAuthority,
	StartExternalExecutionBlock,
	ReturnedFromExternalExecutionBlock,
	PausingExecutionBlock,
	ResumedExecutionBlock,
	CompletingExecutionBlock,
	EnteredManagementMode,
	LeavingManagementMode,
	ReadyToBootOS = 0x80
} EXECUTION_CHECKPOINT;
```

常见几个关键值可以简单理解为：

| 值 | 含义 |
|---|---|
| `ExecutionBlockStrat` | 启动阶段开始 |
| `PausingExecutionBlock` | 当前阶段暂停 |
| `ResumedExecutionBlock` | 当前阶段恢复 |
| `CompletingExecutionBlock` | 当前阶段完成 |
| `ReadyToBootOS` | 已经准备引导 OS |
| `NextExeBlockAuthenticationFail` / `AUTHENTICATION_FAILED` | 当前阶段认证失败 |

---

## 2. 整体链路

checkpoint 的链路可以概括成：

```mermaid
flowchart LR
    A[BMC / ACM / BIOS 写 mailbox checkpoint 寄存器]
    --> B[mailbox 驱动捕获寄存器更新]
    --> C[生成 WDT_CHECKPOINT 事件]
    --> D[状态机 handle_checkpoint]
    --> E[UpdateBmcCheckpoint / UpdateAcmCheckpoint / UpdateBiosCheckpoint]
    --> F[wdt_handler 根据 checkpoint 控制 timer]
    --> G[正常推进 或 超时恢复]
```

也就是说，checkpoint 不是“固件自己记一下进度”，而是：

- Host/BMC/BIOS 往 mailbox 写
- mailbox 线程转成状态机事件
- 状态机再交给 watchdog 逻辑处理

---

## 3. 状态机如何接收 checkpoint

mailbox 线程收到 checkpoint 变化后，会生成 `WDT_CHECKPOINT` 事件。

其中：

- `BmcCheckpoint` -> `WDT_CHECKPOINT`
- `AcmCheckpoint` -> `WDT_CHECKPOINT`
- `BiosCheckpoint` -> `WDT_CHECKPOINT`

状态机里统一由 `handle_checkpoint()` 处理：

```1304:1352:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
void handle_checkpoint(void *o)
{
	switch (evt_ctx->data.bit8[0]) {
	case BmcCheckpoint:
		if (evt_ctx->data.bit8[1] == CompletingExecutionBlock) {
			LOG_INF("BMC Boot complete RUNTIME");
			k_event_post(&pfr_system_event, PFR_SYSTEM_BMC_BOOTED);
		}
		UpdateBmcCheckpoint(evt_ctx->data.bit8[1]);
		break;
	case AcmCheckpoint:
		UpdateAcmCheckpoint(evt_ctx->data.bit8[1]);
		break;
	case BiosCheckpoint:
		if (evt_ctx->data.bit8[1] == CompletingExecutionBlock) {
			...
		}
		UpdateBiosCheckpoint(evt_ctx->data.bit8[1]);
		break;
	}
}
```

可以看到，checkpoint 的作用至少有两层：

1. 更新对外可见的 checkpoint 寄存器状态
2. 触发对应的 watchdog 处理逻辑

---

## 4. Checkpoint 的主要作用

## 4.1 驱动启动 watchdog

这是 checkpoint 最核心的作用。

系统在 `RUNTIME` 入口会根据 reset 场景启动不同的 boot timer：

```1894:1938:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
void enter_runtime(void *o)
{
	...
	if (evt_ctx->data.bit8[2] & BmcOnlyReset) {
		pfr_start_timer(BMC_TIMER, WDT_BMC_TIMER_MAXTIMEOUT);
	} else if (evt_ctx->data.bit8[2] & PchOnlyReset) {
		...
		pfr_start_timer(ACM_TIMER, WDT_BIOS_TIMER_MAXTIMEOUT);
	} else {
		pfr_start_timer(BMC_TIMER, WDT_BMC_TIMER_MAXTIMEOUT);
		...
		pfr_start_timer(ACM_TIMER, WDT_BIOS_TIMER_MAXTIMEOUT);
	}
}
```

之后，checkpoint 决定这些 timer：

- 什么时候启动
- 什么时候暂停
- 什么时候恢复
- 什么时候停止

### BMC 例子

```18:63:aspeed-zephyr-project/apps/aspeed-pfr/src/watchdog_timer/wdt_handler.c
void bmc_wdt_handler(uint8_t cmd)
{
	if (cmd == ExecutionBlockStrat) {
		pfr_start_timer(type, ms_timeout);
	} else if (cmd == PausingExecutionBlock) {
		pfr_stop_timer(type);
	} else if (cmd == ResumedExecutionBlock) {
		pfr_start_timer(type, ms_timeout);
	} else if (cmd == NextExeBlockAuthenticationFail) {
		pfr_stop_timer(type);
		LogWatchdogRecovery(BMC_LAUNCH_FAIL, BMC_WDT_EXPIRE);
		GenerateStateMachineEvent(WDT_TIMEOUT, data.ptr);
	} else if (cmd == CompletingExecutionBlock || cmd == ReadyToBootOS) {
		pfr_stop_timer(type);
		gWdtBootStatus |= WDT_BMC_BOOT_DONE_MASK;
	}
}
```

所以 BMC checkpoint 本质上就是 BMC boot 的“喂狗协议”。

---

## 4.2 告诉 PFR 当前启动到哪个阶段

checkpoint 还能让 PFR 明确知道当前 boot 进度，比如：

- BMC 已完成
- ACM 已完成
- BIOS IBB 已完成
- BIOS OBB 已完成

例如 BIOS Intel PFR 路径下，ACM/IBB/OBB 是分阶段追踪的：

```139:216:aspeed-zephyr-project/apps/aspeed-pfr/src/watchdog_timer/wdt_handler.c
void bios_wdt_handler(uint8_t cmd)
{
	// Three-stage boot: ACM -> IBB -> OBB
	if (gWdtBootStatus & WDT_IBB_BOOT_DONE_MASK) {
		// 跟踪 OBB
		...
	} else {
		// 跟踪 IBB
		...
	}
}
```

也就是说，checkpoint 不是粗粒度“PCH boot 了没”，而是细到：

- ACM 阶段
- IBB 阶段
- OBB 阶段

---

## 4.3 决定什么时候算 boot done

当收到完成类 checkpoint 时，系统会设置 boot done 标志，并进一步触发后续逻辑。

比如 BMC 完成：

- 设置 `WDT_BMC_BOOT_DONE_MASK`
- 设置活动状态位
- 在某些配置下启动 attestation 或 MCTP I3C 逻辑

所以 checkpoint 是很多“后续动作”的前提条件。

---

## 4.4 区分“卡死”与“认证失败”

checkpoint 还决定错误是怎么分类的。

如果固件主动上报了认证失败类型的 checkpoint，系统会比“等超时”更早知道故障原因。

例如：

- BMC: `NextExeBlockAuthenticationFail`
- ACM / BIOS: `AUTHENTICATION_FAILED`

这类错误会直接：

- 停止 timer
- 记录 recovery reason / panic reason
- 触发 `WDT_TIMEOUT`

所以 checkpoint 也是错误诊断路径的一部分。

---

## 5. 不同组件的 checkpoint 行为

## 5.1 BMC checkpoint

### 关键行为

- `ExecutionBlockStrat`：启动 BMC timer
- `PausingExecutionBlock`：停止 BMC timer
- `ResumedExecutionBlock`：重启 BMC timer
- `NextExeBlockAuthenticationFail`：立即触发超时恢复逻辑
- `CompletingExecutionBlock` / `ReadyToBootOS`：停止 timer，标记 BMC boot done

### 适用场景

- BMC 启动进度监控
- FFUJ / u-boot 停留阶段 pause/resume

---

## 5.2 ACM checkpoint（Intel PFR）

ACM 在 Intel PFR 路径里单独有 watchdog 逻辑。

特点：

- 主要跟踪 `PAUSE / RESUME / AUTH_FAIL`
- 并不依赖 ACM 自己发 START/DONE
- BIOS IBB start 会隐式表示 ACM 已完成

这点在代码注释里写得很清楚：

- 某些 BootGuard profile 下 ACM 不一定发送 START/DONE
- 但 ACM watchdog 仍然会被 pause/resume/auth fail 驱动

---

## 5.3 BIOS checkpoint

Intel PFR 下 BIOS boot 是多阶段：

1. ACM
2. IBB
3. OBB

BIOS checkpoint handler 负责：

- `EXECUTION_BLOCK_STARTED`：ACM -> IBB 切换
- `EXECUTION_BLOCK_COMPLETED`：IBB -> OBB 切换，或者 OBB 完成
- `EXECUTION_BLOCK_PAUSED`：暂停 BIOS timer
- `EXECUTION_BLOCK_RESUMED`：恢复 BIOS timer
- `AUTHENTICATION_FAILED`：直接进入错误路径

所以 BIOS checkpoint 是 Intel PFR 下最复杂的一条链路。

---

## 6. 如果没有及时 checkpoint，会发生什么

这是最关键的实际问题。

## 6.1 直接后果：watchdog timeout

当 timer 到期后，回调会触发 `WDT_TIMEOUT` 事件。

### BMC timeout

```19:34:aspeed-zephyr-project/apps/aspeed-pfr/src/watchdog_timer/wdt_utils.c
static void wdt_callback_bmc_timeout(struct k_timer *tmr)
{
	LOG_ERR("BMC Boot WDT Timeout");
	...
	LogWatchdogRecovery(BMC_LAUNCH_FAIL, BMC_WDT_EXPIRE);
	GenerateStateMachineEvent(WDT_TIMEOUT, data.ptr);
}
```

### ACM timeout

```38:45:aspeed-zephyr-project/apps/aspeed-pfr/src/watchdog_timer/wdt_utils.c
static void wdt_callback_acm_timeout(struct k_timer *tmr)
{
	LOG_ERR("ACM Boot WDT Timeout");
	LogWatchdogRecovery(ACM_LAUNCH_FAIL, ACM_WDT_EXPIRE);
	GenerateStateMachineEvent(WDT_TIMEOUT, data.ptr);
}
```

### BIOS timeout

```50:62:aspeed-zephyr-project/apps/aspeed-pfr/src/watchdog_timer/wdt_utils.c
static void wdt_callback_bios_timeout(struct k_timer *tmr)
{
	if (gWdtBootStatus & WDT_IBB_BOOT_DONE_MASK) {
		LOG_ERR("OBB Boot WDT Timeout");
	} else {
		LOG_ERR("IBB Boot WDT Timeout");
	}
	GenerateStateMachineEvent(WDT_TIMEOUT, data.ptr);
}
```

所以最直接的后果就是：

- **被判定为启动超时**

---

## 6.2 状态机后果：进入 recovery

状态机收到 `WDT_TIMEOUT` 后，会把当前平台状态切成 `WDT_TIMEOUT_RECOVERY`：

```897:913:aspeed-zephyr-project/apps/aspeed-pfr/src/AspeedStateMachine/AspeedStateMachine.c
case WDT_TIMEOUT:
	if (evt_ctx->event == WDT_TIMEOUT) {
		SetPlatformState(WDT_TIMEOUT_RECOVERY);
		if (evt_ctx->data.bit8[0] == BMC_EVENT) {
			state->bmc_active_object.ActiveImageStatus = Failure;
		}
		if (evt_ctx->data.bit8[0] == PCH_EVENT) {
			state->pch_active_object.ActiveImageStatus = Failure;
		}
	}
```

后面 recovery 逻辑会尝试：

- BMC 从 recovery 区恢复
- PCH 从 recovery 区恢复

---

## 6.3 长期后果：recovery level 升级，可能 lockdown

如果 checkpoint timeout 是 Intel PFR 场景下触发的，代码还会提升 recovery level：

- BMC timeout -> `inc_recovery_level(BMC_SPI)`
- PCH timeout -> `inc_recovery_level(PCH_SPI)`

如果恢复持续失败，最终可能进入：

- `SYSTEM_LOCKDOWN`

所以“没有及时 checkpoint”的严重后果不是“少打一条 log”，而是：

```text
checkpoint 缺失
-> watchdog 超时
-> 触发 recovery
-> 连续失败后升级到 lockdown
```

---

## 7. 哪些 checkpoint 最关键

## 对 BMC

最关键的是：

- `ExecutionBlockStrat`
- `PausingExecutionBlock`
- `ResumedExecutionBlock`
- `CompletingExecutionBlock`
- `ReadyToBootOS`
- `NextExeBlockAuthenticationFail`

## 对 Intel PFR 的 PCH 路径

最关键的是：

- ACM 的 `PAUSE / RESUME / AUTH_FAIL`
- BIOS IBB 的 `START / COMPLETE / AUTH_FAIL`
- BIOS OBB 的 `START / COMPLETE / AUTH_FAIL`

如果这些关键点没有按预期送出，ROT 就无法正确切换 timer 和阶段。

---

## 8. “没及时 checkpoint”和“明确 pause”不一样

这两个很容易混淆。

### 情况 A：没有 checkpoint

系统会认为：

- 固件没有继续推进
- timer 还在跑
- 最终超时

### 情况 B：发送了 `PausingExecutionBlock`

系统会：

- 显式停掉 timer
- 认为这是“受控暂停”

### 情况 C：之后再发送 `ResumedExecutionBlock`

系统会：

- 重新启动 timer
- 继续跟踪 boot 进度

也就是说，**pause/resume 是有协议语义的合法停顿；不发 checkpoint 是异常停顿。**

---

## 9. 从设计角度如何理解 checkpoint

你可以把 checkpoint 理解成下面三层：

### 第 1 层：进度同步

告诉 ROT：

- 当前固件正在执行哪一阶段
- 是否完成
- 是否暂停

### 第 2 层：活性证明

告诉 ROT：

- 固件不是卡死，而是在正常往前走

### 第 3 层：恢复触发条件

如果 checkpoint 不来，或者直接上报认证失败：

- ROT 就有充分理由把当前 active image 判失败
- 转向 recovery

---

## 10. BMC / ACM / BIOS 的 checkpoint 流程图

## BMC

```mermaid
flowchart TD
    A[BMC 发送 ExecutionBlockStrat] --> B[启动 BMC Timer]
    B --> C{是否发送 Pause?}
    C -->|是| D[停止 BMC Timer]
    D --> E[发送 Resume]
    E --> F[重新启动 BMC Timer]
    C -->|否| F
    F --> G{是否发送 CompletingExecutionBlock / ReadyToBootOS?}
    G -->|是| H[停止 Timer, 标记 BMC Boot Done]
    G -->|否| I{是否发送 AuthFail 或超时?}
    I -->|是| J[生成 WDT_TIMEOUT]
    J --> K[进入 Recovery]
```

## Intel PFR 的 PCH 路径

```mermaid
flowchart TD
    A[PLTRST 后启动 ACM Timer] --> B[ACM checkpoint]
    B --> C{ACM Pause/Resume/AuthFail}
    C -->|Pause| D[停止 ACM Timer]
    C -->|Resume| E[重启 ACM Timer]
    C -->|AuthFail| Z[WDT_TIMEOUT -> Recovery]
    A --> F[BIOS IBB START]
    F --> G[停止 ACM Timer, 启动 BIOS Timer]
    G --> H[IBB COMPLETE]
    H --> I[进入 OBB 阶段, BIOS Timer 继续]
    I --> J[OBB COMPLETE]
    J --> K[停止 BIOS Timer, 标记 BIOS Boot Done]
    G --> L[若无后续 checkpoint]
    L --> Z
```

---

## 11. 调试建议

如果你怀疑 checkpoint 有问题，可以优先看下面几类日志：

- `Start BMC Timer`
- `Stop BMC Timer`
- `ACM Boot WDT Timeout`
- `IBB Boot WDT Timeout`
- `OBB Boot WDT Timeout`
- `BMC Boot complete RUNTIME`

同时建议联动检查：

- mailbox 对应 checkpoint 寄存器是否真的被写
- 状态机是否收到了 `WDT_CHECKPOINT`
- `gWdtBootStatus` 是否正常推进

---

## 12. 总结

Checkpoint 的主要作用可以浓缩成四点：

1. **同步启动进度**：告诉 ROT 当前固件执行到哪个阶段  
2. **驱动 watchdog**：决定 timer 的 start / stop / pause / resume  
3. **判定启动是否成功**：boot done 依赖 checkpoint 完成信号  
4. **触发恢复策略**：缺失或失败会导致 `WDT_TIMEOUT -> recovery`  

所以如果没有及时 checkpoint，典型后果就是：

1. boot timer 到期
2. 触发 `WDT_TIMEOUT`
3. active image 被判失败
4. 进入 recovery
5. 持续失败可能进入 lockdown

这也是为什么 checkpoint 在 PFR 设计里是一个非常关键的机制。

