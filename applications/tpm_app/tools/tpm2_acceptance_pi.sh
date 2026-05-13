#!/usr/bin/env bash
# tpm2-tools 5.x (tested against Debian tpm2-tools 5.7 on Raspberry Pi OS arm64).
# Exercises: self-test, random, NV define/write/read/undefine, RSA signing key
# persisted to a fixed handle then evicted; then (same TCTI / env) runs host
# scenarios: 03 PCR, 08 policy, 19 PolicyPCR+Locality, 21 policyrestart+changeauth, 22 NV locks;
# optional 20 raw tpm2_send negatives when TPM2_ACCEPTANCE_INCLUDE_RAW_SEND=1;
# optional 24–26 (gettime / ecdh-zgen / policyor+unseal) when TPM2_ACCEPTANCE_INCLUDE_EXTENDED_SCENARIOS=1;
# optional 27 (command audit + AC CC on audit list + session audit) when TPM2_ACCEPTANCE_INCLUDE_AUDIT_AC=1.
#
# Usage:
#   ./tpm2_acceptance_pi.sh
# Optional env:
#   TPM2TOOLS_TCTI   e.g. device:/dev/tpmrm1  (default: first of tpmrm0..5 then tpm0..5)
#   TPM_OWNER_AUTH   owner password string if set (passed as -P to tpm2_*)
#   TPM_SIGN_KEY_AUTH  optional signing key password (passed as -p to tpm2_sign)
#   NV_IDX           default 0x0180FF01
#   PERSIST          default 0x8100FF01
#   TPM2_ACCEPTANCE_TOOLS_DIR  optional: directory containing tpm2_scenario_*.sh. If unset, the script searches
#                              its own directory, parent dirs, then the cwd at invocation (and parents) for
#                              tpm2_scenario_03_pcr_read.sh + tpm2_scenario_common.inc.sh (covers copy-to-mktemp + run from tools/).
#                              Example override: export TPM2_ACCEPTANCE_TOOLS_DIR=/path/to/.../tpm_app/tools
#   TPM2_ACCEPTANCE_SKIP_SCENARIO_EXTRAS  set to 1 to skip 03/08/19/21/22 (core NV+RSA only)
#   TPM2_ACCEPTANCE_INCLUDE_RAW_SEND  set to 1 to also run tpm2_scenario_20_raw_send_twpm_negative.sh（畸形包 RC 因固件而异，默认不跑）
#   TPM2_ACCEPTANCE_INCLUDE_EXTENDED_SCENARIOS  set to 1 to also run 24/25/26（背书 gettime、ECDH-ZGen、policyor+unseal；失败面大于基础场景）
#   TPM2_ACCEPTANCE_INCLUDE_AUDIT_AC  set to 1 to also run tpm2_scenario_27_audit_and_ac.sh（改 Owner 命令审计表，默认不跑）
#   TPM_ENDORSEMENT_AUTH 背书口令（跑 24 / 27 会话审计时需要与 TPM 一致）
#
# Requirements: tpm2-tools installed; user can open the TPM device node.

set -euo pipefail

# Resolve repo `tools/` for host scenario extras *before* cd to isolated WORKDIR:
# many runners copy only this script to mktemp; scenarios stay in the tree where the user invoked bash from.
_ACCEPT_SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")" && pwd)"
_ACCEPT_START_PWD="$(pwd -P 2>/dev/null || pwd)"

# Non-login / GUI-launched shells sometimes ship a minimal PATH without /usr/bin.
export PATH="/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin:${PATH}"

NV_IDX="${NV_IDX:-0x0180FF01}"
PERSIST="${PERSIST:-0x8100FF01}"
WORKDIR="$(mktemp -d)"
cd "${WORKDIR}"

log() { printf '%s\n' "$*"; }
die() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }

require_tpm2_tools() {
	if command -v tpm2_createprimary >/dev/null 2>&1; then
		return 0
	fi
	if command -v tpm2_version >/dev/null 2>&1; then
		return 0
	fi
	if command -v tpm2 >/dev/null 2>&1; then
		return 0
	fi
	die "tpm2-tools not found in PATH (no tpm2_createprimary / tpm2_version).
Install on Debian/Raspberry Pi OS: sudo apt update && sudo apt install -y tpm2-tools
Then check: command -v tpm2_version; echo \"PATH=\${PATH}\""
}

owner_args() {
	if [[ -n "${TPM_OWNER_AUTH:-}" ]]; then
		printf '%s\0' "-P" "${TPM_OWNER_AUTH}"
	fi
}

readarray -d '' -t _OWNER < <(owner_args) || true

