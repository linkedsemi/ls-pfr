#!/usr/bin/env bash
# 总入口：按固定顺序依次执行 tpm2_scenario_*.sh（与 tpm2_scenario_README.md 推荐顺序一致）。
#
# 用法（在 tools 目录或任意路径）：
#   export TPM2TOOLS_TCTI=device:/dev/tpmrm0
#   export TPM_OWNER_AUTH='...'   # 若需要
#   ./tpm2_run_all_scenarios.sh
#
# Env:
#   TPM2_RUN_ALL_ACCEPTANCE=1       全部场景跑完后额外执行 tpm2_acceptance_pi.sh（请先 export 其 TPM2_ACCEPTANCE_*）
#   TPM2_RUN_ALL_INCLUDE_SHUTDOWN=1  在列表末尾追加 tpm2_scenario_17（会改 shutdown/startup；勿在生产 TPM 默认开）
#   其余与单场景相同：TPM2_SCENARIO_SKIP_RAW_SEND、TPM_OWNER_AUTH、TPM2_SCENARIO_VERBOSE_ECC、…
#   子进程继承当前环境（含 TPM2TOOLS_TCTI）。
#
# 退出码：任一场景非 0 则最终为 1；acceptance 失败也计为失败。
set -uo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "${HERE}"

log() { printf '%s\n' "$*"; }
die() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }

[[ -f "${HERE}/tpm2_scenario_common.inc.sh" ]] || die "run from repo tools dir (missing tpm2_scenario_common.inc.sh)"

if [[ -z "${TPM2TOOLS_TCTI:-}" ]]; then
	log "WARN: TPM2TOOLS_TCTI unset; child scripts will use tpm2_scenario_common pick_tcti (auto)."
fi

failures=0
_run() {
	local script=$1
	local path="${HERE}/${script}"
	[[ -f "${path}" ]] || {
		log "SKIP (missing file): ${script}"
		return 0
	}
	log "================================================================================"
	log "==== ${script} ===="
	if bash "${path}"; then
		log "PASS ${script}"
	else
		local rc=$?
		log "FAIL ${script} (exit ${rc})"
		failures=$((failures + 1))
	fi
}

# 固定顺序（不依赖文件名排序）；不含 common.inc.sh；默认不含 17。
SCENARIOS=(
	tpm2_scenario_01_health_capabilities.sh
	tpm2_scenario_02_random_entropy.sh
	tpm2_scenario_03_pcr_read.sh
	tpm2_scenario_04_nv_plain_lifecycle.sh
	tpm2_scenario_05_rsa_persistent_sign_verify.sh
	tpm2_scenario_06_hash_hmac.sh
	tpm2_scenario_07_rsa_encrypt_decrypt.sh
	tpm2_scenario_08_policy_session_basic.sh
	tpm2_scenario_09_context_save_load_flush.sh
	tpm2_scenario_10_clock_read_gettime.sh
	tpm2_scenario_11_object_certify.sh
	tpm2_scenario_12_aes_encryptdecrypt.sh
	tpm2_scenario_13_loadexternal_rsa_pem.sh
	tpm2_scenario_14_ecc_ecdh_keygen.sh
	tpm2_scenario_15_nv_counter_increment.sh
	tpm2_scenario_16_nv_extend.sh
	tpm2_scenario_18_incremental_selftest_testparms.sh
	tpm2_scenario_19_pcr_policy_locality.sh
	tpm2_scenario_20_raw_send_twpm_negative.sh
	tpm2_scenario_21_policy_restart_object_changeauth.sh
	tpm2_scenario_22_nv_readwritelock.sh
	tpm2_scenario_24_gettime.sh
	tpm2_scenario_25_ecdh_zgen.sh
	tpm2_scenario_26_policy_or_unseal.sh
	tpm2_scenario_27_audit_and_ac.sh
)

log "tpm2_run_all_scenarios: ${#SCENARIOS[@]} scenario(s), TPM2TOOLS_TCTI=${TPM2TOOLS_TCTI:-<auto>}"

for s in "${SCENARIOS[@]}"; do
	_run "${s}"
done

if [[ "${TPM2_RUN_ALL_INCLUDE_SHUTDOWN:-}" == 1 ]]; then
	log "NOTE: TPM2_RUN_ALL_INCLUDE_SHUTDOWN=1 — appending scenario_17 (shutdown/startup)"
	_run "tpm2_scenario_17_optional_shutdown_startup.sh"
fi

if [[ "${TPM2_RUN_ALL_ACCEPTANCE:-}" == 1 ]]; then
	_run "tpm2_acceptance_pi.sh"
fi

log "================================================================================"
if [[ "${failures}" -eq 0 ]]; then
	log "PASS tpm2_run_all_scenarios (0 failures)"
	exit 0
fi
log "FAIL tpm2_run_all_scenarios (${failures} failure(s))"
exit 1
