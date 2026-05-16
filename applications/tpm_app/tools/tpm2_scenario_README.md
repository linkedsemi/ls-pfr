# TwPM 126 — tpm2-tools 业务场景脚本索引

路径：`pfr_tpm_development/applications/tpm_app/tools/`

## 公共库

| 文件 | 说明 |
|------|------|
| `tpm2_scenario_common.inc.sh` | 被各场景 `source`，**勿直接执行** |

## 环境变量（所有脚本通用）

| 变量 | 含义 |
|------|------|
| `TPM2TOOLS_TCTI` | 例如 **`device:/dev/tpmrm0`**。普通 Linux 内核 TPM **不需要** `tpm2-abrmd` / `tabrmd`；`pick_tcti` 里 **tabrmd 只是可选后备**。 |
| `TPM_OWNER_AUTH` | Owner 口令（若有） |
| `TPM_SIGN_KEY_AUTH` | 签名对象口令（若有，见 scenario_05） |
| `TPM2_SCENARIO_SKIP_RAW_SEND` | 设为 **`1`** 时跳过 **`tpm2_scenario_20_*`**（不发 `tpm2_send` 原始包） |
| `TPM2_ACCEPTANCE_INCLUDE_RAW_SEND` | 设为 **`1`** 时 **`tpm2_acceptance_pi.sh`** 末尾额外跑 **`20`**（默认不跑） |
| `TPM_ENDORSEMENT_AUTH` | 背书层次口令（**`24`**、`tpm2_gettime -P` 需要与 TPM 一致） |
| `TPM2_SCENARIO_SKIP_GETTIME` | 设为 **`1`** 时跳过 **`24`** |
| `TPM2_ACCEPTANCE_INCLUDE_EXTENDED_SCENARIOS` | 设为 **`1`** 时验收脚本额外跑 **`24`/`25`/`26`**（默认不跑） |
| `TPM2_SCENARIO_SKIP_AUDIT_AC` | 设为 **`1`** 时跳过 **`27`**（命令审计 + AC 审计表） |
| `TPM2_SCENARIO_SKIP_SESSION_AUDIT` | 设为 **`1`** 时 **`27`** 内跳过 **会话审计** 段（仅保留 Owner 侧命令审计） |
| `TPM2_SCENARIO_TRACE` | 设为 **`1`** 时开启 `bash xtrace`，打印脚本执行到的每条指令（含公共库函数调用） |
| `TPM2_SCENARIO_OOM_RETRY` | 默认 **`1`**：`tpm2_createprimary`/`tpm2_create`/`tpm2_load` 遇到 `0x902`（对象上下文不足）时自动 `flushcontext -t/-s` 后重试一次；设为 **`0`** 关闭 |
| `TPM2_SCENARIO_OOM_AS_SKIP` | 默认 **`1`**：若重试后仍是 `0x902`，场景以 **SKIP(90)** 退出；设为 **`0`** 时保持硬失败 |
| `TPM2_SCENARIO_HASH_ALG` | 场景级 hash 算法（默认 **`sha256`**）。用于已适配脚本里的 `createprimary/sign/hash/certify/gettime/audit digest` 等路径；可设为 **`sha384`** / **`sha512`** 做单脚本验证 |
| `TPM2_SCENARIO_POLICY_HASH_ALG` | 默认等于 **`TPM2_SCENARIO_HASH_ALG`**（见 **`tpm2_scenario_common.inc.sh`**）。**`tpm2_pcrread` / PolicyPCR / quote 的 PCR 选择**用此值；与对象 **`nameAlg`** 不必相同。若只把 **`HASH_ALG`** 设为 **`sha512`** 而 TPM **无 SHA512 PCR bank**，请 **`export TPM2_SCENARIO_POLICY_HASH_ALG=sha256`**（或由 **`tpm2_run_all_scenarios.sh`** 自动探测回退）。 |
| `TPM2_ACCEPTANCE_INCLUDE_AUDIT_AC` | 设为 **`1`** 时验收脚本额外跑 **`27`**（**会改** Owner 命令审计 CC 表，退出前脚本会 **clear-list** 自行添加的项；默认不跑） |
| `TPM2_RUN_ALL_ACCEPTANCE` | 设为 **`1`** 时 **`tpm2_run_all_scenarios.sh`** 在全部场景结束后额外执行 **`tpm2_acceptance_pi.sh`**（验收侧的 `TPM2_ACCEPTANCE_*` 需自行事先 `export`） |
| `TPM2_RUN_ALL_INCLUDE_SHUTDOWN` | 设为 **`1`** 时在总脚本列表**末尾**追加 **`tpm2_scenario_17_optional_shutdown_startup.sh`**（**危险**；脚本内仍须 **`TPM2_SCENARIO_ALLOW_SHUTDOWN=1`** 才会真执行 shutdown/startup） |
| `TPM2_RUN_ALL_FLUSH_BETWEEN` | 设为 **`1`** 时总脚本会在每个场景前后执行 `tpm2_flushcontext -t` / `tpm2_flushcontext -s`（缓解 `0x902` 对象上下文不足） |
| `TPM2_RUN_ALL_HASH_ALGS` | `run_all` 的 hash 算法遍历列表（空格分隔，默认 **`sha256 sha384 sha512`**）。若 **`sha512`** 整轮挂而 **`sha256`/`sha384`** 正常，多为 **未分配 SHA512 PCR bank**：`run_all` 会探测 **`tpm2_pcrread ${HASH}:0`**，失败时对该轮 **`export TPM2_SCENARIO_POLICY_HASH_ALG`**（见下行）。也可直接 **`TPM2_RUN_ALL_HASH_ALGS="sha256 sha384"`** 跳过 **`sha512`**。 |
| `TPM2_RUN_ALL_POLICY_PCR_FALLBACK` | 仅 **`tpm2_run_all_scenarios.sh`**：在 **`tpm2_getrandom`** 已成功（说明当前 shell 下 TCTI 可用）之后，若 **`tpm2_pcrread ${HASH}:0`** 仍失败，则把 **`TPM2_SCENARIO_POLICY_HASH_ALG`** 设为该回退值（默认 **`sha256`**）。对象 **`createprimary -g`** 等仍用当轮的 **`TPM2_SCENARIO_HASH_ALG`**。跑总测前请 **`export TPM2TOOLS_TCTI=...`**，与单脚本一致。 |
| `TPM2_RUN_ALL_SKIP_PCR_BANK_PROBE` | 设为 **`1`** 时关闭上述 PCR 探测（策略/PCR 与场景 hash 强制一致，用于你确认 TPM 上确有对应 PCR bank）。 |
| `TPM2_RUN_ALL_SKIP_TCTI_BOOTSTRAP` | 设为 **`1`** 时 **`tpm2_run_all_scenarios.sh`** 不在开头调用 **`pick_tcti`**（默认会调用一次并 **`export TPM2TOOLS_TCTI`**，让子 **`bash` 场景脚本**与总脚本使用同一 TCTI）。 |

