# tpm2_scenario 使用说明

路径：`pfr_tpm_development/applications/tpm_app/tools/`

## 1) 进入目录

```bash
cd /path/to/pfr_tpm_development/applications/tpm_app/tools
```

## 2) 基础环境

```bash
export TPM2TOOLS_TCTI=device:/dev/tpmrm0
# 如需 owner 口令：
# export TPM_OWNER_AUTH='your-owner-auth'
# echo spi0.1 | sudo tee /sys/bus/spi/drivers/tpm_tis_spi/unbind
# echo spi0.1 | sudo tee /sys/bus/spi/drivers/tpm_tis_spi/bind
```

## 3) 单脚本运行

```bash
./tpm2_scenario_01_health_capabilities.sh
./tpm2_scenario_06_hash_hmac.sh
# ECC 完整测试（scenario_14）→ 见文末「附录 14」
```

## 4) 运行全部场景（推荐）

- **`tpm2_run_all_scenarios.sh`**：按顺序跑绝大部分 `tpm2_scenario_*.sh`，默认三轮 hash（`sha256` / `sha384` / `sha512`）。开头会选 TCTI 并 `export` 给子脚本。适合 CI / 大覆盖面回归。
- **`tpm2_acceptance_pi.sh`**：先做脚本内 NV + 持久 RSA，再默认跑 5 个场景（03/08/19/21/22）。与 **run_all** 不是同一套用例。`TPM2_RUN_ALL_ACCEPTANCE=1` 时由 `run_all` 在**全部子场景结束后**再跑一次。extras 要找齐 `tpm2_scenario_*.sh`：可设 `TPM2_ACCEPTANCE_TOOLS_DIR`，不设时也会从脚本目录、`cwd` 向上搜；找不到就设目录或 `TPM2_ACCEPTANCE_SKIP_SCENARIO_EXTRAS=1`。

```bash
./tpm2_run_all_scenarios.sh
```

常用开关：

```bash
# 每个场景前后 flush transient/session（缓解上下文堆积）
export TPM2_RUN_ALL_FLUSH_BETWEEN=1

# 全部场景后再跑 acceptance
export TPM2_RUN_ALL_ACCEPTANCE=1
```

新增高级场景（`31~35`）已默认包含在 `run_all` 中，直接执行：

```bash
./tpm2_run_all_scenarios.sh
```

## 5) 按 hash 算法遍历

默认会遍历 `sha256 sha384 sha512`。
可按 `sha256/sha384/sha512` 逐轮执行：

```bash
export TPM2_RUN_ALL_HASH_ALGS="sha256 sha384 sha512"
./tpm2_run_all_scenarios.sh
```

单脚本指定算法：

```bash
export TPM2_SCENARIO_HASH_ALG=sha384
./tpm2_scenario_11_object_certify.sh
```

## 6) 常用环境变量（仅使用层）

各变量在仓库里都有对应逻辑；**单跑某个场景时**一般只会用到其中一部分。未写明的默认值见 `tpm2_scenario_common.inc.sh` 文件头。

**多数场景会用**：`TPM2TOOLS_TCTI`、`TPM_OWNER_AUTH`、`TPM_ENDORSEMENT_AUTH`、`TPM2_SCENARIO_HASH_ALG`、`TPM2_SCENARIO_POLICY_HASH_ALG`、`TPM2_SCENARIO_TRACE=1`（调试用）。

**仅 run_all**：`TPM2_RUN_ALL_HASH_ALGS`、`TPM2_RUN_ALL_FLUSH_BETWEEN=1`、`TPM2_RUN_ALL_ACCEPTANCE=1`。

**仅 acceptance 附加场景**：`TPM2_ACCEPTANCE_TOOLS_DIR`、`TPM2_ACCEPTANCE_SKIP_SCENARIO_EXTRAS=1`。

更多见 `tpm2_scenario_common.inc.sh`（TCTI、`TPM2_SCENARIO_SKIP_*` 等）。

