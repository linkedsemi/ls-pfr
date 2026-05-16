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
#   TPM2_RUN_ALL_FLUSH_BETWEEN=1     每个场景前后执行 tpm2_flushcontext -t/-s（缓解 0x902 对象上下文不足）
#   TPM2_RUN_ALL_COOL_DOWN_AFTER_FAIL_SECS  任一场景非 SKIP 失败后、下一场景开始前 sleep 秒数（默认 0；tpmrm 在 scenario_28 等后出现整轮 No usable TCTI 时可设 2–5）
#   TPM2_RUN_ALL_HASH_ALGS           需要遍历的 hash 算法列表（空格分隔），默认 "sha256 sha384 sha512"
#   TPM2_RUN_ALL_POLICY_PCR_FALLBACK 当本机已能 tpm2_getrandom 但 tpm2_pcrread ${HASH}:0 仍失败时（常见：未分配 SHA512 PCR bank），
#                                    本脚本对该轮 export TPM2_SCENARIO_POLICY_HASH_ALG（默认 sha256）；
#                                    对象/签名等仍用 TPM2_SCENARIO_HASH_ALG。设为 sha384 等可改回退银行。
#                                    建议在跑 run_all 前 export TPM2TOOLS_TCTI=...，与单测一致；否则探测跳过以免误判。
#   TPM2_RUN_ALL_SKIP_PCR_BANK_PROBE 设为 1 关闭上述探测（强制策略 PCR 与场景 hash 一致）。
#   TPM2_RUN_ALL_SKIP_TCTI_BOOTSTRAP 设为 1 时不在总脚本开头调用 pick_tcti（默认会调用一次并 export TPM2TOOLS_TCTI）。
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

_tpm2_run_all_any_kernel_tpm_node() {
	local d
	for d in /dev/tpmrm{0..5} /dev/tpm{0..5}; do
		[[ -c "${d}" ]] && return 0
	done
	return 1
}

# Child scenarios are invoked as `bash script.sh` from HERE; without exporting TPM2TOOLS_TCTI, some hosts
# resolve a different default TCTI than an interactive tpm2_getrandom from the same cwd. Bootstrap once.
if [[ "${TPM2_RUN_ALL_SKIP_TCTI_BOOTSTRAP:-0}" != 1 ]]; then
	# shellcheck source=tpm2_scenario_common.inc.sh
	source "${HERE}/tpm2_scenario_common.inc.sh"
	require_tpm2_tools
	if [[ -z "${TPM2TOOLS_TCTI:-}" ]] && ! _tpm2_run_all_any_kernel_tpm_node; then
		die "run_all: no TPM under /dev/tpm* (no tpmrm0–5 / tpm0–5 char devices). This environment cannot run scenarios — e.g. stock WSL2 without vTPM passthrough, or SSH to a host without TPM. Run where \"ls -l /dev/tpm*\" shows devices, use a VM with TPM, or point TPM2TOOLS_TCTI at swtpm/socket TCTI."
	fi
	pick_tcti
	export TPM2TOOLS_TCTI
	log "NOTE: run_all bootstrapped TCTI for child scenarios: ${TPM2TOOLS_TCTI}"
elif [[ -z "${TPM2TOOLS_TCTI:-}" ]]; then
	log "WARN: TPM2TOOLS_TCTI unset and TPM2_RUN_ALL_SKIP_TCTI_BOOTSTRAP=1; each child runs pick_tcti (auto)."
fi

# Keep run-all deterministic: clear ad-hoc ECC overrides from interactive shells.
unset TPM2_SCENARIO_ECC_PRIMARY_G
unset TPM2_SCENARIO_ECC_PRIMARY_HASH
unset TPM2_SCENARIO_ECC_PRIMARY_ATTRS
unset TPM2_SCENARIO_VERBOSE_ECC

failures=0
: "${TPM2_RUN_ALL_HASH_ALGS:=sha256 sha384 sha512}"

