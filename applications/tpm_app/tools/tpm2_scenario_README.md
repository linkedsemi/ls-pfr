# TwPM 126 — tpm2-tools 业务场景脚本索引

路径：`pfr_tpm_development/applications/tpm_app/tools/`

## 公共库

| 文件 | 说明 |
|------|------|
| `tpm2_scenario_common.inc.sh` | 被各场景 `source`，**勿直接执行** |

## 环境变量（所有脚本通用）

| 变量 | 含义 |
|------|------|
| `TPM2TOOLS_TCTI` | 例如 `device:/dev/tpmrm1` |
| `TPM_OWNER_AUTH` | Owner 口令（若有） |
| `TPM_SIGN_KEY_AUTH` | 签名对象口令（若有，见 scenario_05） |
| `TPM2_SCENARIO_SKIP_RAW_SEND` | 设为 **`1`** 时跳过 **`tpm2_scenario_20_*`**（不发 `tpm2_send` 原始包） |
| `TPM2_ACCEPTANCE_INCLUDE_RAW_SEND` | 设为 **`1`** 时 **`tpm2_acceptance_pi.sh`** 末尾额外跑 **`20`**（默认不跑） |
| `TPM_ENDORSEMENT_AUTH` | 背书层次口令（**`24`**、`tpm2_gettime -P` 需要与 TPM 一致） |
| `TPM2_SCENARIO_SKIP_GETTIME` | 设为 **`1`** 时跳过 **`24`** |
| `TPM2_ACCEPTANCE_INCLUDE_EXTENDED_SCENARIOS` | 设为 **`1`** 时验收脚本额外跑 **`24`/`25`/`26`**（默认不跑） |
| `TPM2_SCENARIO_SKIP_AUDIT_AC` | 设为 **`1`** 时跳过 **`27`**（命令审计 + AC 审计表） |
| `TPM2_SCENARIO_SKIP_SESSION_AUDIT` | 设为 **`1`** 时 **`27`** 内跳过 **会话审计** 段（仅保留 Owner 侧命令审计） |
| `TPM2_ACCEPTANCE_INCLUDE_AUDIT_AC` | 设为 **`1`** 时验收脚本额外跑 **`27`**（**会改** Owner 命令审计 CC 表，退出前脚本会 **clear-list** 自行添加的项；默认不跑） |
| `TPM2_RUN_ALL_ACCEPTANCE` | 设为 **`1`** 时 **`tpm2_run_all_scenarios.sh`** 在全部场景结束后额外执行 **`tpm2_acceptance_pi.sh`**（验收侧的 `TPM2_ACCEPTANCE_*` 需自行事先 `export`） |
| `TPM2_RUN_ALL_INCLUDE_SHUTDOWN` | 设为 **`1`** 时在总脚本列表**末尾**追加 **`tpm2_scenario_17_optional_shutdown_startup.sh`**（**危险**；脚本内仍须 **`TPM2_SCENARIO_ALLOW_SHUTDOWN=1`** 才会真执行 shutdown/startup） |

## 树莓派上使用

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
  tpm2_scenario_27_audit_and_ac.sh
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

基础用法：