pick_tcti() {
	if [[ -n "${TPM2TOOLS_TCTI:-}" ]]; then
		export TPM2TOOLS_TCTI
		return
	fi
	local i dev
	# Prefer kernel RM nodes (multiplexing); some boards only expose tpm1/tpmrm1.
	for i in 0 1 2 3 4 5; do
		dev="/dev/tpmrm${i}"
		if [[ -c "${dev}" ]]; then
			export TPM2TOOLS_TCTI=device:"${dev}"
			return
		fi
	done
	for i in 0 1 2 3 4 5; do
		dev="/dev/tpm${i}"
		if [[ -c "${dev}" ]]; then
			export TPM2TOOLS_TCTI=device:"${dev}"
			return
		fi
	done
	die "No /dev/tpmrm* or /dev/tpm* found; set TPM2TOOLS_TCTI (e.g. device:/dev/tpmrm1)."
}

# Debian tpm2-tools 5.7 man page: persistent handle is a *positional* ARGUMENT after -c,
# e.g. tpm2_evictcontrol -C o -c primary.ctx 0x81010002  (not -p / --persistent).
# Keep fallbacks for other builds.
tpm2_evict_make_persistent() {
	local transient_ctx=$1 persistent=$2
	# Put "${_OWNER[@]}" (-P hierarchy auth) after the handle, matching Debian man EXAMPLES.
	tpm2_evictcontrol -C o -c "${transient_ctx}" "${persistent}" "${_OWNER[@]}" 2>/dev/null \
		|| tpm2_evictcontrol -C o "${_OWNER[@]}" -c "${transient_ctx}" -p "${persistent}" 2>/dev/null \
		|| tpm2_evictcontrol -C o "${_OWNER[@]}" -c "${transient_ctx}" --persistent "${persistent}" 2>/dev/null \
		|| tpm2_evictcontrol -C o "${_OWNER[@]}" -c "${transient_ctx}" --persistent="${persistent}" 2>/dev/null \
		|| tpm2_evictcontrol -A o "${_OWNER[@]}" -c "${transient_ctx}" -S "${persistent}" 2>/dev/null \
		|| { command -v tpm2 >/dev/null 2>&1 && tpm2 evictcontrol -C o -c "${transient_ctx}" "${persistent}" "${_OWNER[@]}" 2>/dev/null; } \
		|| die "tpm2_evictcontrol: cannot make persistent (tried positional HANDLE, -p, --persistent, -A/-S). Run: tpm2_evictcontrol --help"
}

tpm2_evict_remove_persistent() {
	local persistent=$1
	tpm2_evictcontrol -C o -c "${persistent}" "${_OWNER[@]}" 2>/dev/null \
		|| tpm2_evictcontrol -C o "${_OWNER[@]}" -c "${persistent}" 2>/dev/null \
		|| tpm2_evictcontrol -A o "${_OWNER[@]}" -S "${persistent}" 2>/dev/null \
		|| tpm2_evictcontrol -A o "${_OWNER[@]}" -c "${persistent}" 2>/dev/null \
		|| { command -v tpm2 >/dev/null 2>&1 && tpm2 evictcontrol -C o -c "${persistent}" "${_OWNER[@]}" 2>/dev/null; } \
		|| true
}

# Debian tpm2_sign(1): message is a trailing ARGUMENT, never -m (multicall rejects -m).
# Optional -p for key auth: empty default, or TPM_SIGN_KEY_AUTH for a real password.
# If direct sign fails (e.g. restricted-style keys), fall back to tpm2_hash + sign digest.
tpm2_sign_message() {
	local keyctx=$1
	local p=()
	if [[ -n "${TPM_SIGN_KEY_AUTH:-}" ]]; then
		p=(-p "${TPM_SIGN_KEY_AUTH}")
	fi
	tpm2_sign -c "${keyctx}" "${p[@]}" -g sha256 -o sig.bin msg.bin && return 0
	tpm2_sign -c "${keyctx}" "${p[@]}" -g sha256 -o sig.bin -- msg.bin && return 0
	tpm2_sign --key-context="${keyctx}" "${p[@]}" --hash-algorithm=sha256 --signature=sig.bin msg.bin && return 0
	if command -v tpm2 >/dev/null 2>&1; then
		tpm2 sign -c "${keyctx}" "${p[@]}" -g sha256 -o sig.bin msg.bin && return 0
	fi
	if tpm2_hash -C o -g sha256 -o msg.hash -t msg.ticket msg.bin; then
		tpm2_sign -c "${keyctx}" "${p[@]}" -g sha256 -o sig.bin -d msg.hash -t msg.ticket && return 0
	fi
	die "tpm2_sign failed (Debian: trailing msg file; 0x12F often means missing userwithauth on key). See tpm2_sign(1) and errors above."
}

