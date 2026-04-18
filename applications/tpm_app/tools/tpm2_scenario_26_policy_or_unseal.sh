#!/usr/bin/env bash
# Business: tbl-policyor — policypcr digest 与 policypassword digest 做 OR，建 sealed 对象并用 password 分支 unseal
# （对齐 tpm2_policyor(1) EXAMPLES；PCR 分支不跑以免依赖 PCR 变更）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

log "TCTI=${TPM2TOOLS_TCTI}"

log "== pcrread for policy.pcr (sha256:0) =="
tpm2_pcrread -o pcr0.bin sha256:0

log "== trial: policypcr -> policy.pcr =="
tpm2_startauthsession -S s1.ctx --trial
tpm2_policypcr -S s1.ctx -l sha256:0 -f pcr0.bin -L policy.pcr
tpm2_flushcontext s1.ctx

log "== trial: policypassword -> policy.pass =="
tpm2_startauthsession -S s2.ctx --trial
tpm2_policypassword -S s2.ctx
tpm2_getpolicydigest -S s2.ctx -o policy.pass
tpm2_flushcontext s2.ctx

log "== trial: policyor -> policy.or =="
tpm2_startauthsession -S s3.ctx --trial
tpm2_policyor -S s3.ctx -L policy.or sha256:policy.pass,policy.pcr
tpm2_flushcontext s3.ctx

log "== createprimary + sealed object (-L policy.or) =="
tpm2_createprimary -C o "${_OWNER[@]}" -c prim.ctx -g sha256 -G rsa2048
printf 'scen26-secret' | tpm2_create -C prim.ctx -L policy.or -G keyedhash -u seal.pub -r seal.priv -i- \
	|| printf 'scen26-secret' | tpm2_create -C prim.ctx -L policy.or -u seal.pub -r seal.priv -i-
tpm2_load -C prim.ctx -u seal.pub -r seal.priv -c seal.ctx

log "== policy session: password branch + policyor + unseal =="
tpm2_startauthsession -S ps.ctx --policy-session
tpm2_policypassword -S ps.ctx
tpm2_policyor -S ps.ctx sha256:policy.pass,policy.pcr
tpm2_unseal -c seal.ctx -p session:ps.ctx -o unseal.out
tpm2_flushcontext ps.ctx

cmp -s unseal.out <(printf 'scen26-secret') || die "unseal content mismatch"

tpm2_flushcontext seal.ctx 2>/dev/null || true

log "== PASS scenario_26 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
