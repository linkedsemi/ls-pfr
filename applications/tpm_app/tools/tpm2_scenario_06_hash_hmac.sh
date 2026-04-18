#!/usr/bin/env bash
# Business: TPM 内哈希 + HMAC（TwPM 推荐/可选：tbl-hash, tbl-hmac）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

printf 'hash-me' >data.bin
log "== tpm2_hash (tbl-hash) =="
tpm2_hash -C o -g sha256 -o digest.bin -t ticket.bin data.bin
[[ -s digest.bin ]] || die "empty digest"

log "== tpm2_createprimary + HMAC key + tpm2_hmac (tbl-hmac) =="
tpm2_createprimary -C o "${_OWNER[@]}" -c pri.ctx -g sha256 -G rsa2048
# Keyed-hash / HMAC naming varies; explicit -a can drop defaults and reject on some TPMs — prefer defaults.
rm -f hmac.pub hmac.priv
_hmac_spec=""
for spec in hmac-sha256 hmac keyedhash:hmac-sha256 keyedhash hmac-sha384; do
	if tpm2_create -C pri.ctx -g sha256 -G "${spec}" -u hmac.pub -r hmac.priv 2>/dev/null; then
		_hmac_spec="${spec}"
		break
	fi
	if tpm2_create -C pri.ctx -G "${spec}" -u hmac.pub -r hmac.priv 2>/dev/null; then
		_hmac_spec="${spec}"
		break
	fi
	rm -f hmac.pub hmac.priv
done
[[ -n "${_hmac_spec}" ]] || die "tpm2_create HMAC child failed (tried several -G / -g combinations)"
log "HMAC key created with: -G ${_hmac_spec}"
tpm2_load -C pri.ctx -u hmac.pub -r hmac.priv -c hmac.ctx
printf 'hmac-me' >hm.dat
tpm2_hmac -c hmac.ctx -g sha256 hm.dat --hex 2>/dev/null || tpm2_hmac -c hmac.ctx -g sha256 --hex hm.dat
echo

log "== PASS scenario_06 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
