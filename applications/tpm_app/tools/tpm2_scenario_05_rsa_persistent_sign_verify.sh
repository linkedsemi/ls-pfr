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
SIG_SCHEME="rsa2048:rsassa-${TPM2_SCENARIO_HASH_ALG}"
if tpm2_readpublic -c "${PERSIST}" >/dev/null 2>&1; then
	die "Persistent ${PERSIST} in use; set PERSIST="
fi

log "TCTI=${TPM2TOOLS_TCTI} PERSIST=${PERSIST}"
tpm2_createprimary -C o "${_OWNER[@]}" -c primary.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048

# Some TPM/TCTI combinations can print Esys_Create 0x902 yet still return 0.
# Verify output blobs explicitly to avoid cascading load/evict errors.
_create_sign_child() {
	local i
	for i in 1 2; do
		rm -f key.pub key.priv
		tpm2_create -C primary.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G "${SIG_SCHEME}" \
			-u key.pub -r key.priv \
			-a 'sign|fixedtpm|fixedparent|sensitivedataorigin|userwithauth' || true
		if [[ -s key.pub && -s key.priv ]]; then
			return 0
		fi
		log "WARN: tpm2_create did not produce key blobs (attempt ${i}/2)"
		tpm2_flushcontext -t >/dev/null 2>&1 || true
		tpm2_flushcontext -s >/dev/null 2>&1 || true
	done
	return 1
}

_create_sign_child || die "tpm2_create failed (likely TPM_RC_OBJECT_MEMORY/0x902): no key.pub/key.priv generated"
tpm2_load -C primary.ctx -u key.pub -r key.priv -c key.trans.ctx
[[ -s key.trans.ctx ]] || die "tpm2_load did not produce key.trans.ctx"
tpm2_evict_make_persistent key.trans.ctx "${PERSIST}"

printf '%s' 'scenario05-msg' >msg.bin
tpm2_sign_message "${PERSIST}"
tpm2_readpublic -c "${PERSIST}" -o pub.pem -f pem
tpm2_verifysignature -c "${PERSIST}" -g "${TPM2_SCENARIO_HASH_ALG}" -m msg.bin -s sig.bin

tpm2_evict_remove_persistent "${PERSIST}"

log "== PASS scenario_05 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