## 树莓派上使用

```shell
echo spi0.1 | sudo tee /sys/bus/spi/drivers/tpm_tis_spi/unbind
echo spi0.1 | sudo tee /sys/bus/spi/drivers/tpm_tis_spi/bind
```

### 1. 进入目录

把仓库拷到树莓派后，进入 `tools` 目录（按你的实际路径改）：

```bash
cd /path/to/pfr_tpm_development/applications/tpm_app/tools
```

### 2. 指定 TPM 设备（必按本机节点改）

```bash
export TPM2TOOLS_TCTI=device:/dev/tpmrm1   # 常见为 tpmrm0 / tpmrm1；用 ls -l /dev/tpm* 确认
```

有 Owner 口令时：

```bash
export TPM_OWNER_AUTH='你的口令'
```

### 3. 加执行位

只给本目录下所有 `.sh`（含 `tpm2_acceptance_pi.sh`）：

```bash
chmod +x *.sh
```

或只给场景脚本与验收脚本：

```bash
chmod +x tpm2_scenario_*.sh tpm2_acceptance_pi.sh tpm2_run_all_scenarios.sh
```

说明：`tpm2_scenario_common.inc.sh` 是给 `source` 用的库，**不必**加 `+x`；加了也不影响。

### 4. 单脚本运行示例

```bash
./tpm2_scenario_01_health_capabilities.sh
```

### 5. 批量运行（默认不要跑 scenario_17）

`scenario_17` 会改 TPM shutdown/startup 状态，除非显式 `TPM2_SCENARIO_ALLOW_SHUTDOWN=1`，否则脚本内是 SKIP；批量循环里仍建议**不要**把它放进默认列表。

**不要用** `tpm2_scenario_0{1..16}.sh`：花括号展开会变成 `tpm2_scenario_01.sh`、`tpm2_scenario_02.sh` 等**短文件名**，与仓库里实际名（如 `tpm2_scenario_01_health_capabilities.sh`）不一致，会报「没有那个文件或目录」。

推荐用通配符遍历，并跳过公共库与 `17`：

```bash
shopt -s nullglob
for s in tpm2_scenario_*.sh; do
  [[ "$s" == tpm2_scenario_common.inc.sh ]] && continue
  [[ "$s" == *17_optional* ]] && continue
  echo "==== $s ===="
  "./$s" || echo "FAIL $s (exit $?)"
done
```

若希望**固定顺序**（不依赖文件名排序），可显式列出：

```bash
for s in \
  tpm2_scenario_01_health_capabilities.sh \
  tpm2_scenario_02_random_entropy.sh \
  tpm2_scenario_03_pcr_read.sh \
  tpm2_scenario_04_nv_plain_lifecycle.sh \
  tpm2_scenario_05_rsa_persistent_sign_verify.sh \
  tpm2_scenario_06_hash_hmac.sh \
  tpm2_scenario_07_rsa_encrypt_decrypt.sh \
  tpm2_scenario_08_policy_session_basic.sh \
  tpm2_scenario_09_context_save_load_flush.sh \
  tpm2_scenario_10_clock_read_gettime.sh \
  tpm2_scenario_11_object_certify.sh \
  tpm2_scenario_12_aes_encryptdecrypt.sh \
  tpm2_scenario_13_loadexternal_rsa_pem.sh \
  tpm2_scenario_14_ecc_ecdh_keygen.sh \
  tpm2_scenario_15_nv_counter_increment.sh \
  tpm2_scenario_16_nv_extend.sh \
  tpm2_scenario_18_incremental_selftest_testparms.sh \
  tpm2_scenario_19_pcr_policy_locality.sh \
  tpm2_scenario_20_raw_send_twpm_negative.sh \
  tpm2_scenario_21_policy_restart_object_changeauth.sh \
  tpm2_scenario_22_nv_readwritelock.sh \
  tpm2_scenario_24_gettime.sh \
  tpm2_scenario_25_ecdh_zgen.sh \
  tpm2_scenario_26_policy_or_unseal.sh \
  tpm2_scenario_27_audit_and_ac.sh \
  tpm2_scenario_28_duplicate_rewrap_import.sh \
  tpm2_scenario_29_makecredential_activatecredential.sh \
  tpm2_scenario_30_quote_attest.sh \
  tpm2_scenario_31_policyauthorize_policysigned.sh \
  tpm2_scenario_32_certifycreation_certifyx509.sh \
  tpm2_scenario_33_nv_policy_and_lock_paths.sh \
  tpm2_scenario_34_duplicate_import_advanced.sh \
  tpm2_scenario_35_quote_advanced.sh
do
  echo "==== $s ===="
  "./$s" || echo "FAIL $s (exit $?)"
done
```

