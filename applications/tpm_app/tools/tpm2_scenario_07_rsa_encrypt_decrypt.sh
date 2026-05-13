#!/usr/bin/env bash
# Business: RSA 加解密（TwPM 可选：tbl-rsa-encrypt, tbl-rsa-decrypt）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

printf 'secret-plaintext' >plain.bin
log "== create RSA decrypt child (rsaes) =="
tpm2_createprimary -C o "${_OWNER[@]}" -c pri.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048

_create_rsa_dec_child() {
	local i
	for i in 1 2; do
		rm -f dec.pub dec.priv
		tpm2_create -C pri.ctx -G rsa2048:rsaes \
			-u dec.pub -r dec.priv \
			-a 'decrypt|fixedtpm|fixedparent|sensitivedataorigin|userwithauth' || true
		if [[ -s dec.pub && -s dec.priv ]]; then
			return 0
		fi
		log "WARN: tpm2_create did not produce dec.pub/dec.priv (attempt ${i}/2)"
		tpm2_flushcontext -t >/dev/null 2>&1 || true
		tpm2_flushcontext -s >/dev/null 2>&1 || true
	done
	return 1
}

_create_rsa_dec_child || die "tpm2_create failed (likely TPM_RC_OBJECT_MEMORY/0x902): no dec.pub/dec.priv generated"
tpm2_load -C pri.ctx -u dec.pub -r dec.priv -c dec.ctx
[[ -s dec.ctx ]] || die "tpm2_load did not produce dec.ctx"

log "== rsaencrypt / rsadecrypt =="
# Debian tpm2-tools 5.7: plaintext/ciphertext are trailing ARGUMENTs, not -i (see man EXAMPLES).
tpm2_rsaencrypt -c dec.ctx -s rsaes -o cipher.bin plain.bin
tpm2_rsadecrypt -c dec.ctx -s rsaes -o round.bin cipher.bin
cmp -s plain.bin round.bin || die "rsa roundtrip mismatch"

log "== PASS scenario_07 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