## 7) 压测脚本运行示例

### 7.1 新增压测脚本

| 脚本 | 说明 | 宏说明 |
|------|------|--------|
| `tpm2_stress_ac_positive.sh` | 用 tpm2_send 压 AC 正路（默认 AC_GetCapability）。 | 常用 `TPM2_STRESS_AC_ITERS`（默认 200）；其它 `TPM2_STRESS_AC_*` 见脚本开头。 |
| `tpm2_stress_ac_extended.sh` | 多句柄、多 payload 组合压 AC（内含 Send）。 | `TPM2_STRESS_AC_EXT_ITERS`（默认 50）。 |
| `tpm2_stress_audit_digest.sh` | 压命令审计（及默认的会话审计）；`TPM2_STRESS_AUDIT_INCLUDE_SESSION=0` 只压 command。 | `TPM2_STRESS_AUDIT_ITERS` / `TPM2_STRESS_AUDIT_INCLUDE_SESSION` / `TPM2_STRESS_AUDIT_SLEEP_MS`（默认见脚本）。 |
| `tpm2_stress_session_context_limits.sh` | 反复 session：有 `tpm2_contextsave/load` 时做 save→load；否则降级为 start+flush（与 scenario_09 缺命令时一致）。 | `TPM2_STRESS_CTX_ITERS`；`TPM2_STRESS_CTX_SESSION_KIND`；`TPM2_STRESS_CTX_REQUIRE_SAVELOAD=1` 在无 save/load 命令时直接失败。 |
| `tpm2_stress_da_longrun.sh` | 错密反复 sign，压 DA / dictionarylockout。 | 常用 `TPM2_STRESS_DA_ITERS`；锁屏相关 `TPM2_STRESS_DA_*` 见脚本开头。 |

运行示例：

```bash
./tpm2_stress_ac_positive.sh
TPM2_STRESS_AC_EXT_ITERS=100 ./tpm2_stress_ac_extended.sh
TPM2_STRESS_AUDIT_ITERS=200 ./tpm2_stress_audit_digest.sh
TPM2_STRESS_AUDIT_INCLUDE_SESSION=0 ./tpm2_stress_audit_digest.sh
TPM2_STRESS_CTX_ITERS=120 ./tpm2_stress_session_context_limits.sh
TPM2_STRESS_DA_ITERS=300 ./tpm2_stress_da_longrun.sh
```

### 7.2 需要“脚本 + 外部条件”的两个模板

`fieldupgrade` 校验驱动（不执行真实升级）。**一键联调**（脚本内自动生成假包与路径，无需手写 `export` 路径）：

```bash
export TPM2TOOLS_TCTI=device:/dev/tpmrm0
TPM2_FIELDUPGRADE_DEMO_ASSETS=1 ./tpm2_scenario_fieldupgrade_validate.sh
```

**测试目的：** 在不准备真实固件包的前提下，验证「demo 包路径 + `openssl` 对 `fw.bin` 的 SHA256 验签 + 版本号策略 + 当前 TCTI 下 TPM 可达（`getrandom`）」整条校验链是否与脚本逻辑一致。

**说明：** 出现 `signature verify: OK`、`current`/`target` 日志且 `PASS` 即表示本机 **validate 联调成功**。脚本**不读取** `manifest.json` 内容；也**不代表**真实升级包、产线密钥或厂商升级工具已验证。

手动指定包路径时（与旧用法相同）：

```bash
TPM2_FIELDUPGRADE_BUNDLE=/path/fw.bin \
TPM2_FIELDUPGRADE_MANIFEST=/path/manifest.json \
TPM2_FIELDUPGRADE_SIGNATURE=/path/fw.sig \
TPM2_FIELDUPGRADE_PUBKEY=/path/pub.pem \
TPM2_FIELDUPGRADE_CURRENT_VERSION=100 \
TPM2_FIELDUPGRADE_TARGET_VERSION=101 \
./tpm2_scenario_fieldupgrade_validate.sh
```

