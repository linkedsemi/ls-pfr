#!/usr/bin/env bash
# Business: field-upgrade package/signature/version validation driver (no destructive apply).
# Optional: TPM2_FIELDUPGRADE_DEMO_ASSETS=1 — auto-create demo fw/sig/manifest under WORKDIR (no manual paths).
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
: "${TPM2_FIELDUPGRADE_STRICT:=1}"

source "${HERE}/tpm2_fieldupgrade_demo_assets.inc.sh"
_fieldupgrade_maybe_install_demo_assets || die "TPM2_FIELDUPGRADE_DEMO_ASSETS setup failed"

_require_file() {
	local p=$1
	[[ -n "${p}" ]] || return 1
	[[ -f "${p}" ]] || return 1
	return 0
}

log "== field-upgrade validate (non-apply mode) =="
log "TCTI=${TPM2TOOLS_TCTI}"

if ! _require_file "${TPM2_FIELDUPGRADE_BUNDLE}"; then
	die "set TPM2_FIELDUPGRADE_BUNDLE to firmware package path"
fi
if ! _require_file "${TPM2_FIELDUPGRADE_MANIFEST}"; then
	die "set TPM2_FIELDUPGRADE_MANIFEST to manifest path"
fi
if ! _require_file "${TPM2_FIELDUPGRADE_SIGNATURE}"; then
	die "set TPM2_FIELDUPGRADE_SIGNATURE to signature path"
fi
if ! _require_file "${TPM2_FIELDUPGRADE_PUBKEY}"; then
	die "set TPM2_FIELDUPGRADE_PUBKEY to PEM public key path"
fi
command -v openssl >/dev/null 2>&1 || die "openssl required"

log "== check: signature over bundle =="
if openssl dgst -sha256 -verify "${TPM2_FIELDUPGRADE_PUBKEY}" \
	-signature "${TPM2_FIELDUPGRADE_SIGNATURE}" "${TPM2_FIELDUPGRADE_BUNDLE}" >/dev/null 2>&1; then
	log "signature verify: OK"
else
	if [[ "${TPM2_FIELDUPGRADE_STRICT}" == 1 ]]; then
		die "signature verify failed"
	fi
	log "WARN: signature verify failed (STRICT=0)"
fi

log "== check: version policy =="
log "current=${TPM2_FIELDUPGRADE_CURRENT_VERSION} target=${TPM2_FIELDUPGRADE_TARGET_VERSION} allow_rollback=${TPM2_FIELDUPGRADE_ALLOW_ROLLBACK}"
if [[ "${TPM2_FIELDUPGRADE_ALLOW_ROLLBACK}" != 1 ]]; then
	if [[ "${TPM2_FIELDUPGRADE_TARGET_VERSION}" -le "${TPM2_FIELDUPGRADE_CURRENT_VERSION}" ]]; then
		die "rollback/non-incremental version not allowed"
	fi
fi

log "== check: TPM reachability smoke =="
tpm2_getrandom 4 >/dev/null 2>&1 || die "TPM not reachable via current TCTI"

log "== PASS tpm2_scenario_fieldupgrade_validate (no apply executed) =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
