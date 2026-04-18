#!/usr/bin/env bash
# Business: tbl-ecdh-zgen — 在 ECC ECDH primary 上 ecdhkeygen + ecdhzgen（Z 点）
# 依赖与 scenario_14 相同；无 ECC / 无子命令 / 固件拒绝则 SKIP。
#
# Env: 与 tpm2_scenario_14_ecc_ecdh_keygen.sh 相同（TPM2_SCENARIO_ECC_PRIMARY_G / _HASH / VERBOSE_ECC）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

if ! command -v tpm2_ecdhzgen >/dev/null 2>&1; then
	log "SKIP: tpm2_ecdhzgen not in PATH"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
fi

if ! tpm2_getcap algorithms 2>/dev/null | grep -qi ecc; then
	log "SKIP: no ECC algorithms reported by TPM"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
fi

_try_createprimary_ecdh() {
	local gh=$1
	local ga=$2
	local errf
	errf="$(mktemp "${TMPDIR:-/tmp}/tpm2-sc25.XXXXXX")"
	if tpm2_createprimary -C o "${_OWNER[@]}" -c ecc.ctx -g "${gh}" -G "${ga}" 2>"${errf}"; then
		rm -f "${errf}"
		return 0
	fi
	if [[ "${TPM2_SCENARIO_VERBOSE_ECC:-}" == 1 ]]; then
		log "    createprimary -g ${gh} -G ${ga} failed:"
		sed 's/^/      /' "${errf}" || true
	fi
	rm -f "${errf}"
	return 1
}

ecdh_primary_ok=false
if [[ -n "${TPM2_SCENARIO_ECC_PRIMARY_G:-}" ]]; then
	_egh="${TPM2_SCENARIO_ECC_PRIMARY_HASH:-sha256}"
	log "    (override) -g ${_egh} -G ${TPM2_SCENARIO_ECC_PRIMARY_G}"
	if _try_createprimary_ecdh "${_egh}" "${TPM2_SCENARIO_ECC_PRIMARY_G}"; then
		ecdh_primary_ok=true
	fi
fi
if [[ "${ecdh_primary_ok}" != true ]]; then
	for pair in \
		"sha256 ecc256:ecdh" \
		"sha256 ecc256:ecdh-sha384" \
		"sha256 ecc256:ecdh-sha256" \
		"sha256 ecc256:ecdh-sha1" \
		"sha256 ecc256:ecdh-sha256:null" \
		"sha256 ecc256:ecdh:null" \
		"sha384 ecc384:ecdh-sha384" \
		"sha384 ecc384:ecdh-sha256" \
		"sha256 ecc384:ecdh-sha256" \
		"sha256 ecc384:ecdh-sha384" \
		"sha256 ecc521:ecdh-sha256" \
		"sha384 ecc521:ecdh-sha384"; do
		gh="${pair%% *}"
		ga="${pair#* }"
		if _try_createprimary_ecdh "${gh}" "${ga}"; then
			ecdh_primary_ok=true
			break
		fi
	done
fi
if [[ "${ecdh_primary_ok}" != true ]]; then
	log "SKIP: no createprimary -g/-G ECC ECDH variant accepted"
	log "    Hint: TPM2_SCENARIO_ECC_PRIMARY_G / TPM2_SCENARIO_ECC_PRIMARY_HASH / TPM2_SCENARIO_VERBOSE_ECC=1 (see scenario_14 header)"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
fi

log "== ecdhkeygen + ecdhzgen =="
tpm2_ecdhkeygen -u eph.pub -t eph.dat -c ecc.ctx || {
	log "SKIP: ecdhkeygen failed"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
}
tpm2_ecdhzgen -u eph.pub -o zpoint.bin -c ecc.ctx || {
	log "SKIP: ecdhzgen failed (scheme / firmware)"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
}
[[ -s zpoint.bin ]] || die "ecdh_zgen: empty output"

log "== PASS scenario_25 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