`fieldupgrade` 真实升级驱动（危险，需显式双确认 + 外部升级命令）。**仅流程联调**（脚本内 demo 包 + 假 `APPLY_CMD`）：

```bash
export TPM2TOOLS_TCTI=device:/dev/tpmrm0
TPM2_FIELDUPGRADE_DEMO_ASSETS=1 \
TPM2_FIELDUPGRADE_APPLY=1 TPM2_FIELDUPGRADE_ACK=I_UNDERSTAND_RISK TPM2_FIELDUPGRADE_ALLOW_PROD=1 \
TPM2_FIELDUPGRADE_APPLY_CMD='echo mock apply' \
TPM2_FIELDUPGRADE_REBOOT_WAIT_MS=1000 \
./tpm2_scenario_fieldupgrade_apply.sh
```

**测试目的：** 在**不刷写真实固件**的前提下，验证 apply 脚本的**护栏**（`APPLY` / `ACK` / `ALLOW_PROD`）、与 validate 相同的**验签与版本策略**、**升级前快照** → **执行 `APPLY_CMD`** → **等待 `REBOOT_WAIT_MS`** → **升级后 TPM 再探测** 的完整流程能否跑通。

**说明：** 日志中依次出现 `pre-upgrade snapshot`、`APPLY_CMD=...`、`mock apply`（或你替换的假命令输出）、`post-upgrade probe` 且最终 `PASS`，即表示 **apply 壳子 + 当前 TCTI** 联调成功。`APPLY_CMD` 仅为 `echo` 时**不会**执行真实升级；上真机前须关闭 `DEMO_ASSETS`、换真实包路径与厂商提供的 **`APPLY_CMD`**，并在实验室单独评审风险。

手动路径 + 真实厂商命令时：

```bash
TPM2_FIELDUPGRADE_BUNDLE=/path/fw.bin \
TPM2_FIELDUPGRADE_MANIFEST=/path/manifest.json \
TPM2_FIELDUPGRADE_SIGNATURE=/path/fw.sig \
TPM2_FIELDUPGRADE_PUBKEY=/path/pub.pem \
TPM2_FIELDUPGRADE_CURRENT_VERSION=100 \
TPM2_FIELDUPGRADE_TARGET_VERSION=101 \
TPM2_FIELDUPGRADE_APPLY=1 \
TPM2_FIELDUPGRADE_ACK=I_UNDERSTAND_RISK \
TPM2_FIELDUPGRADE_ALLOW_PROD=1 \
TPM2_FIELDUPGRADE_APPLY_CMD="/path/vendor_upgrade_tool --bundle /path/fw.bin --sig /path/fw.sig --manifest /path/manifest.json" \
./tpm2_scenario_fieldupgrade_apply.sh
```

说明：
- **`TPM2_FIELDUPGRADE_DEMO_ASSETS=1`**：在脚本临时目录下生成 demo `fw.bin` / `manifest.json` / `fw.sig` / `pub.pem` 并**覆盖**已设的 `TPM2_FIELDUPGRADE_{BUNDLE,MANIFEST,SIGNATURE,PUBKEY}`；若版本仍为 0/0 则改为 100/101。**不要**在生产或真实包路径场景打开。
- `tpm2_scenario_fieldupgrade_apply.sh` 会再次做签名/版本策略检查。
- 默认拒绝执行 apply；必须设置 `TPM2_FIELDUPGRADE_APPLY=1` 和 `TPM2_FIELDUPGRADE_ACK=I_UNDERSTAND_RISK`。
- `TPM2_FIELDUPGRADE_APPLY_CMD` 由平台方提供，脚本只负责前后校验与流程护栏。

断电一致性 driver（需外部电源控制脚本）：

