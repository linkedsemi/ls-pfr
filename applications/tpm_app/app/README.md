# 固件变更说明

## 最新版本

**问题：**

- **`tpm_worker` 未用一行日志汇总** **`t_first` / `t_complete` / `rx_span` / `sched_lag`**，**收包跨度**与 **进 worker 调度延迟** 难和主机侧现象对齐。
- **`_plat__GetEntropy`** 在 **`amount > 0` 且 `entropy == NULL`** 时仍可能走 **取熵接口**，存在 **空指针 / 未定义行为** 风险。
- **`main()`** 里 **`spid_linkedsemi_interrupt_register`** 早于 **`init_spid_registers`**，**中断可先于 SPID 硬件配置完成而到达**。

**原因：**

- 时序与 **ISR 安全** 已通过 **`g_cmd_fifo_*_ms`** 记录首/末字节时刻，但未在 **worker 线程** 聚合输出，**SOP 定界** 仍依赖无时间戳的 **`LOG_RAW`**。
- **`_plat__GetEntropy`** 在误传 **NULL 缓冲区** 时可能进入 **UB**；**SPID** 宜在 **硬件配置完成后再使能中断**，降低极早中断窗口风险。

**解决：**

- **`tpm_worker`**：在 **`k_sem_take(&tpm_cmd_sem)`** 成功后 **`LOG_INF`** 一行输出 **`cmd`、`t_first`、`t_complete`、`rx_span`（收包跨度）、`sched_lag`（收齐到进 worker）**；**不在 SPI ISR** 内打多参数 **`LOG_INF`**。
- **`entropy.c`**：**`amount > 0` 且 `entropy == NULL`** 时 **`LOG_ERR` 并 `return -1`**。
- **`main()`**：**`init_spid_registers`** 之后调用 **`spid_linkedsemi_interrupt_register`**，再完成 DID/STS 等与 **SPI 回调 / worker / ready**。

## d688a55

**问题：**

- 收满命令后仍 **等 `TPM_GO` 才 `k_sem_give`**，与 **「GO 晚于末字节」** 叠加，易 probe 超时。
- **`commandReady`** 与 **`READY` / `RECEPTION` / `EXECUTION`** 混在同一分支里 **一律 `tpm_abort_command_flow()`**，与 **TIS §7.8** 不符，执行阶段易被误中止。

**原因：**

- Probe 阶段 STS（含 **`commandReady`**）会被 **反复 / 交错** 写。
- 字节流 **已在接收** 时，**「见 `commandReady` 就整段中止」** 或 **「只靠 GO 才跑命令」** 与主机时序、TIS 语义不一致。

**解决：**

- **`handle_fifo_reg`**：收齐即 **`memcpy` → `tpm_cmd_buf`**，**`TPM_FLOW_CMD_EXECUTION`** + **`sync_sts_from_state()`** + **`k_sem_give(&tpm_cmd_sem)`**（不依赖 GO 才投递）。
- **`handle_sts_reg`**：拆状态；**`TPM_FLOW_CMD_EXECUTION`** 下 **忽略 `commandReady`**；**`READY`** / **空接收** 用 **`tpm_reset_cmd_reception_ready()`**；**`RECEPTION`** 仅 **`g_tpm_cmd_ptr == 0`** 时复位；保留 **`RECEPTION_LAST`** 处理 **GO 与 `commandReady` 同写或紧挨**。
- 增加 **`g_cmd_fifo_first_ms` / `g_cmd_fifo_complete_ms`**（ISR 内少打日志，供后续 worker 聚合）。

## 4ef8ef6

**问题：**

- 主机 **`tpm_tis_spi` probe / bind** 易出现超时（如 **`ETIMEDOUT`**、**`tee …/bind`** 等）。
- 从机侧 **首次 `TPM2_SelfTest(No)`** 偏慢，与主机 **短时探测窗口** 不匹配。
- **`TPM2_Startup` + 自检 + `twpm_run_command`** 若在 **`main` 小栈** 上跑，栈风险高。

**原因：**

- **`tpm_tis_spi`** 在 probe 里等不了太久。
- **长自检 / 深调用** 不应压在 **`main`** 上。

**解决：**

- **`twpm_init()`** 之后起 **`tpm_bringup`** 线程（32 KiB 栈），顺序跑 **`TPM2_Startup(CLEAR)`**、**`twpm_prest_selftest()`（full）**；**`main`** 只等信号量。
- **`init.c`**：预自检；**`run_command.c`**：修正 **setjmp / `jb_valid`**。
- **`main`**：挂 SPI 回调、创建 **`tpm_worker`** 后打 **ready** 日志，便于主机对齐 bind。
