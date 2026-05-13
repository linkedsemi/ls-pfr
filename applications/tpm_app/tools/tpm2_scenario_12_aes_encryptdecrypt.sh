#!/usr/bin/env bash
# Business: 对称加解密（TwPM 可选：tbl-encryptdecrypt）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

tpm2_createprimary -C o "${_OWNER[@]}" -c pri.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048
# Do not replace tpm2_create(1) default -a: defaults include sign|encrypt + decrypt;
# an explicit list with only "decrypt" drops SIGN_ENCRYPT and TPM2_EncryptDecrypt2 returns 0x182.
_create_sym_child() {
	local i
	for i in 1 2; do
		rm -f s.pub s.priv
		tpm2_create -C pri.ctx -G aes128cfb -u s.pub -r s.priv || true
		if [[ -s s.pub && -s s.priv ]]; then
			return 0
		fi
		log "WARN: tpm2_create did not produce s.pub/s.priv (attempt ${i}/2)"
		tpm2_flushcontext -t >/dev/null 2>&1 || true
		tpm2_flushcontext -s >/dev/null 2>&1 || true
	done
	return 1
}

_create_sym_child || die "tpm2_create sym child failed (likely TPM_RC_OBJECT_MEMORY/0x902)"
tpm2_load -C pri.ctx -u s.pub -r s.priv -c sym.ctx
[[ -s sym.ctx ]] || die "tpm2_load did not produce sym.ctx"

printf 'aes-plain' >pt.bin
dd if=/dev/zero bs=16 count=1 status=none of=iv.bin

log "== tpm2_encryptdecrypt =="
# Debian tpm2-tools 5.x: input file is a trailing positional argument, not -I.
tpm2_encryptdecrypt -c sym.ctx -o ct.bin --iv iv.bin pt.bin

log "== tpm2_encryptdecrypt decrypt roundtrip =="
tpm2_encryptdecrypt -d -c sym.ctx -o pt2.bin --iv iv.bin ct.bin \
	|| tpm2_encryptdecrypt --decrypt -c sym.ctx -o pt2.bin --iv iv.bin ct.bin

cmp -s pt.bin pt2.bin || die "aes roundtrip mismatch"

log "== PASS scenario_12 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
