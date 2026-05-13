#!/usr/bin/env bash
# Business: stress command/session audit digest pipeline.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init
scenario_endorse_init

: "${TPM2_STRESS_AUDIT_ITERS:=100}"
: "${TPM2_STRESS_AUDIT_SLEEP_MS:=0}"
: "${TPM2_STRESS_AUDIT_INCLUDE_SESSION:=1}"

_scas() {
	if command -v tpm2_setcommandauditstatus >/dev/null 2>&1; then
		tpm2_setcommandauditstatus "$@"
	elif command -v tpm2 >/dev/null 2>&1 && tpm2 setcommandauditstatus --help >/dev/null 2>&1; then
		tpm2 setcommandauditstatus "$@"
	else
		return 127
	fi
}

_gcad() {
	if command -v tpm2_getcommandauditdigest >/dev/null 2>&1; then
		tpm2_getcommandauditdigest "$@"
	elif command -v tpm2 >/dev/null 2>&1 && tpm2 getcommandauditdigest --help >/dev/null 2>&1; then
		tpm2 getcommandauditdigest "$@"
	else
		return 127
	fi
}

_gsad() {
	if command -v tpm2_getsessionauditdigest >/dev/null 2>&1; then
		tpm2_getsessionauditdigest "$@"
	elif command -v tpm2 >/dev/null 2>&1 && tpm2 getsessionauditdigest --help >/dev/null 2>&1; then
		tpm2 getsessionauditdigest "$@"
	else
		return 127
	fi
}

_sleep_ms() {
	local ms=$1
	[[ "${ms}" -gt 0 ]] || return 0
	python3 - <<'PY' "${ms}"
import sys,time
time.sleep(int(sys.argv[1]) / 1000.0)
PY
}

added_getrandom=0
cleanup() {
	set +e
	if [[ "${added_getrandom}" -eq 1 ]]; then
		_scas -C o "${_OWNER[@]}" --clear-list TPM2_CC_GetRandom >/dev/null 2>&1 || true
	fi
	rm -rf "${WORKDIR:-}"
}
trap cleanup EXIT

log "== audit stress =="
log "TCTI=${TPM2TOOLS_TCTI} iters=${TPM2_STRESS_AUDIT_ITERS} include_session=${TPM2_STRESS_AUDIT_INCLUDE_SESSION}"

_scas -C o "${_OWNER[@]}" -g "${TPM2_SCENARIO_HASH_ALG}" || die "setcommandauditstatus unavailable"
_scas -C o "${_OWNER[@]}" TPM2_CC_GetRandom || die "unable to add GetRandom to audit set"
added_getrandom=1

tpm2_createprimary -C o "${_OWNER[@]}" -c opri.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048
tpm2_create -C opri.ctx -g "${TPM2_SCENARIO_HASH_ALG}" \
	-G "rsa2048:rsassa-${TPM2_SCENARIO_HASH_ALG}:null" \
	-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign" \
	-u osign.pub -r osign.priv
tpm2_load -C opri.ctx -u osign.pub -r osign.priv -c osign.ctx

cmd_ok=0
cmd_fail=0
sess_ok=0
sess_fail=0

if [[ "${TPM2_STRESS_AUDIT_INCLUDE_SESSION}" == 1 ]]; then
	tpm2_createprimary -C e "${_ENDORSE[@]}" -c epri.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048 \
		|| die "createprimary -C e failed (set TPM_ENDORSEMENT_AUTH?)"
	tpm2_create -C epri.ctx -g "${TPM2_SCENARIO_HASH_ALG}" \
		-G "rsa2048:rsassa-${TPM2_SCENARIO_HASH_ALG}:null" \
		-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign" \
		-u esign.pub -r esign.priv || die "create endorsement signing key failed"
	tpm2_load -C epri.ctx -u esign.pub -r esign.priv -c esign.ctx || die "load endorsement signing key failed"
fi

for i in $(seq 1 "${TPM2_STRESS_AUDIT_ITERS}"); do
	tpm2_getrandom 8 >/dev/null 2>&1 || true
	if tpm2_retry_transient 3 "getcommandauditdigest" \
		_gcad -g "${TPM2_SCENARIO_HASH_ALG}" -f plain -m "cad_${i}.msg" -s "cad_${i}.sig" -c osign.ctx; then
		cmd_ok=$((cmd_ok + 1))
	else
		cmd_fail=$((cmd_fail + 1))
	fi

	if [[ "${TPM2_STRESS_AUDIT_INCLUDE_SESSION}" == 1 ]]; then
		if tpm2_retry_transient 3 "session-audit-start" tpm2_startauthsession -S aud.ctx --audit-session; then
			tpm2_getrandom 8 -S aud.ctx >/dev/null 2>&1 || true
			if tpm2_retry_transient 3 "getsessionauditdigest" \
				_gsad -g "${TPM2_SCENARIO_HASH_ALG}" -f plain -m "sad_${i}.msg" -s "sad_${i}.sig" -c esign.ctx -S aud.ctx; then
				sess_ok=$((sess_ok + 1))
			else
				sess_fail=$((sess_fail + 1))
			fi
			tpm2_flushcontext aud.ctx >/dev/null 2>&1 || true
		else
			sess_fail=$((sess_fail + 1))
		fi
	fi
	_sleep_ms "${TPM2_STRESS_AUDIT_SLEEP_MS}"
done

log "== summary =="
log "command-audit: ok=${cmd_ok} fail=${cmd_fail}"
if [[ "${TPM2_STRESS_AUDIT_INCLUDE_SESSION}" == 1 ]]; then
	log "session-audit: ok=${sess_ok} fail=${sess_fail}"
fi

if [[ "${cmd_ok}" -eq 0 ]]; then
	die "audit stress failed: no successful command audit digest"
fi
if [[ "${TPM2_STRESS_AUDIT_INCLUDE_SESSION}" == 1 && "${sess_ok}" -eq 0 ]]; then
	die "audit stress failed: no successful session audit digest"
fi

log "== PASS tpm2_stress_audit_digest =="
trap - EXIT
cleanup
exit 0