# Many TPMs implement SHA512 for object nameAlg / hash but never allocate a SHA512 PCR bank; then
# tpm2_pcrread sha512:0 fails while sha256/sha384 rounds pass. Children default TPM2_SCENARIO_POLICY_HASH_ALG
# to TPM2_SCENARIO_HASH_ALG (common.inc), so scenario_03 / policy-PCR paths break the whole round.
#
# Gate on tpm2_getrandom: without a working TCTI, pcrread fails too and would falsely suggest "no PCR bank".
_tpm2_run_all_maybe_fallback_policy_pcrs() {
	unset TPM2_SCENARIO_POLICY_HASH_ALG
	[[ "${TPM2_RUN_ALL_SKIP_PCR_BANK_PROBE:-0}" == 1 ]] && return 0
	local probe_alg=${TPM2_SCENARIO_HASH_ALG}
	case "${probe_alg}" in
	sha256 | sha384 | sha512) ;;
	*) return 0 ;;
	esac
	command -v tpm2_getrandom >/dev/null 2>&1 || return 0
	command -v tpm2_pcrread >/dev/null 2>&1 || return 0
	if ! tpm2_getrandom 1 >/dev/null 2>&1; then
		return 0
	fi
	if tpm2_pcrread "${probe_alg}:0" >/dev/null 2>&1; then
		return 0
	fi
	local fb=${TPM2_RUN_ALL_POLICY_PCR_FALLBACK:-sha256}
	case "${fb}" in
	sha256 | sha384 | sha512) ;;
	*) fb=sha256 ;;
	esac
	export TPM2_SCENARIO_POLICY_HASH_ALG="${fb}"
	log "NOTE: tpm2_pcrread ${probe_alg}:0 failed (PCR bank often absent for ${probe_alg}); using TPM2_SCENARIO_POLICY_HASH_ALG=${fb} for PCR/policy selections. Object paths still use TPM2_SCENARIO_HASH_ALG=${probe_alg}."
}

_flush_between() {
	[[ "${TPM2_RUN_ALL_FLUSH_BETWEEN:-}" == 1 ]] || return 0
	if ! command -v tpm2_flushcontext >/dev/null 2>&1; then
		log "WARN: TPM2_RUN_ALL_FLUSH_BETWEEN=1 but tpm2_flushcontext not in PATH"
		return 0
	fi
	tpm2_flushcontext -t >/dev/null 2>&1 || true
	tpm2_flushcontext -s >/dev/null 2>&1 || true
}

_run() {
	local script=$1
	local path="${HERE}/${script}"
	local scen20_note_file="${HERE}/.scenario20_skip_note"
	[[ -f "${path}" ]] || {
		log "SKIP (missing file): ${script}"
		return 0
	}
	log "================================================================================"
	log "==== ${script} ===="
	_flush_between
	if bash "${path}"; then
		log "PASS ${script}"
		if [[ "${script}" == "tpm2_scenario_20_raw_send_twpm_negative.sh" ]] \
			&& [[ -f "${scen20_note_file}" ]]; then
			log "NOTE ${script}: completed with parser-side SKIP(s); see scenario_20 output for details"
		fi
		_flush_between
	else
		local rc=$?
		if [[ "${rc}" -eq 90 ]]; then
			log "SKIP ${script} (persistent TPM object-context OOM / 0x902)"
		else
			log "FAIL ${script} (exit ${rc})"
			failures=$((failures + 1))
			if [[ "${TPM2_RUN_ALL_COOL_DOWN_AFTER_FAIL_SECS:-0}" =~ ^[1-9][0-9]*$ ]]; then
				log "NOTE: TPM2_RUN_ALL_COOL_DOWN_AFTER_FAIL_SECS=${TPM2_RUN_ALL_COOL_DOWN_AFTER_FAIL_SECS} — sleeping before next scenario"
				sleep "${TPM2_RUN_ALL_COOL_DOWN_AFTER_FAIL_SECS}"
			fi
		fi
		_flush_between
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
	tpm2_scenario_28_duplicate_rewrap_import.sh
	tpm2_scenario_29_makecredential_activatecredential.sh
	tpm2_scenario_30_quote_attest.sh
	tpm2_scenario_31_policyauthorize_policysigned.sh
	tpm2_scenario_32_certifycreation_certifyx509.sh
	tpm2_scenario_33_nv_policy_and_lock_paths.sh
	tpm2_scenario_34_duplicate_import_advanced.sh
	tpm2_scenario_35_quote_advanced.sh
)

log "tpm2_run_all_scenarios: ${#SCENARIOS[@]} scenario(s), TPM2TOOLS_TCTI=${TPM2TOOLS_TCTI:-<auto>}, HASH_ALGS=${TPM2_RUN_ALL_HASH_ALGS}"

for hash_alg in ${TPM2_RUN_ALL_HASH_ALGS}; do
	export TPM2_SCENARIO_HASH_ALG="${hash_alg}"
	_tpm2_run_all_maybe_fallback_policy_pcrs
	log "################################################################################"
	log "#### HASH ALG: ${TPM2_SCENARIO_HASH_ALG}"
	if [[ -n "${TPM2_SCENARIO_POLICY_HASH_ALG:-}" ]]; then
		log "#### POLICY/PCR HASH (override): ${TPM2_SCENARIO_POLICY_HASH_ALG}"
	fi
	for s in "${SCENARIOS[@]}"; do
		_run "${s}"
	done
done

rm -f "${HERE}/.scenario20_skip_note" 2>/dev/null || true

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