NV_ACTIVE=0
PERSIST_ACTIVE=0

cleanup() {
	local rc=$?
	set +e
	if [[ "${PERSIST_ACTIVE}" -eq 1 ]]; then
		tpm2_evict_remove_persistent "${PERSIST}" >/dev/null 2>&1 || true
		PERSIST_ACTIVE=0
	fi
	if [[ "${NV_ACTIVE}" -eq 1 ]]; then
		tpm2_nvundefine -C o "${_OWNER[@]}" "${NV_IDX}" >/dev/null 2>&1 || true
		NV_ACTIVE=0
	fi
	if [[ "${rc}" -ne 0 ]]; then
		log "FAIL (exit ${rc}); partial cleanup attempted."
	fi
	rm -rf "${WORKDIR}" || true
	exit "${rc}"
}

trap cleanup EXIT

pick_tcti
require_tpm2_tools

log "Using TCTI: ${TPM2TOOLS_TCTI}"
# Debian's unified `tpm2` stub often has no `version` subcommand; do not call `tpm2 version`.
if command -v tpm2_version >/dev/null 2>&1; then
	tpm2_version
else
	log "tpm2-tools: tpm2_createprimary=$(command -v tpm2_createprimary) (no tpm2_version in PATH; skipping version banner)"
fi

# Preflight: refuse to clobber existing objects at our reserved test slots.
if tpm2_readpublic -c "${PERSIST}" >/dev/null 2>&1; then
	die "Persistent handle ${PERSIST} already in use; pick another PERSIST= or clear it."
fi
if tpm2_nvreadpublic "${NV_IDX}" >/dev/null 2>&1; then
	die "NV index ${NV_IDX} already defined; pick another NV_IDX= or undefine it."
fi

log "== Self test =="
tpm2_selftest

log "== Random (hex) =="
tpm2_getrandom 32 --hex
echo

log "== NV define / write / read / undefine (${NV_IDX}) =="
NV_SIZE=64
tpm2_nvdefine -C o "${_OWNER[@]}" -s "${NV_SIZE}" -a "ownerwrite|ownerread" "${NV_IDX}"
NV_ACTIVE=1

