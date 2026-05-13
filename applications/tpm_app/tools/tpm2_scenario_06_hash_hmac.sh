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
tpm2_hash -C o -g "${TPM2_SCENARIO_HASH_ALG}" -o digest.bin -t ticket.bin data.bin
[[ -s digest.bin ]] || die "empty digest"

log "== tpm2_createprimary + HMAC key + tpm2_hmac (tbl-hmac) =="
tpm2_createprimary -C o "${_OWNER[@]}" -c pri.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048
# Keyed-hash / HMAC naming varies; explicit -a can drop defaults and reject on some TPMs — prefer defaults.
rm -f hmac.pub hmac.priv
_hmac_spec=""
for spec in "hmac-${TPM2_SCENARIO_HASH_ALG}" hmac-sha256 hmac-sha384 hmac-sha512 hmac keyedhash:hmac-sha256 keyedhash; do
	if tpm2_create -C pri.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G "${spec}" -u hmac.pub -r hmac.priv 2>/dev/null \
		&& [[ -s hmac.pub && -s hmac.priv ]]; then
		_hmac_spec="${spec}"
		break
	fi
	if tpm2_create -C pri.ctx -G "${spec}" -u hmac.pub -r hmac.priv 2>/dev/null \
		&& [[ -s hmac.pub && -s hmac.priv ]]; then
		_hmac_spec="${spec}"
		break
	fi
	rm -f hmac.pub hmac.priv
done
[[ -n "${_hmac_spec}" ]] || die "tpm2_create HMAC child failed (tried several -G / -g combinations)"
log "HMAC key created with: -G ${_hmac_spec}"
tpm2_load -C pri.ctx -u hmac.pub -r hmac.priv -c hmac.ctx
[[ -s hmac.ctx ]] || die "tpm2_load did not produce hmac.ctx"

# Derive actual HMAC key hash algorithm from public area (some toolchains default
# to sha256 even when scenario hash is sha512 unless -G explicitly pins hash).
_hmac_key_hash_alg="$(tpm2_readpublic -c hmac.ctx 2>/dev/null \
	| awk '/hash-alg:/{getline; gsub(/[[:space:]]/, "", $2); print $2; exit}')"
[[ -n "${_hmac_key_hash_alg}" ]] || _hmac_key_hash_alg="${TPM2_SCENARIO_HASH_ALG}"
log "HMAC key hash-alg: ${_hmac_key_hash_alg}"

printf 'hmac-me' >hm.dat
tpm2_hmac -c hmac.ctx -g "${_hmac_key_hash_alg}" hm.dat --hex 2>/dev/null \
	|| tpm2_hmac -c hmac.ctx -g "${_hmac_key_hash_alg}" --hex hm.dat
echo

log "== PASS scenario_06 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
