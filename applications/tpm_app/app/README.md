# 调整说明

**要解决的问题：** 缓解或避免树莓派等主机在 **`tpm_tis_spi` probe / `bind`** 时出现 **`ETIMEDOUT`（如 -62 / -110）**、**`tee …/bind: 连接超时`** 等现象——其常见诱因是从机首次 **`TPM2_SelfTest(No)`** 路径过慢，与主机 probe 的短时假设不匹配；并降低 **`main` 栈在 Startup + 自检链上过深** 导致的不稳定风险。

**原因：** Linux `tpm_tis_spi` 在 probe 内超时窗口有限，不宜在主机探测阶段承担首次 `TPM2_SelfTest(No)` 可能触发的长耗时自检；且 Startup 与深度 `twpm_run_command` 不宜压在 `main` 小栈上。

**摘要：** 在 `twpm_init()` 之后由专用 **`tpm_bringup`** 线程（32 KiB 栈）顺序执行 **`TPM2_Startup(CLEAR)`** 与 **`twpm_prest_selftest()`（`TPM2_SelfTest(full)`）**，`main` 仅等待信号量；`init.c` 实现预自检；`run_command.c` 修正 **setjmp / `jb_valid`**；`main` 在挂 SPI 回调并创建 **`tpm_worker`** 后打印 **ready** 日志供主机对齐 bind 时机。
