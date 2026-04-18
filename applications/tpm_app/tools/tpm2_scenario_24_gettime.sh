#!/usr/bin/env bash
# Business: tbl-gettime — 背书层次下 RSA 签名密钥 + tpm2_gettime（见 tpm2_gettime(1) EXAMPLES）
# Env: TPM_ENDORSEMENT_AUTH（背书口令）；TPM2_SCENARIO_SKIP_GETTIME=1 跳过
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init
scenario_endorse_init

if [[ "${TPM2_SCENARIO_SKIP_GETTIME:-}" == 1 ]]; then
	log "SKIP: TPM2_SCENARIO_SKIP_GETTIME=1"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
fi
command -v tpm2_gettime >/dev/null 2>&1 || {
	log "SKIP: tpm2_gettime not in PATH"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
}

log "TCTI=${TPM2TOOLS_TCTI}"

_gettime_P=()
[[ -n "${TPM_ENDORSEMENT_AUTH:-}" ]] && _gettime_P=(-P "${TPM_ENDORSEMENT_AUTH}")

log "== createprimary endorsement + RSA signing child (gettime) =="
if ! tpm2_createprimary -C e "${_ENDORSE[@]}" -c eprim.ctx -g sha256 -G rsa2048; then
	log "SKIP: endorsement createprimary failed (hierarchy disabled or TPM_ENDORSEMENT_AUTH mismatch)"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
fi
tpm2_create -C eprim.ctx -G rsa2048:rsassa-sha256 -u gt.pub -r gt.priv \
	-a 'sign|restricted|decrypt|fixedtpm|fixedparent|sensitivedataorigin|userwithauth'
tpm2_load -C eprim.ctx -u gt.pub -r gt.priv -c gt.ctx

log "== tpm2_gettime =="
tpm2_gettime -c gt.ctx -g sha256 -o time.sig --attestation time.attest "${_gettime_P[@]}" \
	|| tpm2_gettime -c gt.ctx -o time.sig --attestation time.attest "${_gettime_P[@]}"

[[ -s time.sig ]] || die "gettime: empty signature"
[[ -s time.attest ]] || die "gettime: empty attestation"

tpm2_flushcontext gt.ctx 2>/dev/null || true
tpm2_flushcontext eprim.ctx 2>/dev/null || true

log "== PASS scenario_24 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
