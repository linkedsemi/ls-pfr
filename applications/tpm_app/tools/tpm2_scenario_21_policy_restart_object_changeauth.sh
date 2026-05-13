#!/usr/bin/env bash
# Business: tbl-policyrestart（policy 会话上 restart）+ 与 ObjectChangeAuth 等价的 tpm2_changeauth（子密钥口令变更）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init
SIG_SCHEME="rsa2048:rsassa-${TPM2_SCENARIO_HASH_ALG}"

log "TCTI=${TPM2TOOLS_TCTI}"

_do_changeauth_once() {
	tpm2_flush_context key.ctx 2>/dev/null || true
	tpm2_load -C prim.ctx -u k.pub -r k.priv -c key.ctx 2>/dev/null || return 1
	tpm2_changeauth -c key.ctx -C prim.ctx -r k.priv scen21pw
}

log "== tbl-policyrestart (policy session + policypassword + policyrestart) =="
command -v tpm2_policyrestart >/dev/null 2>&1 || die "tpm2_policyrestart not found"
tpm2_startauthsession -S pol.ctx --policy
tpm2_policypassword -S pol.ctx
tpm2_policyrestart -S pol.ctx
tpm2_flushcontext pol.ctx

log "== tbl-objectchangeauth (tpm2_changeauth on loaded signing child) =="
tpm2_createprimary -C o "${_OWNER[@]}" -c prim.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048
tpm2_create -C prim.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G "${SIG_SCHEME}" -u k.pub -r k.priv \
	-a 'sign|fixedtpm|fixedparent|sensitivedataorigin|userwithauth'
tpm2_load -C prim.ctx -u k.pub -r k.priv -c key.ctx
if ! tpm2_retry_transient 3 "tpm2_changeauth" _do_changeauth_once; then
	die "tpm2_changeauth failed (TCTI/session unstable)"
fi
tpm2_flush_context key.ctx
tpm2_load -C prim.ctx -u k.pub -r k.priv -c key2.ctx
printf 'm' >msg.bin
tpm2_sign -c key2.ctx -p scen21pw -g "${TPM2_SCENARIO_HASH_ALG}" -o sig.bin msg.bin
tpm2_flush_context key2.ctx

log "== PASS scenario_21 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