需要**单独**验证 `scenario_17` 时（**危险**，勿在生产 TPM 上试）：

```bash
export TPM2_SCENARIO_ALLOW_SHUTDOWN=1
./tpm2_scenario_17_optional_shutdown_startup.sh
```

### 5b. 统一总脚本 `tpm2_run_all_scenarios.sh`（推荐）

按**固定顺序**依次执行各 `tpm2_scenario_*.sh`（与上文「显式列出」顺序一致），**不含** `tpm2_scenario_common.inc.sh`；**默认不含** `scenario_17`。任一脚本失败会记数，全部跑完后若有失败则总脚本 **`exit 1`**。子进程继承当前环境的 `TPM2TOOLS_TCTI`、`TPM_OWNER_AUTH`、`TPM2_SCENARIO_SKIP_RAW_SEND` 等。

总脚本**开头**会 **`source tpm2_scenario_common.inc.sh` 并调用一次 `pick_tcti`**，再 **`export TPM2TOOLS_TCTI`**，避免子 `bash` 与父环境默认 TCTI 不一致。若 **`TPM2TOOLS_TCTI` 未设置**且本机**没有** `/dev/tpmrm*`、`/dev/tpm*` 等字符设备，会直接报错退出（常见于**未做 TPM 透传的 WSL2**、无设备的 SSH 跳板机）；请在**能看到 TPM 设备节点**的环境跑，或显式 **`export TPM2TOOLS_TCTI=...`**（含 swtpm 等非 device TCTI）。不需要该行为时设 **`TPM2_RUN_ALL_SKIP_TCTI_BOOTSTRAP=1`**。

基础用法：

```bash
cd /path/to/pfr_tpm_development/applications/tpm_app/tools
export TPM2TOOLS_TCTI=device:/dev/tpmrm0
export TPM_OWNER_AUTH='...'   # 需要时
# export TPM2_RUN_ALL_FLUSH_BETWEEN=1   # 可选：每个场景前后 flush transient/session
./tpm2_run_all_scenarios.sh
```

按 hash 算法遍历（每个算法完整跑一轮场景）：

```bash
export TPM2_RUN_ALL_HASH_ALGS="sha256 sha384 sha512"
./tpm2_run_all_scenarios.sh
```

单脚本指定算法（例如只验证 certify/gettime 路径）：

```bash
export TPM2_SCENARIO_HASH_ALG=sha384
./tpm2_scenario_11_object_certify.sh
./tpm2_scenario_24_gettime.sh
```

跑完所有场景后再跑 **`tpm2_acceptance_pi.sh`**（验收脚本自己的开关仍用 `TPM2_ACCEPTANCE_*`，请事先 `export`）：

```bash
export TPM2_ACCEPTANCE_INCLUDE_EXTENDED_SCENARIOS=1
export TPM2_ACCEPTANCE_INCLUDE_RAW_SEND=1
export TPM2_RUN_ALL_ACCEPTANCE=1
./tpm2_run_all_scenarios.sh
```

在列表**末尾**追加 **`scenario_17`**（shutdown/startup，**危险**；脚本内仍须 `TPM2_SCENARIO_ALLOW_SHUTDOWN=1` 才会真执行）：

```bash
export TPM2_SCENARIO_ALLOW_SHUTDOWN=1
export TPM2_RUN_ALL_INCLUDE_SHUTDOWN=1
./tpm2_run_all_scenarios.sh
```

## 脚本与 TwPM 对应说明

以下按**业务场景**分组，对应 TwPM 文档里「推荐 / 可选」的**语义大类**，**不是** 126 条逐条 1:1 的 verdict 复现。

