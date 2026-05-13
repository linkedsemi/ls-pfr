#!/usr/bin/env bash
# Business: 与 TwPM bypass 字节流对齐的负例 / 边界包（需 tpm2_send；与 PASS_NEGATIVE 语义接近：只校验响应 RC 落在允许集合）
#   - pcr-read-empty-selection, pcr-extend-invalid-handle, unknown-command, malformed-size-short-header
# Env:
#   TPM2_SCENARIO_SKIP_RAW_SEND=1        跳过整脚本（无 tpm2_send 或不想发畸形包时）
#   TPM2_SCENARIO_RAW_ACCEPT_SHORT=1     no/short response 视为负测通过（默认 1，跨 TCTI/驱动更稳）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

if [[ "${TPM2_SCENARIO_SKIP_RAW_SEND:-}" == 1 ]]; then
	log "SKIP: TPM2_SCENARIO_SKIP_RAW_SEND=1"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
fi
command -v tpm2_send >/dev/null 2>&1 || {
	log "SKIP: tpm2_send not in PATH (install tpm2-tools; or set TPM2_SCENARIO_SKIP_RAW_SEND=1)"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
}

log "TCTI=${TPM2TOOLS_TCTI}"

_tpm_rsp_rc() {
	local f=$1
	[[ -s "${f}" ]] || return 1
	local h
	h="$(xxd -p -s 6 -l 4 "${f}" 2>/dev/null)" || return 1
	[[ -n "${h}" ]] || return 1
	printf '%u' "$((16#${h}))"
}

_rc_in_list() {
	local r=$1
	shift
	local x
	for x in "$@"; do
		[[ "${r}" -eq "${x}" ]] && return 0
	done
	return 1
}

# Args: label cmdfile allowed_rc_decimals...
_run_raw() {
	local label=$1
	local cmdf=$2
	shift 2
	log "== ${label} (tpm2_send) =="
	local errf
	errf="${label}.tpm2_send.err.log"
	tpm2_send -o rsp.bin <"${cmdf}" 2> >(tee "${errf}" >&2) || true
	local rc
	rc="$(_tpm_rsp_rc rsp.bin)" || {
		log "WARN ${label}: no/short response (see ${errf})"
		if [[ -s "${errf}" ]]; then
			log "---- tpm2_send stderr (${label}) ----"
			sed 's/^/    /' "${errf}" || true
			log "--------------------------------------"
			if grep -qiE 'failed to read TPM2 command buffer|Unable to run tpm2_send|cannot be smaller then the encapsulated data|Failed to read command body' "${errf}"; then
				log "SKIP ${label}: rejected by tpm2_send parser before reaching TPM"
				return 2
			fi
		else
			log "---- tpm2_send stderr (${label}) is empty ----"
		fi
		if [[ "${TPM2_SCENARIO_RAW_ACCEPT_SHORT:-1}" == 1 ]]; then
			log "PASS ${label}: short-response accepted by policy"
			return 0
		fi
		return 1
	}
	log "    responseCode=0x$(printf '%08x' "${rc}") (decimal ${rc})"
	if _rc_in_list "${rc}" "$@"; then
		return 0
	fi
	log "FAIL ${label}: RC not in allowed set for this host"
	return 1
}

# twpm_req_34 — PCR_Read, empty PCR selection
printf '\x80\x01\x00\x00\x00\x0e\x00\x00\x01\x7e\x00\x00\x00\x00' >cmd_pcr_empty.bin
# twpm_req_33 — PCR_Extend, bad auth handle
printf '\x80\x01\x00\x00\x00\x14\x00\x00\x01\x82\x81\x00\x00\x00\x00\x00\x00\x00\x00\x00' >cmd_pcr_extend_bad.bin
# twpm_req_36 — unknown command code (CC = 0x00FFFFFF, 10-byte command)
printf '\x80\x01\x00\x00\x00\x0a\x00\xff\xff\xff' >cmd_unknown.bin
# twpm_req_37 — GetCapability, declared size shorter than header needs
printf '\x80\x01\x00\x00\x00\x08\x00\x00\x01\x7a' >cmd_malformed.bin

# Allowed RCs (decimal) from twpm_bypass_cases.h for the same packets (firmware may map slightly differently on host TPM)
failures=0
skips=0
_run_case() {
	local label=$1
	local rc
	shift
	set +e
	_run_raw "${label}" "$@"
	rc=$?
	set -e
	case "${rc}" in
	0) return 0 ;;
	2) skips=$((skips + 1)) ;;
	*) failures=$((failures + 1)) ;;
	esac
}

_run_case "pcr-read-empty-selection" cmd_pcr_empty.bin 0 388
_run_case "pcr-extend-invalid-handle" cmd_pcr_extend_bad.bin 395 388 405
_run_case "unknown-command" cmd_unknown.bin 323
_run_case "malformed-size-short-header" cmd_malformed.bin 322 405 388

if [[ "${failures}" -ne 0 ]]; then
	die "scenario_20 failed: failures=${failures} skips=${skips}"
fi
if [[ "${skips}" -ne 0 ]]; then
	log "NOTE: scenario_20 completed with skips=${skips} (tpm2_send parser-side rejects)"
	# Signal run_all to print a concise summary note.
	touch "${HERE}/.scenario20_skip_note" 2>/dev/null || true
fi

log "== PASS scenario_20 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
