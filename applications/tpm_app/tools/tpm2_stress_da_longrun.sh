#!/usr/bin/env bash
# Business: DA parameter long-run behavior stress.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

: "${TPM2_STRESS_DA_ITERS:=120}"
: "${TPM2_STRESS_DA_MAXTRIES:=8}"
: "${TPM2_STRESS_DA_RECOVERY:=60}"
: "${TPM2_STRESS_DA_LOCKOUT_RECOVERY:=120}"

command -v tpm2_dictionarylockout >/dev/null 2>&1 || {
	log "SKIP: tpm2_dictionarylockout not available"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
}

log "== configure DA parameters =="
tpm2_dictionarylockout -s -n "${TPM2_STRESS_DA_MAXTRIES}" -t "${TPM2_STRESS_DA_RECOVERY}" \
	-l "${TPM2_STRESS_DA_LOCKOUT_RECOVERY}" "${_OWNER[@]}" >/dev/null 2>&1 || true

log "== create auth-protected key =="
tpm2_createprimary -C o "${_OWNER[@]}" -c dpri.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048
tpm2_create -C dpri.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G "rsa2048:rsassa-${TPM2_SCENARIO_HASH_ALG}" \
	-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign" \
	-p da-good -u d.pub -r d.priv
tpm2_load -C dpri.ctx -u d.pub -r d.priv -c d.ctx
echo -n "da-stress" > msg.bin

ok=0
bad=0
for i in $(seq 1 "${TPM2_STRESS_DA_ITERS}"); do
	if tpm2_sign -c d.ctx -p da-bad -g "${TPM2_SCENARIO_HASH_ALG}" -o "d${i}.sig" msg.bin >/dev/null 2>&1; then
		ok=$((ok + 1))
	else
		bad=$((bad + 1))
	fi
	if (( i % 20 == 0 )); then
		tpm2_getcap properties-variable 2>/dev/null | grep -iE 'MAX_AUTH_FAIL|LOCKOUT_COUNTER|LOCKOUT_INTERVAL' || true
	fi
done

log "DA longrun wrong-auth attempts: fail_expected=${bad} unexpected_success=${ok}"
if command -v tpm2_dictionarylockout >/dev/null 2>&1; then
	tpm2_dictionarylockout -c >/dev/null 2>&1 || true
fi

log "== PASS tpm2_stress_da_longrun =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