| 脚本 | TwPM 相关 case 语义 |
|------|---------------------|
| `tpm2_scenario_01_health_capabilities.sh` | 健康与能力：`get-test-result`，`selftest`，`get-capability-*`（含 **`properties-variable`**），`read-clock`，**`stir-random-4bytes`** + 16B `stir-random` |
| `tpm2_scenario_02_random_entropy.sh` | 随机数：`get-random-8` / `get-random-32-fragmented` 同类 |
| `tpm2_scenario_03_pcr_read.sh` | 常规 **`pcrread`**；**`pcr-read-empty-selection`** 见 **`20`**（`tpm2_send` 原始包） |
| `tpm2_scenario_04_nv_plain_lifecycle.sh` | NV 普通索引：`nv-read-public-owner`，`tbl-nv-definespace` / `write` / `read` / `undefinespace`；默认 `NV_IDX=0x0180FF02` |
| `tpm2_scenario_05_rsa_persistent_sign_verify.sh` | RSA 持久化签名链：`createprimary`，`create`，`load`，`evictcontrol`，`readpublic`，`sign`，`verifysignature`；默认 `PERSIST=0x8100FF02` |
| `tpm2_scenario_06_hash_hmac.sh` | `tbl-hash`，`tbl-hmac` |
| `tpm2_scenario_07_rsa_encrypt_decrypt.sh` | `tbl-rsa-encrypt`，`tbl-rsa-decrypt` |
| `tpm2_scenario_08_policy_session_basic.sh` | `tbl-startauthsession`，`tbl-policypassword`，`tbl-policygetdigest`，`tbl-flushcontext` |
| `tpm2_scenario_09_context_save_load_flush.sh` | `tbl-contextsave`，`tbl-contextload`，`tbl-flushcontext` |
| `tpm2_scenario_10_clock_read_gettime.sh` | `read-clock`；`tbl-gettime` 仅说明（`tpm2_gettime` 需 endorsement 密钥链，见 man，脚本内不盲调） |
| `tpm2_scenario_11_object_certify.sh` | `tbl-certify` |
| `tpm2_scenario_12_aes_encryptdecrypt.sh` | `tbl-encryptdecrypt`（AES128CFB） |
| `tpm2_scenario_13_loadexternal_rsa_pem.sh` | `tbl-loadexternal`（OpenSSL PEM） |
| `tpm2_scenario_14_ecc_ecdh_keygen.sh` | `tbl-ecc-parameters`，`tbl-ecdh-keygen`，`tbl-ecc-ephemeral`（无 ECC 则 SKIP） |
| `tpm2_scenario_15_nv_counter_increment.sh` | `tbl-nv-increment` + NV counter 定义；默认 `NV_IDX=0x0180FF03` |
| `tpm2_scenario_16_nv_extend.sh` | `tbl-nv-extend`；**未设置 `NV_IDX` 时**在 **`0x0180FF06`–`0x0180FF1F`** 内自动选第一个空闲索引（避免与残留或其它场景默认冲突）；显式 **`NV_IDX=...`** 时要求该索引未占用 |
| `tpm2_scenario_17_optional_shutdown_startup.sh` | `shutdown` / `startup` 状态机；**默认 SKIP**；仅当 `TPM2_SCENARIO_ALLOW_SHUTDOWN=1` 时执行（**危险**） |
| `tpm2_scenario_18_incremental_selftest_testparms.sh` | `tbl-incrementalselftest`，`tbl-testparms` |
| `tpm2_scenario_19_pcr_policy_locality.sh` | **Trial** 策略会话 + **`tpm2_policypcr`**（`sha256:0`，digest 与 session 一致）+ **`tpm2_policylocality`**（**`zero`**；无该子命令则 SKIP）。不含「用策略会话授权真实 object」的全链（见下） |
| `tpm2_scenario_20_raw_send_twpm_negative.sh` | **`tpm2_send`** 发 TwPM 对齐负例包：**`pcr-read-empty-selection`**、**`pcr-extend-invalid-handle`**、**`unknown-command`**、**`malformed-size-short-header`**（校验响应 **RC** 落在允许集；无 **`tpm2_send`** 或设 **`TPM2_SCENARIO_SKIP_RAW_SEND=1`** 则 SKIP） |
| `tpm2_scenario_21_policy_restart_object_changeauth.sh` | **`tbl-policyrestart`** + **`tpm2_changeauth`**（子密钥口令 **`scen21pw`**，等价 **`tbl-objectchangeauth`** 主机路径） |
| `tpm2_scenario_22_nv_readwritelock.sh` | **`tbl-nv-readlock` / `tbl-nv-writelock`**：若存在 **`tpm2_nvreadlock`/`tpm2_nvwritelock`** 则调用，否则 SKIP；默认 **`NV_IDX=0x0180FF05`** |
| `tpm2_scenario_24_gettime.sh` | **`tbl-gettime`**：背书 **`createprimary -C e`** + RSA 子密钥，**`tpm2_gettime`** 输出签名与 attestation；**`TPM_ENDORSEMENT_AUTH`** / **`TPM2_SCENARIO_SKIP_GETTIME`**；背书不可用则 **SKIP** |
| `tpm2_scenario_25_ecdh_zgen.sh` | **`tbl-ecdh-zgen`**：ECC ECDH primary 上 **`tpm2_ecdhkeygen`** + **`tpm2_ecdhzgen`**；无 ECC / 无命令 / 失败则 **SKIP** |
| `tpm2_scenario_26_policy_or_unseal.sh` | **`tbl-policyor`**：`policypcr` digest 与 **`policypassword`** digest **OR**，**`keyedhash`** 密封对象 + **password 分支** **`unseal`** |
| `tpm2_scenario_27_audit_and_ac.sh` | **`tbl-setcommandcodeauditstatus`** / **`tbl-getcommandauditdigest`** / **`tbl-getsessionauditdigest`**（背书 **`-C e`** 签名密钥 + **`--audit-session`**）；**`tbl-ac-*`**：将 **`TPM2_CC_AC_GetCapability` / `AC_Send` / `Policy_AC_SendSelect`** 加入 Owner 审计表再 **`getcommandauditdigest`**，**EXIT 时 clear-list**；**不**执行 **`tpm2_clear`** |
| `tpm2_scenario_28_duplicate_rewrap_import.sh` | 对象迁移链路：**`duplicate`** + **`import`**（同 TPM 内 old/new parent 迁移）；transient retry 同前。**`sha384`/`sha512`**（或 **`TPM2_SCENARIO_28_CLEAN_TRANSIENTS=1`**）：先 **`tpm2_tool_contextsave`** → flush → load；否则 **persist** 时用 **`tpm2_evict_try_persistent_out`** 写 **`-o` 序列化 persistent 上下文** 到 **`oldparent.ctx`** 供 **`tpm2_create -C`**（裸句柄不可靠，见 tpm2_evictcontrol(1) `-o`）。子密钥 **`nameAlg`** 在父为 **`sha384`/`sha512`** 时默认 **`sha256`**（可用 **`TPM2_SCENARIO_28_CHILD_NAME_ALG`** 覆盖）。EXIT/PASS 时 **evict** 回收句柄。 |
| `tpm2_scenario_29_makecredential_activatecredential.sh` | 凭据激活：**`makecredential`** + **`activatecredential`**（EK/AK）；**activatecredential** 先 **plain** 再 **endorse PolicySecret**（policy 会话 **`-g`** 默认 **sha256**）；**EK/AK `nameAlg`** 在 **sha384/sha512** 场景默认 **sha256**（**`TPM2_SCENARIO_29_EK_NAME_ALG`** / **`TPM2_SCENARIO_29_AK_NAME_ALG`** 可覆盖）；**sha384/sha512** 时若已设 **`TPM2TOOLS_TCTI`** 则 **`makecredential`** 优先走该 TCTI 再回退 **`none`**；**`makecredential`** 前刷新 **`ak.name`**。 |
| `tpm2_scenario_30_quote_attest.sh` | 平台证明链路：**`quote`** + **`checkquote`**（PCR 报告与签名校验）；关键步骤内置 transient retry（`flushcontext -s/-t` + `sleep 1`） |
| `tpm2_scenario_31_policyauthorize_policysigned.sh` | 策略授权长链：**`policysigned`** + **`policyauthorize`**（兼容参数风格，产出策略 digest） |
| `tpm2_scenario_32_certifycreation_certifyx509.sh` | 创建证明链：**`certifycreation`** + **`tpm2_certifyX509certutil`**（partial cert）+ （罕见）**`tpm2_certify[xX]509`** TPM 封装 |
| `tpm2_scenario_33_nv_policy_and_lock_paths.sh` | NV policy + lock 路径（`policypassword` digest、policy read/write、readlock/writelock 尝试） |
| `tpm2_scenario_34_duplicate_import_advanced.sh` | duplicate/import 多轮 **`nameAlg`**（与 **`scenario_28`** 相同 **`dup.policy` + policy duplicate 会话）；**`TPM2_SCENARIO_VERBOSE_SC34=1`** |
| `tpm2_scenario_35_quote_advanced.sh` | quote 高阶组合（多 PCR 选择 + 多 nonce） |