PAYLOAD="$(printf '%*s' "${NV_SIZE}" '' | tr ' ' 'A')"
[[ ${#PAYLOAD} -eq "${NV_SIZE}" ]] || die "internal: bad NV payload length"

printf '%s' "${PAYLOAD}" >nv_payload.bin
tpm2_nvwrite -C o "${_OWNER[@]}" "${NV_IDX}" -i nv_payload.bin
tpm2_nvread -C o "${_OWNER[@]}" "${NV_IDX}" -s "${NV_SIZE}" -o nv_read.bin
cmp -s nv_payload.bin nv_read.bin || die "NV readback mismatch"

tpm2_nvundefine -C o "${_OWNER[@]}" "${NV_IDX}"
NV_ACTIVE=0
log "NV cycle OK."

log "== Persistent RSA sign key (${PERSIST}) =="
# Debian tpm2-tools often expects "rsa2048", not "rsa:2048" (colon form may fail with
# "Could not handle algorithm spec").
tpm2_createprimary -C o "${_OWNER[@]}" -c primary.ctx -g sha256 -G rsa2048

# userwithauth: allow Sign with authValue (empty by default); without it TPM returns
# AUTH_UNAVAILABLE / 0x12F for Esys_Sign on many firmwares.
tpm2_create -C primary.ctx -G rsa2048:rsassa-sha256 \
	-u key.pub -r key.priv \
	-a 'sign|fixedtpm|fixedparent|sensitivedataorigin|userwithauth'

tpm2_load -C primary.ctx -u key.pub -r key.priv -c key.trans.ctx

tpm2_evict_make_persistent key.trans.ctx "${PERSIST}"
PERSIST_ACTIVE=1

printf '%s' 'sign-this-message' >msg.bin
tpm2_sign_message "${PERSIST}"

tpm2_readpublic -c "${PERSIST}" -o pub.pem -f pem
[[ -s pub.pem ]] || die "readpublic produced empty PEM"

tpm2_evict_remove_persistent "${PERSIST}"
PERSIST_ACTIVE=0

log "Persistent sign + evict OK."

if [[ "${TPM2_ACCEPTANCE_SKIP_SCENARIO_EXTRAS:-}" != 1 ]]; then
	if [[ -n "${TPM2_ACCEPTANCE_TOOLS_DIR:-}" ]]; then
		TOOLS_HERE="$(cd "${TPM2_ACCEPTANCE_TOOLS_DIR}" && pwd)" || die "TPM2_ACCEPTANCE_TOOLS_DIR is not a directory: ${TPM2_ACCEPTANCE_TOOLS_DIR}"
	else
		_tools_has_scenarios() { [[ -f "$1/tpm2_scenario_03_pcr_read.sh" && -f "$1/tpm2_scenario_common.inc.sh" ]]; }
		TOOLS_HERE=""
		if _tools_has_scenarios "${_ACCEPT_SCRIPT_DIR}"; then
			TOOLS_HERE="${_ACCEPT_SCRIPT_DIR}"
		else
			_scan_d="${_ACCEPT_SCRIPT_DIR}"
			for _scan_i in 1 2 3 4 5 6 7 8 9 10 11 12; do
				_scan_d="$(dirname "${_scan_d}")"
				[[ "${_scan_d}" == "/" ]] && break
				if _tools_has_scenarios "${_scan_d}"; then
					TOOLS_HERE="${_scan_d}"
					break
				fi
			done
		fi
		if [[ -z "${TOOLS_HERE}" ]]; then
			_scan_d="${_ACCEPT_START_PWD}"
			for _scan_i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16; do
				if _tools_has_scenarios "${_scan_d}"; then
					TOOLS_HERE="${_scan_d}"
					break
				fi
				[[ "${_scan_d}" == "/" ]] && break
				_scan_d="$(dirname "${_scan_d}")"
			done
		fi
	fi
	_probe="${TOOLS_HERE}/tpm2_scenario_03_pcr_read.sh"
	[[ -n "${TOOLS_HERE}" && -f "${_probe}" ]] || die "Missing ${_probe:-tpm2_scenario_03 under TOOLS_HERE}. Host extras need the full tools/ tree: run from repo tools/, or export TPM2_ACCEPTANCE_TOOLS_DIR=.../tpm_app/tools, or invoke from that tree (script in mktemp but cwd under tools is auto-detected). Or TPM2_ACCEPTANCE_SKIP_SCENARIO_EXTRAS=1."
	log "== Host scenario extras: PCR + policy + PolicyPCR/Locality + policyrestart/changeauth + NV locks (TOOLS_HERE=${TOOLS_HERE}) =="
	for s in tpm2_scenario_03_pcr_read.sh tpm2_scenario_08_policy_session_basic.sh tpm2_scenario_19_pcr_policy_locality.sh \
		tpm2_scenario_21_policy_restart_object_changeauth.sh tpm2_scenario_22_nv_readwritelock.sh; do
		[[ -f "${TOOLS_HERE}/${s}" ]] || die "Missing ${TOOLS_HERE}/${s} (set TPM2_ACCEPTANCE_TOOLS_DIR or copy entire tools/)"
		log "==== ${s} ===="
		bash "${TOOLS_HERE}/${s}" || die "${s} failed"
	done
	if [[ "${TPM2_ACCEPTANCE_INCLUDE_RAW_SEND:-}" == 1 ]]; then
		s=tpm2_scenario_20_raw_send_twpm_negative.sh
		[[ -f "${TOOLS_HERE}/${s}" ]] || die "Missing ${TOOLS_HERE}/${s}"
		log "==== ${s} (TPM2_ACCEPTANCE_INCLUDE_RAW_SEND=1) ===="
		bash "${TOOLS_HERE}/${s}" || die "${s} failed"
	fi
	if [[ "${TPM2_ACCEPTANCE_INCLUDE_EXTENDED_SCENARIOS:-}" == 1 ]]; then
		for s in tpm2_scenario_24_gettime.sh tpm2_scenario_25_ecdh_zgen.sh tpm2_scenario_26_policy_or_unseal.sh; do
			[[ -f "${TOOLS_HERE}/${s}" ]] || die "Missing ${TOOLS_HERE}/${s}"
			log "==== ${s} (TPM2_ACCEPTANCE_INCLUDE_EXTENDED_SCENARIOS=1) ===="
			bash "${TOOLS_HERE}/${s}" || die "${s} failed"
		done
	fi
	if [[ "${TPM2_ACCEPTANCE_INCLUDE_AUDIT_AC:-}" == 1 ]]; then
		s=tpm2_scenario_27_audit_and_ac.sh
		[[ -f "${TOOLS_HERE}/${s}" ]] || die "Missing ${TOOLS_HERE}/${s}"
		log "==== ${s} (TPM2_ACCEPTANCE_INCLUDE_AUDIT_AC=1) ===="
		bash "${TOOLS_HERE}/${s}" || die "${s} failed"
	fi
fi

log "== PASS =="
exit 0
