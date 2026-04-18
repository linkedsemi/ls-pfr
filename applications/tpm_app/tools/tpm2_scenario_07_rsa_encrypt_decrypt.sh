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
tpm2_createprimary -C o "${_OWNER[@]}" -c pri.ctx -g sha256 -G rsa2048
tpm2_create -C pri.ctx -G rsa2048:rsaes \
	-u dec.pub -r dec.priv \
	-a 'decrypt|fixedtpm|fixedparent|sensitivedataorigin|userwithauth'
tpm2_load -C pri.ctx -u dec.pub -r dec.priv -c dec.ctx

log "== rsaencrypt / rsadecrypt =="
# Debian tpm2-tools 5.7: plaintext/ciphertext are trailing ARGUMENTs, not -i (see man EXAMPLES).
tpm2_rsaencrypt -c dec.ctx -s rsaes -o cipher.bin plain.bin
tpm2_rsadecrypt -c dec.ctx -s rsaes -o round.bin cipher.bin
cmp -s plain.bin round.bin || die "rsa roundtrip mismatch"

log "== PASS scenario_07 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