## TPM / TCTI 出现 `tcti_device_receive` / `errno 14` / `0xA000A`

### 现象与结论

- 常见报错：`tcti_device_receive`、`errno 14 (EFAULT)`、`0xA000A`、`StartAuthSession` 偶发失败。
- 这类问题通常来自 **内核 TPM 驱动 / TCTI 传输层不稳定**（`tpm_tis` / `tpmrm` / `tabrmd` 路径），不属于某个单独场景脚本业务逻辑错误。

### 快速排查顺序（建议按此执行）

1. 固定单一 TCTI 重试（避免混用）：
   - `export TPM2TOOLS_TCTI=device:/dev/tpmrm0`（或 `tpmrm1` / `tpm0`）
2. 关闭其它 TPM 占用进程，场景之间加短暂间隔（如 `sleep 1`）。
3. 若设备节点路径不稳定，尝试 `tabrmd`（安装 `tpm2-abrmd` 后）。
4. 仍不稳定时，重载 TPM 驱动或重启系统后再测。

### 自动选路规则与相关开关

- 未设置 `TPM2TOOLS_TCTI` 时，脚本默认探测顺序：
  - 先探测 **`/dev/tpm0..5`、`/dev/tpmrm0..5`**（`getrandom + startauthsession --policy`）
  - 再尝试可选的 **`tabrmd`**（未安装则跳过；**只有 `tpmrm0` 时不必装 tabrmd**）
- 常用控制开关：
  - `TPM2_SCENARIO_PREFER_TABRMD=1`：优先尝试 `tabrmd`
  - `TPM2_SCENARIO_LEGACY_PICK_TCTI=1`：回到旧行为（按节点存在性选路，不做探测）
  - `TPM2_SCENARIO_SKIP_TCTI_PROBE=1`：跳过 policy session 探测
  - `TPM2_SCENARIO_FORCE_DEVICE_TCTI=1`：已选 `device:/dev/tpmrm*` 时不自动切到 `tabrmd`
  - `TPM2_SCENARIO_STRICT_TCTI=1`：探测失败即退出，不回退
  - `TPM2_SCENARIO_VERBOSE_PICK_TCTI=1`：打印探测/回退细节，便于定位
  - `TPM2_SCENARIO_NO_BLIND_TCTI=1`：禁用最后的“盲选设备节点”兜底

### 备注

- 自动选路策略调整可能改变“选中哪个设备节点”或“何时失败”，看起来像“脚本改坏了”。
- 若底层传输不稳定，切回 `TPM2_SCENARIO_LEGACY_PICK_TCTI=1` 只能对齐旧行为，**不保证消除 `0xA000A`**。

## 常见兼容问题（按脚本整理）

### `scenario_14` / `scenario_25`（ECC）

- **现象**：
  - `CreatePrimary` 报 `0x2D2`（scheme 不兼容）
  - `ECDH_ZGen` 报 `0x182`（attributes 不兼容）
  - `tpm2_ecdhkeygen` 参数不兼容（`-t` vs `-o`）
- **处理**：
  - 自动优先尝试兼容模板（如 `ecc256` / `ecc256:null`）
  - `createprimary` 后立即 `readpublic` 校验 context
  - 自动识别 `tpm2_ecdhkeygen` 参数风格（新旧版本）
  - `scenario_25` 默认使用 `unrestricted decrypt` ECC key（可由 `TPM2_SCENARIO_ECC_PRIMARY_ATTRS` 覆盖）
- **结果**：不支持 ECC 或命令缺失时按设计 `SKIP`，支持路径走完整正向链路。

### `scenario_20`（raw negative）

- **现象**：在 `tpmrm` 路径出现短响应/无响应，或被 `tpm2_send` parser 拒绝。
- **处理**：
  - `no/short response` 默认接受（`TPM2_SCENARIO_RAW_ACCEPT_SHORT=1`）
  - parser 拒绝记为 `SKIP`，不记 `FAIL`
- **严格模式**：`export TPM2_SCENARIO_RAW_ACCEPT_SHORT=0`。

### `scenario_21`（policy restart + changeauth）

- **现象**：部分 `tpm2-tools` 版本对 `flushcontext <ctx-file>` 不兼容。
- **处理**：统一使用 `tpm2_flush_context` 兼容封装（内部尝试多种参数风格）。

### hash 遍历（`run_all` + 单脚本）

- **现状**：主要对象/签名/哈希路径已支持 `TPM2_SCENARIO_HASH_ALG`，`run_all` 支持 `TPM2_RUN_ALL_HASH_ALGS` 多算法遍历。
- **注意**：
  - 并非所有 `sha256` 字面量都可机械替换
  - 策略 digest / PCR bank / 老版本 `tpm2-tools` 语法兼容路径可能保留固定算法
  - 建议按 `sha256 -> sha384 -> sha512` 渐进验证

