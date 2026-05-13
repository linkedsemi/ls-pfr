#!/usr/bin/env bash
# Business: AC positive-path stress test via raw tpm2_send frames.
# Default focuses on TPM2_AC_GetCapability; optional TPM2_AC_Send can be enabled.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

command -v tpm2_send >/dev/null 2>&1 || die "tpm2_send not in PATH"
command -v xxd >/dev/null 2>&1 || die "xxd not in PATH"

: "${TPM2_STRESS_AC_ITERS:=200}"
: "${TPM2_STRESS_AC_SLEEP_MS:=0}"
: "${TPM2_STRESS_AC_HANDLE:=90000001}"       # TPM_HT_AC<<24 | index
: "${TPM2_STRESS_AC_CAPABILITY:=00000000}"   # TPM_AT_ANY
: "${TPM2_STRESS_AC_COUNT:=00000010}"        # capability item count
: "${TPM2_STRESS_AC_INCLUDE_SEND:=0}"        # set to 1 to include AC_Send
: "${TPM2_STRESS_AC_SEND_HANDLE:=90000001}"
: "${TPM2_STRESS_AC_SEND_PAYLOAD_HEX:=01020304}"

_hex8() {
	local v="${1,,}"
	v="${v#0x}"
	while [[ ${#v} -lt 8 ]]; do v="0${v}"; done
	[[ ${#v} -eq 8 && "${v}" =~ ^[0-9a-f]{8}$ ]] || return 1
	printf '%s' "${v}"
}

_hex_even() {
	local v="${1,,}"
	v="${v#0x}"
	[[ "${v}" =~ ^[0-9a-f]*$ ]] || return 1
	(( (${#v} % 2) == 0 )) || return 1
	printf '%s' "${v}"
}

_u32be_hex() {
	printf '%08x' "$1"
}

_tpm_rsp_rc() {
	local f=$1
	[[ -s "${f}" ]] || return 1
	local h
	h="$(xxd -p -s 6 -l 4 "${f}" 2>/dev/null)" || return 1
	[[ -n "${h}" ]] || return 1
	printf '%u' "$((16#${h}))"
}

_rc_bucket_add() {
	local rc=$1
	local cur="${RC_BUCKETS[${rc}]:-0}"
	RC_BUCKETS["${rc}"]=$((cur + 1))
}

_sleep_ms() {
	local ms=$1
	[[ "${ms}" -gt 0 ]] || return 0
	python3 - <<'PY' "${ms}"
import sys,time
time.sleep(int(sys.argv[1]) / 1000.0)
PY
}

_build_ac_getcap_cmd() {
	local h c n
	h="$(_hex8 "${TPM2_STRESS_AC_HANDLE}")" || die "bad TPM2_STRESS_AC_HANDLE"
	c="$(_hex8 "${TPM2_STRESS_AC_CAPABILITY}")" || die "bad TPM2_STRESS_AC_CAPABILITY"
	n="$(_hex8 "${TPM2_STRESS_AC_COUNT}")" || die "bad TPM2_STRESS_AC_COUNT"
	# TPM_ST_NO_SESSIONS + size(22) + TPM_CC_AC_GetCapability(0x194) + handle + capability + count
	printf '%s' "80010000001600000194${h}${c}${n}" | xxd -r -p >ac_getcap_cmd.bin
}

_build_ac_send_cmd() {
	local h p pbytes sz
	h="$(_hex8 "${TPM2_STRESS_AC_SEND_HANDLE}")" || die "bad TPM2_STRESS_AC_SEND_HANDLE"
	p="$(_hex_even "${TPM2_STRESS_AC_SEND_PAYLOAD_HEX}")" || die "bad TPM2_STRESS_AC_SEND_PAYLOAD_HEX"
	pbytes=$(( ${#p} / 2 ))
	# TPM2_AC_Send command body: handle + acDataIn size + acDataIn buffer
	# commandSize = header(10) + handle(4) + size(2) + payload
	sz=$((10 + 4 + 2 + pbytes))
	printf '%s' "8001$(_u32be_hex "${sz}")00000195${h}$(printf '%04x' "${pbytes}")${p}" | xxd -r -p >ac_send_cmd.bin
}

_run_one() {
	local label=$1
	local cmdf=$2
	local rspf=$3
	tpm2_send -o "${rspf}" <"${cmdf}" 2>/dev/null || true
	local rc
	if rc="$(_tpm_rsp_rc "${rspf}")"; then
		_rc_bucket_add "${rc}"
		if [[ "${rc}" -eq 0 ]]; then
			return 0
		fi
		return 2
	fi
	return 3
}

declare -A RC_BUCKETS
get_ok=0
get_fail=0
get_short=0
send_ok=0
send_fail=0
send_short=0

log "== AC positive stress =="
log "TCTI=${TPM2TOOLS_TCTI}"
log "iters=${TPM2_STRESS_AC_ITERS} sleep_ms=${TPM2_STRESS_AC_SLEEP_MS} include_send=${TPM2_STRESS_AC_INCLUDE_SEND}"

_build_ac_getcap_cmd
if [[ "${TPM2_STRESS_AC_INCLUDE_SEND}" == 1 ]]; then
	_build_ac_send_cmd
fi

for i in $(seq 1 "${TPM2_STRESS_AC_ITERS}"); do
	set +e
	_run_one "ac_getcap" ac_getcap_cmd.bin "ac_getcap_rsp_${i}.bin"
	rc=$?
	set -e
	case "${rc}" in
	0) get_ok=$((get_ok + 1)) ;;
	2) get_fail=$((get_fail + 1)) ;;
	*) get_short=$((get_short + 1)) ;;
	esac

	if [[ "${TPM2_STRESS_AC_INCLUDE_SEND}" == 1 ]]; then
		set +e
		_run_one "ac_send" ac_send_cmd.bin "ac_send_rsp_${i}.bin"
		rc=$?
		set -e
		case "${rc}" in
		0) send_ok=$((send_ok + 1)) ;;
		2) send_fail=$((send_fail + 1)) ;;
		*) send_short=$((send_short + 1)) ;;
		esac
	fi

	_sleep_ms "${TPM2_STRESS_AC_SLEEP_MS}"
done

log "== summary =="
log "AC_GetCapability: ok=${get_ok} nonzero_rc=${get_fail} short_or_empty=${get_short}"
if [[ "${TPM2_STRESS_AC_INCLUDE_SEND}" == 1 ]]; then
	log "AC_Send:         ok=${send_ok} nonzero_rc=${send_fail} short_or_empty=${send_short}"
fi
log "-- responseCode buckets (decimal:count) --"
for k in "${!RC_BUCKETS[@]}"; do
	printf '%s:%s\n' "${k}" "${RC_BUCKETS[${k}]}"
done | sort -n

# Pass criteria: at least one successful GetCapability response.
if [[ "${get_ok}" -eq 0 ]]; then
	die "AC stress failed: no successful AC_GetCapability response"
fi

log "== PASS tpm2_stress_ac_positive =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
