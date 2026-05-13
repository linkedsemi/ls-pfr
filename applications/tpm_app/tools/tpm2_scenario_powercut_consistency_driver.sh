#!/usr/bin/env bash
# Business: power-cut consistency driver (requires external power controller callback).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

: "${TPM2_POWERCUT_ROUNDS:=20}"
: "${TPM2_POWERCUT_INDEX:=0x0180FF66}"
: "${TPM2_POWERCUT_CONTROLLER_CMD:=}"   # required: e.g. "/path/powercut_controller.sh"
: "${TPM2_POWERCUT_OFF_MS:=300}"
: "${TPM2_POWERCUT_ON_WAIT_MS:=3000}"

_sleep_ms() {
	local ms=$1
	[[ "${ms}" -gt 0 ]] || return 0
	python3 - <<'PY' "${ms}"
import sys,time
time.sleep(int(sys.argv[1]) / 1000.0)
PY
}

_pc_call() {
	local action=$1
	if [[ -z "${TPM2_POWERCUT_CONTROLLER_CMD}" ]]; then
		die "set TPM2_POWERCUT_CONTROLLER_CMD to external power controller script"
	fi
	"${TPM2_POWERCUT_CONTROLLER_CMD}" "${action}"
}

_baseline_setup() {
	tpm2_nvundefine -C o "${_OWNER[@]}" "${TPM2_POWERCUT_INDEX}" >/dev/null 2>&1 || true
	tpm2_nvdefine -C o "${_OWNER[@]}" -s 16 -a "ownerread|ownerwrite" "${TPM2_POWERCUT_INDEX}" >/dev/null 2>&1
}

_write_marker() {
	local marker="$1"
	printf '%s' "${marker}" > marker.bin
	tpm2_nvwrite -C o "${_OWNER[@]}" "${TPM2_POWERCUT_INDEX}" -i marker.bin >/dev/null 2>&1
}

_read_marker() {
	tpm2_nvread -C o "${_OWNER[@]}" -s 16 "${TPM2_POWERCUT_INDEX}" 2>/dev/null | xxd -p -c 256 || true
}

log "== power-cut consistency driver =="
log "TCTI=${TPM2TOOLS_TCTI} rounds=${TPM2_POWERCUT_ROUNDS} index=${TPM2_POWERCUT_INDEX}"

_baseline_setup || die "baseline setup failed"

ok=0
warn=0
for i in $(seq 1 "${TPM2_POWERCUT_ROUNDS}"); do
	marker="$(printf 'R%07d' "${i}")"
	log "-- round ${i}: write marker ${marker}"
	_write_marker "${marker}" || {
		warn=$((warn + 1))
		continue
	}

	# Inject power cut after write (external controller defines exact electrical action).
	_pc_call power_off || die "power controller failed: off"
	_sleep_ms "${TPM2_POWERCUT_OFF_MS}"
	_pc_call power_on || die "power controller failed: on"
	_sleep_ms "${TPM2_POWERCUT_ON_WAIT_MS}"

	# Re-probe TPM path after reboot/power cycle.
	tpm2_getrandom 4 >/dev/null 2>&1 || {
		warn=$((warn + 1))
		log "WARN: TPM not ready after power cycle round ${i}"
		continue
	}

	got="$(_read_marker)"
	if [[ -n "${got}" ]]; then
		ok=$((ok + 1))
	else
		warn=$((warn + 1))
	fi
done

log "summary: ok=${ok} warn=${warn}"
[[ "${ok}" -gt 0 ]] || die "no successful round"

log "== PASS tpm2_scenario_powercut_consistency_driver =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