### `scenario_26`（policyor + unseal）

- **现象**：
  - `policyor build failed` / `Invalid or Unspecified policy digest algorithm`
  - `0x1C4`（参数上下文不匹配）
  - `tpm2_create` 报 `Cannot specify -G and -i together`
  - 会话链路偶发 `0xA000A`
- **处理**：
  - 使用兼容 `policyor` 语法：`-l "sha256:policy.pass,policy.pcr"`
  - 在 trial `policyor` 前先执行一次 `tpm2_policypassword`
  - `tpm2_create` 密封对象使用文件输入 `-i`，不再与 `-G` 冲突
  - 保留会话重试 + `flushcontext -s/-t` + `sleep 1`
- **结果**：保持完整正向链路（非负测、非阉割）并已通过验证。

### `scenario_27`（command audit + AC）

- **现象**：
  - 签名子密钥模板与属性组合在部分工具版本冲突
  - `setcommandauditstatus` / `getcommandauditdigest` 偶发 `0xA000A`
- **处理**：
  - 统一签名子密钥模板：`-G rsa2048:rsassa-sha256:null`
  - 统一签名属性：`fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign`
  - 审计命令增加重试封装（`_scas_retry` / `_gcad_retry`）
  - 重试间执行 `flushcontext -s/-t` + `sleep 1`
- **结果**：完整通过（命令审计 + 会话审计），仍为正向功能测试。

### `scenario_29`（makecredential / activatecredential，EK+AK）

- **现象**：
  - `Esys_StartAuthSession` / `tpm2_createak` 报 **`0x7000B`**（ESAPI: bad value）
  - `Unsupported hash algorithm (16384)`（`16384 == 0x4000`；与 **`128 << 7`** 同值，常与 **AES 128 位密钥参数**被误当成 **哈希算法 ID** 的 host 侧解析问题一起出现）
- **含义**：
  - 脚本的 **`tpm2_create` / createloaded** 路径若先失败，才会落到 **`tpm2_createak`**；尾部日志若全是 **`createak`**，请看 **`.ak.err.log` 开头**或脚本打印的 **head**，那里通常是真正的 **`tpm2_create`** 失败原因（如 **`0x902`**、背书口令、模板不兼容）。
  - **`createak` + 16384** 多数是 **`tpm2-tools` / `libtss2-esys` / OpenSSL 组合版本不一致**或已知 ESYS 会话加密路径 bug，**不是** TwPM 宣告支持算法 `16384`。
- **处理**：
  - 同一发行版上 **`tpm2-tools` 与 `libtss2-*` 成套升级**（避免混用旧 ESYS 与新 tools）。
  - 背书层次已设口令时设置 **`TPM_ENDORSEMENT_AUTH`**；Owner 回退路径需要 **`TPM_OWNER_AUTH`**；必要时 **`TPM2_SCENARIO_AK_PARENT_AUTH`**。
  - 脚本已固定 **`tpm2_createak -g sha256`**；自定义 **`TPM2_SCENARIO_HASH_ALG`** 仅影响 **`tpm2_create`** 路径，且会过滤到 **sha256/sha384/sha512**。
  - **`activatecredential`**：脚本 **先** 无 **`session:`** 的 plain 路径（本脚本 **`tpm2_createprimary` EK 无 `-L`** → **空 authPolicy**）；**再** **`PolicySecret(-c e)`**；policy 会话 **`-g`** 默认 **sha256**（避免 **`TPM2_SCENARIO_POLICY_HASH_ALG`** 随 **`sha512`** 导致 **`0xA9D`**）；覆盖用 **`TPM2_SCENARIO_29_ENDORSE_POLICY_HALG`**。**`makecredential`** 前 **`tpm2_readpublic -n ak.name`** 刷新 **AK 名称**。**EK 的 `tpm2_createprimary -g`（nameAlg）** 与 **AK 的 `tpm2_create -g`** 在 **`sha384`/`sha512`** 场景默认 **`sha256`**（与 **AK 签名 `-G …rsassa-sha512…`** 解耦），减轻 **Pi 上 `0x2C4`**；覆盖 **`TPM2_SCENARIO_29_EK_NAME_ALG`** / **`TPM2_SCENARIO_29_AK_NAME_ALG`**。**`makecredential`**：在 **`sha384`/`sha512`** 且已配置 **`TPM2TOOLS_TCTI`** 时优先用 **硬件 TCTI** 生成凭据包，再回退 **`TCTI=none`**，避免仅主机侧 blob 与 **`ActivateCredential`** 不一致。

### `scenario_32`（certifycreation / certifyx509）

- **现象**：`Unknown signing scheme, got: "cc.sig"`；或 **`certifycreation` 前几轮静默失败**后只剩上述报错。
- **原因（certifycreation 参数）**：新版 **`tpm2_certifycreation(1)`** 中 **`-o` = 签名输出**，**`--attestation` = 证明数据**，**`-s` = 方案**（如 **`rsassa`**）。若误用旧写法 **`-o cc.attest -s cc.sig`**，会把 **`cc.sig`** 当成 scheme。
- **原因（更常见根因）**：**`tpm2_create(1)`** 里 **`-d` = `--creation-hash`（摘要文件）**，**`--creation-data` = creation 数据**；**`-c` = `--key-context`（CreateLoaded）**。若把 **`creation.data` 绑到 `-d`、把摘要路径绑到 `-c`**，则 **`creation.hash` 内容不对或为 CreateLoaded 路径**，**`certifycreation` 会先失败**；脚本若再回退错误 **`legacy`** 调用就会出现 **`cc.sig`** 当 scheme 的二次报错。
- **处理**：子密钥创建改为 **`--creation-data` + `-t` + `-d creation.hash`**；**`certifycreation`** 固定使用 **`--attestation` + `-o cc.sig`**（可选 **`-s rsassa`**），失败时保留 **`cc.err.log`**。
- **certify X509**：多数发行版 **没有** **`tpm2_certifyx509`** TPM 封装命令；脚本默认尽量调用 **`tpm2_certifyX509certutil(1)`** 生成 **`scen32_partial_x509.der`**（供 **`TPM2_CertifyX509`** 的 partial certificate 输入，**不经 TPM**）。若 PATH 里仍有 **`tpm2_certifyX509`/`tpm2_certifyx509`**，再尝试 TPM 封装路径。
- **开关**：**`TPM2_SCENARIO_SKIP_CERTIFYX509_BLOCK=1`** 跳过整段 X509；**`TPM2_SCENARIO_REQUIRE_CERTIFYX509_HELPER=1`** 在未找到 certutil 且无 TPM 封装时 **FAIL**；**`TPM2_SCENARIO_PARTIAL_X509_OUT`** / **`_DAYS`** / **`_SUBJECT`** / **`_ISSUER`** 可覆盖 partial cert 输出与字段。

