#!/usr/bin/env bash
# Business: tbl-policyrestart（policy 会话上 restart）+ 与 ObjectChangeAuth 等价的 tpm2_changeauth（子密钥口令变更）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

log "TCTI=${TPM2TOOLS_TCTI}"

log "== tbl-policyrestart (policy session + policypassword + policyrestart) =="
command -v tpm2_policyrestart >/dev/null 2>&1 || die "tpm2_policyrestart not found"
tpm2_startauthsession -S pol.ctx --policy
tpm2_policypassword -S pol.ctx
tpm2_policyrestart -S pol.ctx
tpm2_flushcontext pol.ctx

log "== tbl-objectchangeauth (tpm2_changeauth on loaded signing child) =="
tpm2_createprimary -C o "${_OWNER[@]}" -c prim.ctx -g sha256 -G rsa2048
tpm2_create -C prim.ctx -G rsa2048:rsassa-sha256 -u k.pub -r k.priv \
	-a 'sign|fixedtpm|fixedparent|sensitivedataorigin|userwithauth'
tpm2_load -C prim.ctx -u k.pub -r k.priv -c key.ctx
tpm2_changeauth -c key.ctx -C prim.ctx -r k.priv scen21pw
tpm2_flushcontext key.ctx
tpm2_load -C prim.ctx -u k.pub -r k.priv -c key2.ctx
printf 'm' >msg.bin
tpm2_sign -c key2.ctx -p scen21pw -g sha256 -o sig.bin msg.bin
tpm2_flushcontext key2.ctx

log "== PASS scenario_21 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
