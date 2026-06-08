# 固件变更说明
## nv_fix_commit
- **`nv_commit修改补充：不用每次操作flash就把整块nv_storage区域重擦重写，区域按照4k进行分成4块，操作哪块flash就只更新相应部分的flash数据。
## add_spi_multi_trans
- **`增加DataTransferSizeSupport支持单字节与多字节传输

## Resolve_inet_addr_conflicts
- **`解决编译报错：inet_addr在wolfssl与zephyr编译冲突问题
- **`原因：`zephyr/lib/posix/options/net.c与modules/lib/wolfssl/wolfssl/test.h定义不一致
- **`解决`修改CONFIG_POSIX_API=n不编译zephyr的这个inet_addr，只编译wolfssl即可
## rsa_add_otbn
- **`增加rsa调用otbn的接口
## ECC_sign_verify
- **`增加测试sh文件ECC签名验签的测试同时支持256 384 测试，521需手动打开，但是目前固件不支持521

## 主机 tpm2-tools（树莓派版本兼容）

**问题：**

- 树莓派 2 / 5 上 **tpm2-tools 版本不同**，同一套场景脚本结果不一致（报错码、TCTI、子命令差异）。
- **sha384 / sha512** 场景、**duplicate / makecredential**、**NV 重复定义**、长跑后 **TCTI 不可用** 等偶发失败。

**原因：**

- 工具与 **tpmrm** 行为因系统版本而异；部分路径对 **nameAlg、对象槽、凭据 blob、NV 残留** 更敏感。

**解决：**

- 在 **`applications/tpm_app/tools/`** 调整 **`tpm2_scenario_common.inc.sh`**（TCTI 选择与重试）、**`scenario_04` / `28` / `29`**、**`tpm2_run_all_scenarios.sh`**，使 **Pi 2 / Pi 5 共用一套脚本**。
- 细节与开关见 **`tpm2_scenario_README.md`**；典型：`export TPM2TOOLS_TCTI=device:/dev/tpmrm0`，全量 `./tpm2_run_all_scenarios.sh`。

---

## b271970

**问题：**
- Set type conflict
**原因：**
SET 在modules/hal/linkedsemi/hal_driver/api/HAL_def.h和modules/ms-tpm-20-ref/TPMCmd/tpm/include/Implementation.h冲突
**解决：**

## 754313a

**问题：**

- 主机侧 **tpm2-tools** 回归缺少清晰分层：**全量场景**、**快速冒烟**、**压力长跑**、**升级（fieldupgrade）联调** 入口分散，手工逐条跑脚本难复现、也难对照归档。

**原因：**

- 用例以 **`tpm2_scenario_*.sh`** 为主时，总入口、验收冒烟、**`tpm2_stress_*`** 与 **fieldupgrade** 脚本未在同一套说明与一键路径里对齐。

**解决：**

- 在 **`pfr_tpm_development/applications/tpm_app/tools/`** 侧补齐并串联：**`tpm2_run_all_scenarios.sh`**（全量场景顺序跑）、**`tpm2_acceptance_pi.sh`**（综合冒烟，可与 `TPM2_RUN_ALL_ACCEPTANCE=1` 挂在全量末尾）、**`tpm2_stress_*.sh`**（压力）、**`tpm2_scenario_fieldupgrade_validate.sh` / `tpm2_scenario_fieldupgrade_apply.sh`**（升级校验 / apply 壳联调）。用法与开关见 **`tpm2_scenario_README.md`**、**`tpm2_scenario_USAGE.md`**。
- **当前全量及相关脚本已跑通，全部测试通过**（全量跑法输出示例见同目录 **`run_all_scenarios_test_reult_list.txt`**）。

---

## d362397

**问题：**

- **`CONFIG_TWPM_NV_EMULATE=n`** 时 TwPM NV 落在 **Flash 固定分区**；分区未预留或与 **PMP / 其它镜像** 重叠时，易 **擦写失败、完整性失败** 或覆盖风险。与 **`CONFIG_TWPM_NV_EMULATE=y`**（RAM、掉电即失）行为不同。
- 主机（如树莓派 + Linux TPM）需单独跑 **tpm2-tools 冒烟/场景脚本**，与片上 **SPID / TwPM** 回归不是同一条路径。

**原因：**

- **`nv.c`** 用 **`flash_area_*`** 打开 **`nv_integrity`**、**`nv_storage`**；**`nv_shadow`** 大小为 **`nv_storage`** 的 **`fa_size`**。**`y`** 时走 RAM 并打 **`Changes are NOT persistent`**。
- **Flash 物理区间**由 **Devicetree overlay** 决定；TPM 协议里的 **NV Index**（如 `0x0180FFxx`）是另一层命名空间。

**解决：**

- **`prj.conf`**：**`CONFIG_TWPM_NV_EMULATE=n`**，**`CONFIG_FLASH=y`**、**`CONFIG_FLASH_MAP=y`**。
- **`lsqsh_evb_cpu1.overlay`** 当前启用：**`&qspi1` → `partitions`** 内 **`nv_integrity`** `partition@3fb000`，**4 KiB**；**`nv_storage`** `partition@3fc000`，**16 KiB**（**`#if 0` 里 `&flash1` @31MB`** 为旧方案，默认未用）。其它板见 **`boards/quick_feather.overlay`**、**`boards/nucleo_l476rg.overlay`** 等，勿与 lsqsh 混用。
- 主机脚本：**`pfr_tpm_development/applications/tpm_app/tools/`**，**`tpm2_acceptance_pi.sh`**、**`tpm2_run_all_scenarios.sh`**；说明见 **`tpm2_scenario_README.md`**。典型：`export TPM2TOOLS_TCTI=device:/dev/tpmrm0`，需要时 **`TPM_OWNER_AUTH`**。