### `scenario_33`（NV policy + read/write lock）

- **现象**：**`SKIP nvwritelock` / `SKIP nvreadlock`**（**`TPM_RC_ATTRIBUTES`**）。
- **原因**：**`NV_WriteLock` / `NV_ReadLock`** 要求索引定义时带有 **`WRITESTCLEAR` 或 `WRITEDEFINE`**，以及 **`READ_STCLEAR` 或 `READDEFINE`**（TPM 2.0 Part 3）。仅有 **`policyread|policywrite|ownerread|ownerwrite`** 时锁命令必然被拒。
- **处理**：脚本默认 **`tpm2_nvdefine -a`** 增加 **`write_stclear|read_stclear`**（规范友好名带下划线；**`writestclear`** 会被工具拒绝）；若固件拒绝该组合则回退并无锁 SKIP；可用 **`TPM2_SCENARIO_NV33_ATTRS`** 覆盖属性字符串；**`TPM2_SCENARIO_VERBOSE_NV33=1`** 在锁失败时重复打印 stderr。

### `scenario_34`（duplicate / import 多轮 hash）

- **现象**：每轮 **`WARN: round hash=... failed`**。
- **原因**：与 **`scenario_28`** 相同，可迁移子密钥需要 **`dup.policy`（PolicyCommandCode TPM2_CC_Duplicate）** 且 **`tpm2_duplicate`** 必须带 **`-p session:...`**；旧 **`scenario_34`** 未建策略会话会直接失败。另：**`tpm2_import`** 的 **`-i`** 应为 **`tpm2_duplicate` 输出的加密私钥（`-r db.priv`）**，不是 **`db.pub`**。
- **处理**：脚本已与 **`scenario_28`** 对齐并修正 **`tpm2_import`**；多轮 **`sha256`/`sha384`/`sha512`** 自动去重；失败轮会打印 **stderr 摘录**；**`TPM2_SCENARIO_VERBOSE_SC34=1`** 打印完整 **`.sc34.err.log`** 尾部。
- **`summary: pass=1 fail=2` 含义**：默认跑 **多轮 nameAlg**（去重后常见 3 轮）。**`fail`** 只是 **失败轮次数**，不是脚本整体失败；只要 **`pass≥1`** 即 **`PASS scenario_34`**。许多固件/Profile 下 **`sha384`/`sha512` 作存储父密钥或子密钥 `nameAlg` 会报属性/算法不支持**，属预期差异。
- **`Esys_Create(0x2D5)` / wrong structure size**：若 **`dup.policy` 用默认 SHA256 trial（32 字节）却 **`tpm2_create -g sha384`**（需要 48 字节 `authPolicy`），会触发该 RC。脚本已对 trial / duplicate 的 **`tpm2_startauthsession` 使用 `-g "${halg}"` / `--hash-algorithm=`** 与 **`nameAlg` 对齐**。
- **trial 连 Retry 仍失败且无摘录**：旧实现把 **`tpm2_retry_transient` 包在 trial 外会丢掉 stderr**；现改为 trial / dup session **把每次 `tpm2_startauthsession` 的 stdout/stderr 记入 `.sc34.err.log`（`=== try:` 块）**。若汇总为 **`no variant succeeded`**，多为 **固件不接受该 digest 的 policy/trial 会话**（TwPM 等常 **仅实现 SHA256**），无法在栈上同时满足 **`nameAlg=sha384` 与 48B `authPolicy`**；请 **`TPM2_SCENARIO_DUP34_HALGS=sha256`**。
- **只要测 sha256**：**`export TPM2_SCENARIO_DUP34_HALGS=sha256`** 再跑，则 **`fail=0`**（若该轮成功）。

## 其他脚本