```bash
TPM2_POWERCUT_CONTROLLER_CMD=/path/powercut_controller.sh \
TPM2_POWERCUT_ROUNDS=20 \
TPM2_POWERCUT_OFF_MS=300 \
TPM2_POWERCUT_ON_WAIT_MS=3000 \
./tpm2_scenario_powercut_consistency_driver.sh
```

说明：
- `tpm2_scenario_fieldupgrade_validate.sh` 只做包签名/版本策略/TPM连通性校验，不执行 destructive apply。
- `tpm2_scenario_powercut_consistency_driver.sh` 依赖外部硬件台，`TPM2_POWERCUT_CONTROLLER_CMD` 需提供 `power_off` / `power_on` 两个动作。

---

# 附录 14：`tpm2_scenario_14_ecc_ecdh_keygen.sh` 用法（树莓派示例）

脚本测 **ECC 签验 + ECDH**；**默认跑 P256 + P384 两轮**（不含 P521）。

> **备注（TwPM / 驱动）**：当前固件/驱动**不支持 P521** 签验；`getcap` 里即便列出 P521 也不要当作必测项。日常只跑 P256+P384 即可。

## 14.1 先把脚本传到树莓派

在**有最新脚本的那台电脑**上，进入 `tpm2_scenario_14_ecc_ecdh_keygen.sh` 所在目录，执行（把 IP 换成你的 Pi）：

```bash
scp tpm2_scenario_14_ecc_ecdh_keygen.sh pi@10.10.20.118:~/Desktop/tpm2_tool/
```

同目录还需有 `tpm2_scenario_common.inc.sh`（若 Pi 上还没有，一并拷贝）：

```bash
scp tpm2_scenario_common.inc.sh pi@10.10.20.118:~/Desktop/tpm2_tool/
```

## 14.2 树莓派上跑 P256 + P384（默认）

```bash
bash ~/Desktop/tpm2_tool/tpm2_scenario_14_ecc_ecdh_keygen.sh
```

或：

```bash
cd ~/Desktop/tpm2_tool
bash tpm2_scenario_14_ecc_ecdh_keygen.sh
```

通过时末尾类似：

```text
== scenario_14 FINAL: pass=2 fail=0 ==
== RESULT: PASS (all rounds completed) ==
```

`TPM2TOOLS_TCTI` 可不手写；脚本会自动选 `/dev/tpmrm0`（需用户在 `tss` 组或有设备权限）。

## 14.3 只跑单条曲线

先 `cd ~/Desktop/tpm2_tool` 或写全路径 `bash ~/Desktop/tpm2_tool/...`。

**只跑 P256：**

```bash
TPM2_SCENARIO_ECC_ALL_CURVES=0 bash ~/Desktop/tpm2_tool/tpm2_scenario_14_ecc_ecdh_keygen.sh
```

（`TPM2_SCENARIO_ECC_CURVE` 默认就是 `p256`，可不写。）

**只跑 P384：**

```bash
TPM2_SCENARIO_ECC_ALL_CURVES=0 TPM2_SCENARIO_ECC_CURVE=p384 bash ~/Desktop/tpm2_tool/tpm2_scenario_14_ecc_ecdh_keygen.sh
```

**只跑 P521（不推荐，驱动/TwPM 不支持）：**

```bash
TPM2_SCENARIO_ECC_ALL_CURVES=0 TPM2_SCENARIO_ECC_CURVE=p521 bash ~/Desktop/tpm2_tool/tpm2_scenario_14_ecc_ecdh_keygen.sh
```

或在默认 P256+P384 之外**额外**加一轮 P521（仅软件 TPM 等环境尝试）：

```bash
TPM2_SCENARIO_ECC_INCLUDE_P521=1 bash ~/Desktop/tpm2_tool/tpm2_scenario_14_ecc_ecdh_keygen.sh
```

Pi 上纯软件 TPM 可试 P521；**TwPM 产品侧请勿依赖 P521 结果**。