---

## be5c9c6

**问题：**

- 需要可选 **TwPM 软件栈冒烟**：**126** 条表（**`src/test/twpm_bypass_cases.h`**）+ 启动前 **Startup / Hash**；另有 **SPID 寄存器硬件冒烟**（**`tpm_app_hardware_smoke_test()`**），与主机 **bind** 路径不同。
- 测试与 **`tpmdbg_*`** 体积大，量产镜像宜默认不编。

**原因：**

- 表与 **`tpm_worker`（bypass FIFO）** 在 **`src/test/tpm_app_test.c`**，依赖 **`TPM_APP_BUILD_TEST`** 才链接；**`ENABLE_TWPM_BYPASS_TEST`** 控制 **`main`** 是否走 bypass（跑表后 **`tpm_app_bypass_forever_wait()`**，不再起 **`tpm_thread_entry`**）。

**解决：**

- **默认：** **`CMakeLists.txt`** 里 **`TPM_APP_BUILD_TEST` 默认 OFF**，不编 **`tpm_app_test.c` / `debug.c`**，**`ENABLE_TWPM_BYPASS_TEST=0`**。
- **跑 126 表：** 构建 **`-DTPM_APP_BUILD_TEST=ON`**，**`ENABLE_TWPM_BYPASS_TEST=1`**（**`src/test/tpm_app_test.h`** 或 CMake 宏）。示例：**`west build -p always -b lsqsh_evb@1os/lsqsh/cpu1 pfr_tpm_development/applications/tpm_app/app -DTPM_APP_BUILD_TEST=ON`**。
- **串口：** 小检成功见 **`HASH: 12f411d0eebfb9c4d81df9f1cb10e22e9841a91428ea7f00969fa7f29db0f7fa`**；表全过 **`TwPM bypass tests passed`**。硬件冒烟需在 **`TPM_APP_BUILD_TEST=ON`** 下代码里自行调 **`tpm_app_hardware_smoke_test()`**。

## ce5cd63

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
