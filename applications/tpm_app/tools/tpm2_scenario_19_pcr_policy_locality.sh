#!/usr/bin/env bash
# Business: Trial policy session + PolicyPCR / PolicyLocality（digest 与 tpm2-tools 5.x 对齐）
#   - PolicyPCR：绑定 ${TPM2_SCENARIO_POLICY_HASH_ALG}:0（默认由 TPM 读当前 PCR；也可用 -f pcr.bin）
#   - PolicyLocality：仅测 locality **zero**（与用户态 /dev/tpm* 常见命令来源一致）；
#     locality 1–4 的「满足策略」依赖平台/固件注入，本脚本不强行验收。
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

log "TCTI=${TPM2TOOLS_TCTI}"

_getpolicydigest() {
	if command -v tpm2_getpolicydigest >/dev/null 2>&1; then
		tpm2_getpolicydigest "$@"
	elif command -v tpm2_policygetdigest >/dev/null 2>&1; then
		tpm2_policygetdigest "$@"
	else
		die "tpm2_getpolicydigest / tpm2_policygetdigest not found"
	fi
}

_start_trial_session() {
	local out=$1
	if tpm2_startauthsession -S "${out}" --trial >/dev/null 2>&1; then
		return 0
	fi
	# Older tpm2-tools: trial is often the default when --policy is omitted
	tpm2_startauthsession -S "${out}"
}

log "== PolicyPCR (trial session, ${TPM2_SCENARIO_POLICY_HASH_ALG}:0, digest to file) =="
command -v tpm2_policypcr >/dev/null 2>&1 || die "tpm2_policypcr not found (install tpm2-tools)"
_start_trial_session trial_pcr.ctx
# -l: bank + indices; omit -f so TPM supplies current PCR values for the selection
tpm2_policypcr -S trial_pcr.ctx -l "${TPM2_SCENARIO_POLICY_HASH_ALG}:0" -L policy_pcr.digest
_getpolicydigest -S trial_pcr.ctx -o policy_pcr.session.digest
# digest written with -L should match session policy buffer
cmp -s policy_pcr.digest policy_pcr.session.digest || die "PolicyPCR: policy file vs session digest mismatch"
tpm2_flushcontext trial_pcr.ctx

log "== PolicyLocality zero (trial session; satisfiable from normal userspace TCTI) =="
if command -v tpm2_policylocality >/dev/null 2>&1; then
	_start_trial_session trial_loc.ctx
	tpm2_policylocality -S trial_loc.ctx -L policy_loc.digest zero
	_getpolicydigest -S trial_loc.ctx -o policy_loc.session.digest
	cmp -s policy_loc.digest policy_loc.session.digest || die "PolicyLocality: policy file vs session digest mismatch"
	tpm2_flushcontext trial_loc.ctx
else
	log "SKIP: tpm2_policylocality not in PATH (optional tool / minimal install)"
fi

log "== PASS scenario_19 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
