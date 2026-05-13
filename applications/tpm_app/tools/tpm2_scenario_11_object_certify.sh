#!/usr/bin/env bash
# Business: 对象证明（TwPM 推荐：tbl-certify）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

SIG_SCHEME="rsa2048:rsassa-${TPM2_SCENARIO_HASH_ALG}"
tpm2_createprimary -C o "${_OWNER[@]}" -c pri.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048

_create_child_with_retry() {
	local pubf=$1
	local privf=$2
	shift 2
	local i
	for i in 1 2; do
		rm -f "${pubf}" "${privf}"
		tpm2_create "$@" -u "${pubf}" -r "${privf}" || true
		if [[ -s "${pubf}" && -s "${privf}" ]]; then
			return 0
		fi
		log "WARN: tpm2_create did not produce ${pubf}/${privf} (attempt ${i}/2)"
		tpm2_flushcontext -t >/dev/null 2>&1 || true
		tpm2_flushcontext -s >/dev/null 2>&1 || true
	done
	return 1
}

_create_child_with_retry ak.pub ak.priv -C pri.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G "${SIG_SCHEME}" \
	-a 'sign|fixedtpm|fixedparent|sensitivedataorigin|userwithauth' \
	|| die "tpm2_create AK failed (likely TPM_RC_OBJECT_MEMORY/0x902)"
tpm2_load -C pri.ctx -u ak.pub -r ak.priv -c ak.ctx
[[ -s ak.ctx ]] || die "tpm2_load did not produce ak.ctx"

_create_child_with_retry obj.pub obj.priv -C pri.ctx -G rsa2048 \
	-a 'decrypt|fixedtpm|fixedparent|sensitivedataorigin|userwithauth' \
	|| die "tpm2_create object failed (likely TPM_RC_OBJECT_MEMORY/0x902)"
tpm2_load -C pri.ctx -u obj.pub -r obj.priv -c obj.ctx
[[ -s obj.ctx ]] || die "tpm2_load did not produce obj.ctx"

log "== tpm2_certify (signing key certifies object) =="
tpm2_certify -C ak.ctx -c obj.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -o attest.bin -s sig.bin

log "== PASS scenario_11 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
