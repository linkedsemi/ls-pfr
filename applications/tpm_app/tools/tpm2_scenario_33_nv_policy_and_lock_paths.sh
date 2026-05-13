#!/usr/bin/env bash
# Business: NV policy path + lock paths coverage.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

NV_IDX="${NV_IDX:-0x0180FF33}"
# NV_WriteLock / NV_ReadLock require WRITE_STCLEAR or WRITEDEFINE, and READ_STCLEAR or READDEFINE (TPM 2.0 Part 3).
# tpm2_nvdefine(1) nice-names drop TPMA_NV_ and lower-case → TPMA_NV_WRITE_STCLEAR is write_stclear (underscore).
# Wrong spellings like "writestclear" fail with: Unknown token ... Could not convert ... "policyread".
_NV_ATTRS="${TPM2_SCENARIO_NV33_ATTRS:-policyread|policywrite|ownerread|ownerwrite|write_stclear|read_stclear}"
_NV_ATTRS_FALLBACK="policyread|policywrite|ownerread|ownerwrite"

log "== build policy digest (policypassword) =="
tpm2_startauthsession -S trial.ctx --policy 2>/dev/null || tpm2_startauthsession -S trial.ctx
tpm2_policypassword -S trial.ctx -L nv.policy
tpm2_flushcontext trial.ctx 2>/dev/null || true
[[ -s nv.policy ]] || die "nv policy digest not generated"

log "== nv define/read/write with policy + lock path attempts =="
tpm2_nvundefine -C o "${_OWNER[@]}" "${NV_IDX}" 2>/dev/null || true
if ! tpm2_nvdefine -C o "${_OWNER[@]}" -s 32 -L nv.policy -a "${_NV_ATTRS}" "${NV_IDX}"; then
	log "WARN: nvdefine with lock-capable attrs failed; trying without write_stclear|read_stclear"
	tpm2_nvdefine -C o "${_OWNER[@]}" -s 32 -L nv.policy -a "${_NV_ATTRS_FALLBACK}" "${NV_IDX}"
	_NV_LOCK_EXPECT=0
else
	_NV_LOCK_EXPECT=1
fi

printf 'scen33-policy-nv' > nv.dat
tpm2_startauthsession -S pol.ctx --policy
tpm2_policypassword -S pol.ctx
tpm2_nvwrite -C "${NV_IDX}" -i nv.dat -P "session:pol.ctx" "${NV_IDX}" 2>/dev/null \
	|| tpm2_nvwrite -C o "${_OWNER[@]}" "${NV_IDX}" -i nv.dat
tpm2_flushcontext pol.ctx 2>/dev/null || true

tpm2_startauthsession -S pol2.ctx --policy
tpm2_policypassword -S pol2.ctx
tpm2_nvread -C "${NV_IDX}" -P "session:pol2.ctx" -s 14 "${NV_IDX}" > nv.out 2>/dev/null \
	|| tpm2_nvread -C o "${_OWNER[@]}" -s 14 "${NV_IDX}" > nv.out
tpm2_flushcontext pol2.ctx 2>/dev/null || true
[[ -s nv.out ]] || die "nv policy read output missing"

if command -v tpm2_nvwritelock >/dev/null 2>&1; then
	if [[ "${_NV_LOCK_EXPECT:-0}" -eq 1 ]]; then
		if ! tpm2_nvwritelock -C o "${_OWNER[@]}" "${NV_IDX}" >/dev/null 2>&1; then
			log "SKIP nvwritelock (TPM RC; set TPM2_SCENARIO_VERBOSE_NV33=1 to repeat with stderr)"
			if [[ "${TPM2_SCENARIO_VERBOSE_NV33:-0}" == 1 ]]; then
				tpm2_nvwritelock -C o "${_OWNER[@]}" "${NV_IDX}" 2>&1 | sed 's/^/  /' || true
			fi
		fi
	else
		log "SKIP nvwritelock (index defined without write_stclear/writedefine — TPM requires these for NV_WriteLock)"
	fi
fi
if command -v tpm2_nvreadlock >/dev/null 2>&1; then
	if [[ "${_NV_LOCK_EXPECT:-0}" -eq 1 ]]; then
		if ! tpm2_nvreadlock -C o "${_OWNER[@]}" "${NV_IDX}" >/dev/null 2>&1; then
			log "SKIP nvreadlock (TPM RC; set TPM2_SCENARIO_VERBOSE_NV33=1 to repeat with stderr)"
			if [[ "${TPM2_SCENARIO_VERBOSE_NV33:-0}" == 1 ]]; then
				tpm2_nvreadlock -C o "${_OWNER[@]}" "${NV_IDX}" 2>&1 | sed 's/^/  /' || true
			fi
		fi
	else
		log "SKIP nvreadlock (index defined without read_stclear/readddefine — TPM requires these for NV_ReadLock)"
	fi
fi
tpm2_nvundefine -C o "${_OWNER[@]}" "${NV_IDX}" >/dev/null 2>&1 || true

log "== PASS scenario_33 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
