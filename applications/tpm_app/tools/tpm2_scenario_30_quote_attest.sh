#!/usr/bin/env bash
# Business: quote attestation (quote + checkquote).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

for c in tpm2_quote tpm2_checkquote; do
	command -v "${c}" >/dev/null 2>&1 || {
		log "SKIP: ${c} not in PATH"
		trap - EXIT
		rm -rf "${WORKDIR}"
		exit 0
	}
done

# Name/sign hash for objects and quote signature (-g); must stay on {sha256,sha384,sha512} for ESYS/tpm2_quote.
halg="${TPM2_SCENARIO_HASH_ALG:-sha256}"
case "${halg}" in
sha256 | sha384 | sha512) ;;
*) halg=sha256 ;;
esac
SIG_FULL="rsa2048:rsassa-${halg}:null"
SIG_PLAIN="rsa2048:rsassa-${halg}"

_do_quote() {
	local ph="${TPM2_SCENARIO_POLICY_HASH_ALG}"
	case "${ph}" in
	sha256 | sha384 | sha512 | sha1) ;;
	*) ph=sha256 ;;
	esac
	local errf=quote.err.log
	: >"${errf}"
	# Nonce: hex string (common) or file (some builds)
	printf '%s' "${NONCE}" >nonce.hex.txt 2>/dev/null || true
	echo -n "${NONCE}" | xxd -r -p >nonce.bin 2>/dev/null || true

	_q_one() {
		local sel=$1
		shift
		tpm2_quote -c qk.ctx -g "${halg}" -l "${sel}" "$@" \
			-m quote.msg -s quote.sig -o quote.pcr 2>>"${errf}" && return 0
		return 1
	}

	# Try several PCR banks: firmware TPMs often only SHA1 bank is allocated; TwPM/ms-ref may differ.
	local -a sels=(
		"${ph}:0,1"
		"${ph}:0"
		"${halg}:0,1"
		"${halg}:0"
		"sha256:0,1"
		"sha256:0"
		"sha384:0"
		"sha512:0"
		"sha1:0,1"
		"sha1:0"
	)
	local sel
	for sel in "${sels[@]}"; do
		if _q_one "${sel}" -q "${NONCE}"; then return 0; fi
		if [[ -s nonce.bin ]] && _q_one "${sel}" -q nonce.bin; then return 0; fi
	done

	if [[ "${TPM2_SCENARIO_VERBOSE_QUOTE:-0}" == 1 ]]; then
		log "WARN: tpm2_quote failing combinations; full stderr in ${WORKDIR}/${errf}:"
		sed 's/^/  /' "${errf}" || true
	else
		log "WARN: tpm2_quote failed (set TPM2_SCENARIO_VERBOSE_QUOTE=1 for full log); stderr tail:"
		tail -n 28 "${errf}" | sed 's/^/  /' || true
	fi
	return 1
}

_do_checkquote() {
	tpm2_checkquote -u qk.pub -m quote.msg -s quote.sig -f quote.pcr \
		-g "${halg}" -q "${NONCE}" 2>/dev/null && return 0
	if [[ -s nonce.bin ]]; then
		tpm2_checkquote -u qk.pub -m quote.msg -s quote.sig -f quote.pcr \
			-g "${halg}" -q nonce.bin 2>/dev/null && return 0
	fi
	tpm2_checkquote -u qk.pub -m quote.msg -s quote.sig -f quote.pcr \
		-g "${halg}" -q "${NONCE}" >/dev/null
}

log "== create quote key =="
tpm2_retry_transient 3 "create quote parent" \
	tpm2_createprimary -C o "${_OWNER[@]}" -c prim.ctx -g "${halg}" -G rsa2048 \
	|| die "create quote parent failed"
if ! tpm2_retry_transient 3 "create quote key" tpm2_create -C prim.ctx -g "${halg}" \
	-G "${SIG_FULL}" \
	-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign" \
	-u qk.pub -r qk.priv; then
	tpm2_retry_transient 3 "create quote key (fallback scheme)" tpm2_create -C prim.ctx -g "${halg}" \
		-G "${SIG_PLAIN}" \
		-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign" \
		-u qk.pub -r qk.priv || die "create quote key failed"
fi
tpm2_retry_transient 3 "load quote key" tpm2_load -C prim.ctx -u qk.pub -r qk.priv -c qk.ctx \
	|| die "load quote key failed"

log "== quote PCR and verify signature =="
NONCE="7363656e33302d6e6f6e6365"
tpm2_retry_transient 3 "quote" _do_quote || die "quote failed"

[[ -s quote.msg && -s quote.sig && -s quote.pcr ]] || die "quote output missing"
tpm2_retry_transient 3 "checkquote" _do_checkquote || die "checkquote failed"

log "== PASS scenario_30 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
