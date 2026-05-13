#!/usr/bin/env bash
# Business: real field-upgrade apply driver (guarded, external upgrader required).
# Optional: TPM2_FIELDUPGRADE_DEMO_ASSETS=1 — auto-create demo bundle paths under WORKDIR (still need APPLY_CMD).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

: "${TPM2_FIELDUPGRADE_BUNDLE:=}"
: "${TPM2_FIELDUPGRADE_MANIFEST:=}"
: "${TPM2_FIELDUPGRADE_SIGNATURE:=}"
: "${TPM2_FIELDUPGRADE_PUBKEY:=}"
: "${TPM2_FIELDUPGRADE_CURRENT_VERSION:=0}"
: "${TPM2_FIELDUPGRADE_TARGET_VERSION:=0}"
: "${TPM2_FIELDUPGRADE_ALLOW_ROLLBACK:=0}"
: "${TPM2_FIELDUPGRADE_APPLY:=0}"
: "${TPM2_FIELDUPGRADE_ACK:=}"
: "${TPM2_FIELDUPGRADE_ALLOW_PROD:=0}"
: "${TPM2_FIELDUPGRADE_APPLY_CMD:=}"
: "${TPM2_FIELDUPGRADE_REBOOT_WAIT_MS:=8000}"

source "${HERE}/tpm2_fieldupgrade_demo_assets.inc.sh"
_fieldupgrade_maybe_install_demo_assets || die "TPM2_FIELDUPGRADE_DEMO_ASSETS setup failed"

_require_file() {
	local p=$1
	[[ -n "${p}" && -f "${p}" ]]
}

_sleep_ms() {
	local ms=$1
	[[ "${ms}" -gt 0 ]] || return 0
	python3 - <<'PY' "${ms}"
import sys,time
time.sleep(int(sys.argv[1]) / 1000.0)
PY
}

_check_common_inputs() {
	_require_file "${TPM2_FIELDUPGRADE_BUNDLE}" || die "set TPM2_FIELDUPGRADE_BUNDLE to existing firmware package"
	_require_file "${TPM2_FIELDUPGRADE_MANIFEST}" || die "set TPM2_FIELDUPGRADE_MANIFEST to existing manifest"
	_require_file "${TPM2_FIELDUPGRADE_SIGNATURE}" || die "set TPM2_FIELDUPGRADE_SIGNATURE to existing signature"
	_require_file "${TPM2_FIELDUPGRADE_PUBKEY}" || die "set TPM2_FIELDUPGRADE_PUBKEY to existing PEM pubkey"
	command -v openssl >/dev/null 2>&1 || die "openssl required"
}

_validate_bundle_signature() {
	openssl dgst -sha256 -verify "${TPM2_FIELDUPGRADE_PUBKEY}" \
		-signature "${TPM2_FIELDUPGRADE_SIGNATURE}" "${TPM2_FIELDUPGRADE_BUNDLE}" >/dev/null 2>&1 \
		|| die "bundle signature verify failed"
}

_validate_version_policy() {
	if [[ "${TPM2_FIELDUPGRADE_ALLOW_ROLLBACK}" != 1 ]]; then
		[[ "${TPM2_FIELDUPGRADE_TARGET_VERSION}" -gt "${TPM2_FIELDUPGRADE_CURRENT_VERSION}" ]] \
			|| die "target version must be > current version (rollback blocked)"
	fi
}

_guard_apply() {
	[[ "${TPM2_FIELDUPGRADE_APPLY}" == 1 ]] || die "refuse to apply: set TPM2_FIELDUPGRADE_APPLY=1"
	[[ "${TPM2_FIELDUPGRADE_ACK}" == "I_UNDERSTAND_RISK" ]] \
		|| die 'refuse to apply: set TPM2_FIELDUPGRADE_ACK=I_UNDERSTAND_RISK'
	if [[ "${TPM2_FIELDUPGRADE_ALLOW_PROD}" != 1 ]]; then
		log "WARN: TPM2_FIELDUPGRADE_ALLOW_PROD!=1 (production execution blocked by policy)"
		die "set TPM2_FIELDUPGRADE_ALLOW_PROD=1 only when executing on approved target"
	fi
	[[ -n "${TPM2_FIELDUPGRADE_APPLY_CMD}" ]] || die "set TPM2_FIELDUPGRADE_APPLY_CMD to external upgrader command"
}

_snapshot_pre() {
	log "== pre-upgrade snapshot =="
	tpm2_getrandom 4 >/dev/null 2>&1 || die "TPM not reachable before upgrade"
	tpm2_getcap properties-fixed > pre.properties-fixed.txt 2>/dev/null || true
	tpm2_getcap properties-variable > pre.properties-variable.txt 2>/dev/null || true
	sha256sum "${TPM2_FIELDUPGRADE_BUNDLE}" > pre.bundle.sha256.txt
}

_run_apply_command() {
	log "== execute external apply command =="
	log "APPLY_CMD=${TPM2_FIELDUPGRADE_APPLY_CMD}"
	# Intentional eval: command is provided as a full shell string by test owner.
	eval "${TPM2_FIELDUPGRADE_APPLY_CMD}" || die "external apply command failed"
}

_snapshot_post() {
	log "== post-upgrade probe =="
	_sleep_ms "${TPM2_FIELDUPGRADE_REBOOT_WAIT_MS}"
	tpm2_getrandom 4 >/dev/null 2>&1 || die "TPM not reachable after upgrade"
	tpm2_getcap properties-fixed > post.properties-fixed.txt 2>/dev/null || true
	tpm2_getcap properties-variable > post.properties-variable.txt 2>/dev/null || true
}

log "== field-upgrade apply (guarded) =="
log "TCTI=${TPM2TOOLS_TCTI}"
log "current=${TPM2_FIELDUPGRADE_CURRENT_VERSION} target=${TPM2_FIELDUPGRADE_TARGET_VERSION} allow_rollback=${TPM2_FIELDUPGRADE_ALLOW_ROLLBACK}"

_check_common_inputs
_validate_bundle_signature
_validate_version_policy
_guard_apply
_snapshot_pre
_run_apply_command
_snapshot_post

log "== PASS tpm2_scenario_fieldupgrade_apply =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
