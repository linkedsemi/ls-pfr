#!/usr/bin/env bash
# Business: 对象证明（TwPM 推荐：tbl-certify）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

tpm2_createprimary -C o "${_OWNER[@]}" -c pri.ctx -g sha256 -G rsa2048
tpm2_create -C pri.ctx -G rsa2048:rsassa-sha256 \
	-u ak.pub -r ak.priv \
	-a 'sign|fixedtpm|fixedparent|sensitivedataorigin|userwithauth'
tpm2_load -C pri.ctx -u ak.pub -r ak.priv -c ak.ctx

tpm2_create -C pri.ctx -G rsa2048 \
	-u obj.pub -r obj.priv \
	-a 'decrypt|fixedtpm|fixedparent|sensitivedataorigin|userwithauth'
tpm2_load -C pri.ctx -u obj.pub -r obj.priv -c obj.ctx

log "== tpm2_certify (signing key certifies object) =="
tpm2_certify -C ak.ctx -c obj.ctx -g sha256 -o attest.bin -s sig.bin

log "== PASS scenario_11 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
