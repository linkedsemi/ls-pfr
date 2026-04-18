#!/usr/bin/env bash
# Business: 策略会话骨架（TwPM 可选：tbl-startauthsession, tbl-policypassword,
#   tbl-policygetdigest（主机侧 tpm2_getpolicydigest）, tbl-flushcontext）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

log "== startauthsession (policy session) =="
tpm2_startauthsession -S session.ctx --policy

log "== policypassword + getpolicydigest =="
tpm2_policypassword -S session.ctx
# Debian tpm2-tools 5.x: tpm2_getpolicydigest; older docs sometimes say tpm2_policygetdigest.
if command -v tpm2_getpolicydigest >/dev/null 2>&1; then
	tpm2_getpolicydigest -S session.ctx -o policy.digest
elif command -v tpm2_policygetdigest >/dev/null 2>&1; then
	tpm2_policygetdigest -S session.ctx -o policy.digest
else
	die "tpm2_getpolicydigest not found (install tpm2-tools; policy digest tool was renamed)"
fi

log "== flushcontext session =="
tpm2_flushcontext session.ctx

log "== PASS scenario_08 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