```bash
cd /path/to/pfr_tpm_development/applications/tpm_app/tools
export TPM2TOOLS_TCTI=device:/dev/tpmrm0
export TPM_OWNER_AUTH='...'   # 需要时
./tpm2_run_all_scenarios.sh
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
| `tpm2_scenario_16_nv_extend.sh` | `tbl-nv-extend`；默认 `NV_IDX=0x0180FF04` |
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

## TPM / TCTI 上出现大量 `tcti_device_receive` / `errno 14` / `0xA000A`

这通常是 **内核 `tpm_tis` / `tpmrm` 与设备不同步**（例如连续跑很多场景后句柄或会话未释放、或 `/dev/tpmrm*` 与 `/dev/tpm*` 混用）。可依次尝试：**换 TCTI**（`export TPM2TOOLS_TCTI=device:/dev/tpmrm1` 或另一编号）、**场景之间 `sleep 1`**、**关闭其它占用 TPM 的进程**、**重新加载 `tpm` 模块或重启**。与脚本逻辑无关的 `StartAuthSession` / `createprimary` 连续失败多属此类。

**自动选 TCTI**（未设置 `TPM2TOOLS_TCTI`）时，**默认**与最初脚本一致：**先**对 **`/dev/tpm0..5`**、**`/dev/tpmrm0..5`** 做 **`tpm2_getrandom` + `tpm2_startauthsession --policy`**（**`/dev/tpm*` 先于 `tpmrm*`**），**再**试 **`tabrmd`**。若在 **fTPM + `tpmrm` 上仍频繁 0xA000A**，可装 **`tpm2-abrmd`** 并设 **`TPM2_SCENARIO_PREFER_TABRMD=1`**，让 **`tabrmd` 优先**。若要**完全回到最早**「只按节点存在性、**tpmrm 先于 tpm**、**不做任何探测**」的选路，设 **`TPM2_SCENARIO_LEGACY_PICK_TCTI=1`**。若只需跳过 **policy session** 探测（仍要求 **`tpm2_getrandom` 能打开设备**），可设 **`TPM2_SCENARIO_SKIP_TCTI_PROBE=1`**。

说明：**`tpmrm` + `StartAuthSession` / 0xA000A** 来自 **内核 / TCTI 与 TPM 栈**，不是某个业务 case 脚本写错；此前对话里你已在 **未大改 `pick_tcti` 时** 出现过同类日志。后来为缓解该问题多次调整 **自动选 TCTI 顺序与探测**，会改变**选用哪条设备节点**或**更早失败**，容易让人误以为「一改脚本才坏」。底层问题仍在时，**`TPM2_SCENARIO_LEGACY_PICK_TCTI=1`** 可与旧行为对齐，但 **0xA000A 本身不一定会消失**。

若已选 **`device:...tpmrm*`** 且 **`tpm2-abrmd` 的 `tabrmd` 也能通过同样的探测**，脚本会**自动改用 `tabrmd`**（同一物理 TPM 上常能消除 `nvdefine` 一类会话失败）。必须钉死 **`tpmrm`** 时设 **`TPM2_SCENARIO_FORCE_DEVICE_TCTI=1`**。未装 **`tpm2-abrmd`** 时该步会静默跳过。

若环境里**已 export** `TPM2TOOLS_TCTI=device:/dev/tpmrm1` 之类，但**该节点探测失败**，脚本会**静默**改选其它 `tpmrm*` / `tpm*`（探测与回退说明默认不打印，避免误导；排错时设 **`TPM2_SCENARIO_VERBOSE_PICK_TCTI=1`**）。若你希望**探测失败即退出**（不 fallback），可设置 **`TPM2_SCENARIO_STRICT_TCTI=1`**。

若上述**全部失败**，会 **无探测地盲选**第一个 **`/dev/tpm*`**（再 **`/dev/tpmrm*`**）。不希望盲选时设 **`TPM2_SCENARIO_NO_BLIND_TCTI=1`**。

## 其他脚本

- **`tpm2_run_all_scenarios.sh`**：总入口，按固定顺序调用各 **`tpm2_scenario_*.sh`**（见 **§5b**）；可选 **`TPM2_RUN_ALL_ACCEPTANCE`** / **`TPM2_RUN_ALL_INCLUDE_SHUTDOWN`**。
- **`tpm2_acceptance_pi.sh`**：综合冒烟（NV + 持久化 RSA 签名）；**默认**在同一 **`TPM2TOOLS_TCTI` / `TPM_OWNER_AUTH`** 下继续跑 **`03`/`08`/`19`/`21`/`22`**。**`20`（原始畸形包）** 因各主机 **RC** 可能不同，**默认不跑**；需要时设 **`TPM2_ACCEPTANCE_INCLUDE_RAW_SEND=1`**。**`24`/`25`/`26`** 设 **`TPM2_ACCEPTANCE_INCLUDE_EXTENDED_SCENARIOS=1`**。**`27`（命令审计 + AC 审计表 + 会话审计）** 设 **`TPM2_ACCEPTANCE_INCLUDE_AUDIT_AC=1`**（会短暂改 Owner 审计 CC 表，脚本退出前会清理自行添加项）。仅跑核心两项时设 **`TPM2_ACCEPTANCE_SKIP_SCENARIO_EXTRAS=1`**。

## 未单独拆脚本的可选项

以下仍建议**主要在 TwPM** 或更长策略链里验证：

- `duplicate` / `rewrap` / `import` 全链路  
- `makecredential` / `activatecredential` 全链路  
- `tbl-quote`  
- 各类 **`tbl-policy*` 组合**（`19`/`21` 仍不覆盖 **`policyor` / `policyauthorize` / NV 实授权** 等长链；见 **`20`** 的负例 **`tpm2_send`** 与 TwPM 字节对齐）  
- **`startup-clear-cold` / `startup-clear-repeat` / `startup-state`**：主机脚本仍**不**默认模拟冷/重复 Startup（**`17`** 仅 **`shutdown-clear` + `startup-clear-after-shutdown`**，且需显式允许）  
- **原始 `AC_GetCapability` / `AC_Send` 正例包**（非仅审计表登记）：需合法 **AC 句柄与参数**，仍以 **TwPM bypass** 或后续 **`tpm2_send`** 专用字节流扩展；**`27`** 已覆盖 **审计表 + `getcommandauditdigest` / `getsessionauditdigest`**  
- AC 命令、`fieldupgrade`、审计摘要等  

（需要更长策略链或平台能力。）
