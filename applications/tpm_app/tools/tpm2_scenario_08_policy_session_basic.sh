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

log "== startauthsession + policypassword + getpolicydigest (retry on TCTI 0xA000A) =="
_run_policy_session_basic() {
	rm -f session.ctx policy.digest
	tpm2_startauthsession -S session.ctx --policy || return 1
	tpm2_policypassword -S session.ctx || return 1
	# Debian tpm2-tools 5.x: tpm2_getpolicydigest; older docs sometimes say tpm2_policygetdigest.
	if command -v tpm2_getpolicydigest >/dev/null 2>&1; then
		tpm2_getpolicydigest -S session.ctx -o policy.digest || return 1
	elif command -v tpm2_policygetdigest >/dev/null 2>&1; then
		tpm2_policygetdigest -S session.ctx -o policy.digest || return 1
	else
		return 1
	fi
}
if ! command -v tpm2_getpolicydigest >/dev/null 2>&1 \
	&& ! command -v tpm2_policygetdigest >/dev/null 2>&1; then
	die "tpm2_getpolicydigest not found (install tpm2-tools; policy digest tool was renamed)"
fi
tpm2_retry_transient 5 "scenario_08 policy session" _run_policy_session_basic ||
	die "policy session flow failed after retries (TCTI IO / ESAPI sequence)"

log "== flushcontext session =="
tpm2_retry_transient 3 "flush session ctx" tpm2_flushcontext session.ctx ||
	die "flushcontext failed after retries"

log "== PASS scenario_08 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
