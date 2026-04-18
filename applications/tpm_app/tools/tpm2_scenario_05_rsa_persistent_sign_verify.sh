#!/usr/bin/env bash
# Business: RSA 密钥创建/加载/持久化/签名/验签/回收（TwPM 推荐：tbl-createprimary, create, load,
#   evictcontrol, readpublic, sign, verifysignature）
# Env: PERSIST default 0x8100FF02；TPM_SIGN_KEY_AUTH 可选
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

PERSIST="${PERSIST:-0x8100FF02}"
if tpm2_readpublic -c "${PERSIST}" >/dev/null 2>&1; then
	die "Persistent ${PERSIST} in use; set PERSIST="
fi

log "TCTI=${TPM2TOOLS_TCTI} PERSIST=${PERSIST}"
tpm2_createprimary -C o "${_OWNER[@]}" -c primary.ctx -g sha256 -G rsa2048
tpm2_create -C primary.ctx -G rsa2048:rsassa-sha256 \
	-u key.pub -r key.priv \
	-a 'sign|fixedtpm|fixedparent|sensitivedataorigin|userwithauth'
tpm2_load -C primary.ctx -u key.pub -r key.priv -c key.trans.ctx
tpm2_evict_make_persistent key.trans.ctx "${PERSIST}"

printf '%s' 'scenario05-msg' >msg.bin
tpm2_sign_message "${PERSIST}"
tpm2_readpublic -c "${PERSIST}" -o pub.pem -f pem
tpm2_verifysignature -c "${PERSIST}" -g sha256 -m msg.bin -s sig.bin

tpm2_evict_remove_persistent "${PERSIST}"

log "== PASS scenario_05 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
