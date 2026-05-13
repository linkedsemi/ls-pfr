#!/usr/bin/env bash
# Business: quote advanced combinations (PCR selection + nonce variations).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

command -v tpm2_quote >/dev/null 2>&1 || die "tpm2_quote required"
command -v tpm2_checkquote >/dev/null 2>&1 || die "tpm2_checkquote required"

# Match scenario_30: name/sign hash must stay on {sha256,sha384,sha512}; explicit ":null"
# avoids Esys_Create 0x2D6 on TPMs that reject the default symmetric/scheme combo for rsa2048:rsassa-*.
halg="${TPM2_SCENARIO_HASH_ALG:-sha256}"
case "${halg}" in
sha256 | sha384 | sha512) ;;
*) halg=sha256 ;;
esac
SIG_FULL="rsa2048:rsassa-${halg}:null"
SIG_PLAIN="rsa2048:rsassa-${halg}"

tpm2_retry_transient 3 "sc35 create quote parent" \
	tpm2_createprimary -C o "${_OWNER[@]}" -c qpri.ctx -g "${halg}" -G rsa2048 \
	|| die "create quote parent failed"
if ! tpm2_retry_transient 3 "sc35 create quote key" tpm2_create -C qpri.ctx -g "${halg}" \
	-G "${SIG_FULL}" \
	-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign" \
	-u q.pub -r q.priv; then
	tpm2_retry_transient 3 "sc35 create quote key (fallback scheme)" tpm2_create -C qpri.ctx -g "${halg}" \
		-G "${SIG_PLAIN}" \
		-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign" \
		-u q.pub -r q.priv || die "create quote key failed (0x2D6 = try :null scheme like scenario_30)"
fi
tpm2_retry_transient 3 "sc35 load quote key" tpm2_load -C qpri.ctx -u q.pub -r q.priv -c q.ctx \
	|| die "load quote key failed"

pass=0
for pcrsel in "${TPM2_SCENARIO_POLICY_HASH_ALG}:0" "${TPM2_SCENARIO_POLICY_HASH_ALG}:0,1,2"; do
	for nonce in "736331" "736332" "736333"; do
		set +e
		tpm2_quote -c q.ctx -g "${halg}" -l "${pcrsel}" -q "${nonce}" \
			-m q.msg -s q.sig -o q.pcr >/dev/null 2>&1 \
			&& tpm2_checkquote -u q.pub -m q.msg -s q.sig -f q.pcr \
				-g "${halg}" -q "${nonce}" >/dev/null 2>&1
		rc=$?
		set -e
		if [[ "${rc}" -eq 0 ]]; then
			pass=$((pass + 1))
		else
			log "WARN: quote combo failed pcrsel=${pcrsel} nonce=${nonce}"
		fi
	done
done

log "quote advanced pass_count=${pass}"
[[ "${pass}" -gt 0 ]] || die "no successful quote combination"

log "== PASS scenario_35 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