| 脚本 | 作用 | 默认行为 | 常用开关 |
|------|------|----------|----------|
| `tpm2_run_all_scenarios.sh` | 总入口，按固定顺序运行各 `tpm2_scenario_*.sh`（见 §5b） | 不含 `scenario_17`；任一失败最终 `exit 1` | `TPM2_RUN_ALL_ACCEPTANCE=1`（末尾附加 acceptance）、`TPM2_RUN_ALL_INCLUDE_SHUTDOWN=1`（末尾追加 `17`） |
| `tpm2_acceptance_pi.sh` | 综合冒烟（NV + 持久化 RSA 签名 + 核心场景组合） | 默认追加跑 `03`/`08`/`19`/`21`/`22`；默认不跑 `20`/`24`/`25`/`26`/`27` | `TPM2_ACCEPTANCE_INCLUDE_RAW_SEND=1`（含 `20`）、`TPM2_ACCEPTANCE_INCLUDE_EXTENDED_SCENARIOS=1`（含 `24`/`25`/`26`）、`TPM2_ACCEPTANCE_INCLUDE_AUDIT_AC=1`（含 `27`）、`TPM2_ACCEPTANCE_SKIP_SCENARIO_EXTRAS=1`（仅核心两项） |
| `tpm2_stress_ac_positive.sh` | AC 正例压测（`AC_GetCapability`，可选 `AC_Send`）+ RC 分布统计 | 默认仅压 `AC_GetCapability`，`AC_Send` 默认关闭 | `TPM2_STRESS_AC_ITERS`、`TPM2_STRESS_AC_SLEEP_MS`、`TPM2_STRESS_AC_INCLUDE_SEND=1`、`TPM2_STRESS_AC_HANDLE`、`TPM2_STRESS_AC_SEND_*` |
| `tpm2_stress_ac_extended.sh` | AC 扩展压测（多句柄 + 多 payload 组合） | 默认遍历内置组合；每组调用 `tpm2_stress_ac_positive.sh` | `TPM2_STRESS_AC_EXT_ITERS` |
| `tpm2_stress_audit_digest.sh` | 审计链路压测（`setcommandauditstatus` / `getcommandauditdigest` / 可选 `getsessionauditdigest`） | 默认同时压 command+session audit | `TPM2_STRESS_AUDIT_ITERS`、`TPM2_STRESS_AUDIT_SLEEP_MS`、`TPM2_STRESS_AUDIT_INCLUDE_SESSION=0/1` |
| `tpm2_stress_session_context_limits.sh` | session/context 边界压测（start/save/load/flush 循环） | 默认循环压 session context | `TPM2_STRESS_CTX_ITERS` |
| `tpm2_stress_da_longrun.sh` | DA 参数长期行为压测（错误口令连续尝试） | 默认执行长跑错误鉴权并周期采样 DA 相关属性 | `TPM2_STRESS_DA_ITERS`、`TPM2_STRESS_DA_MAXTRIES`、`TPM2_STRESS_DA_RECOVERY`、`TPM2_STRESS_DA_LOCKOUT_RECOVERY` |
| `tpm2_scenario_fieldupgrade_validate.sh` | `fieldupgrade` 前置校验模板（包签名+版本策略+TPM连通性） | 默认仅做 validate，不执行 apply | `TPM2_FIELDUPGRADE_*`；联调可设 **`TPM2_FIELDUPGRADE_DEMO_ASSETS=1`** 自动生成假包与路径 |
| `tpm2_scenario_fieldupgrade_apply.sh` | `fieldupgrade` 真实升级驱动（受护栏保护，调用外部升级命令） | 默认拒绝 apply；需显式双确认与外部命令 | `TPM2_FIELDUPGRADE_APPLY=1`、`TPM2_FIELDUPGRADE_ACK`、`TPM2_FIELDUPGRADE_ALLOW_PROD=1`、`TPM2_FIELDUPGRADE_APPLY_CMD`；同上 **`TPM2_FIELDUPGRADE_DEMO_ASSETS=1`** 可省手写路径 |
| `tpm2_scenario_powercut_consistency_driver.sh` | 断电一致性 driver 模板（需外部 power controller） | 默认执行 NV 标记写入 + 断电循环 + 重启后一致性检查 | `TPM2_POWERCUT_*` |

说明：

- `tpm2_acceptance_pi.sh` 继承当前环境里的 `TPM2TOOLS_TCTI`、`TPM_OWNER_AUTH`。
- 启用 `TPM2_ACCEPTANCE_INCLUDE_AUDIT_AC=1` 时会临时修改 Owner 审计 CC 表，脚本退出前会清理自增项。

## 未单独拆脚本的可选项

以下项目当前仍建议在 TwPM 或专用长链脚本中进一步扩展验证：

| 项目 | 当前状态 | 建议验证方式 |
|------|----------|--------------|
| `duplicate` / `rewrap` / `import` 全链路 | 已由 `scenario_28` 覆盖基础迁移链路 | 继续补齐跨层级/跨算法迁移与失败路径验证 |
| `makecredential` / `activatecredential` 全链路 | 已由 `scenario_29` 覆盖基础链路 | 继续结合 EK/AK 证书链与多工具版本做端到端验证 |
| `tbl-quote` | 已由 `scenario_30` 覆盖基础链路 | 继续扩展更多 PCR 选择和策略分支 |
| `certifycreation` / `certifyx509` | 已由 `scenario_32` 覆盖基础链路 | 继续扩展证书模板与跨工具版本参数兼容矩阵 |
| 原始 `AC_GetCapability` / `AC_Send` 正例包 | 已由 `tpm2_stress_ac_positive.sh` 覆盖基础正例压测 | 增加多 AC 句柄、不同 payload 与并发压测组合 |
| 扩展审计摘要稳定性 | 已由 `tpm2_stress_audit_digest.sh` 覆盖 command/session audit 压测 | 增加更长时长、断续重连与失败注入场景 |
| `tbl-policy*` 长链组合 | 已由 `31`/`33` 覆盖更多长链（`policyauthorize`、NV policy 路径） | 继续扩展 `policysigned` / NV 实授权失败分支与恢复路径 |
| session/context 边界 | 已由 `tpm2_stress_session_context_limits.sh` 覆盖基础压测 | 增加更高并发与更长时长运行 |
| DA 参数长期行为 | 已由 `tpm2_stress_da_longrun.sh` 覆盖基础长跑 | 增加 lockout 恢复时间窗与跨重启观测 |
| `startup-clear-cold` / `startup-clear-repeat` / `startup-state` | 默认不在主机脚本模拟 | 通过受控重启与 `scenario_17`（显式允许）进行专项验证 |
| 其他高级项（如 `fieldupgrade`） | 未单列 | 按平台能力拆分专项脚本并单独评审前置条件 |

说明：

- 这些项通常需要更长策略链、更多前置资源或平台能力，不适合作为默认冒烟场景。
- 当前 `tools/` 已覆盖高频基础路径；未覆盖项建议按“可复现、可清理、可回滚”原则逐项补齐。
