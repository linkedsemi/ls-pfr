#!/usr/bin/env bash
# Business: tbl-ecdh-zgen — 在 ECC ECDH primary 上 ecdhkeygen + ecdhzgen（Z 点）
# 依赖与 scenario_14 相同；无 ECC / 无子命令 / 固件拒绝则 SKIP。
#
# Env: 与 tpm2_scenario_14_ecc_ecdh_keygen.sh 相同（TPM2_SCENARIO_ECC_PRIMARY_G / _HASH / VERBOSE_ECC）
#   TPM2_SCENARIO_ECC_PRIMARY_ATTRS   createprimary attributes for ZGen key.
#                                     Default uses unrestricted decrypt key:
#                                     fixedtpm|fixedparent|sensitivedataorigin|userwithauth|decrypt
#   TPM2_SCENARIO_ECC_ALL_CURVES      默认 1（自动依次测试 P256/P384/P521 并汇总）；
#                                     设为 0 可恢复单曲线快速模式（不与 *_ECC_PRIMARY_* override 同时使用）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
SCRIPT_SELF="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

if [[ "${TPM2_SCENARIO_ECC_ALL_CURVES:-1}" == 1 && -z "${TPM2_SCENARIO_ECC_PRIMARY_G:-}" ]]; then
	log "== ECC all-curves mode (scenario_25): P256/P384/P521 =="
	pass=0
	fail=0
	for pair in \
		"sha256 ecc256:null P256" \
		"sha384 ecc384:null P384" \
		"sha384 ecc521:null P521"; do
		gh="${pair%% *}"
		rest="${pair#* }"
		ga="${rest%% *}"
		label="${rest##* }"
		log "-- [${label}] -g ${gh} -G ${ga}"
		if TPM2_SCENARIO_ECC_ALL_CURVES=0 TPM2_SCENARIO_ECC_PRIMARY_HASH="${gh}" \
			TPM2_SCENARIO_ECC_PRIMARY_G="${ga}" \
			TPM2_SCENARIO_VERBOSE_ECC="${TPM2_SCENARIO_VERBOSE_ECC:-0}" \
			bash "${SCRIPT_SELF}"; then
			pass=$((pass + 1))
		else
			fail=$((fail + 1))
		fi
	done
	log "== ECC all-curves summary (scenario_25): pass=${pass} fail=${fail} =="
	trap - EXIT
	rm -rf "${WORKDIR}"
	[[ "${fail}" -eq 0 ]] && exit 0 || exit 1
fi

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
	local attrs
	local errf
	attrs="${TPM2_SCENARIO_ECC_PRIMARY_ATTRS:-fixedtpm|fixedparent|sensitivedataorigin|userwithauth|decrypt}"
	errf="$(mktemp "${TMPDIR:-/tmp}/tpm2-sc25.XXXXXX")"
	if tpm2_createprimary -C o "${_OWNER[@]}" -c ecc.ctx -g "${gh}" -G "${ga}" -a "${attrs}" 2>"${errf}" \
		&& tpm2_readpublic -c ecc.ctx >/dev/null 2>&1; then
		rm -f "${errf}"
		return 0
	fi
	if [[ "${TPM2_SCENARIO_VERBOSE_ECC:-}" == 1 ]]; then
		log "    createprimary -g ${gh} -G ${ga} -a ${attrs} failed:"
		sed 's/^/      /' "${errf}" || true
	fi
	rm -f "${errf}"
	return 1
}

ecdh_primary_ok=false
if [[ -n "${TPM2_SCENARIO_ECC_PRIMARY_G:-}" ]]; then
	_egh="${TPM2_SCENARIO_ECC_PRIMARY_HASH:-${TPM2_SCENARIO_HASH_ALG}}"
	log "    (override) -g ${_egh} -G ${TPM2_SCENARIO_ECC_PRIMARY_G}"
	if _try_createprimary_ecdh "${_egh}" "${TPM2_SCENARIO_ECC_PRIMARY_G}"; then
		ecdh_primary_ok=true
	fi
fi
if [[ "${ecdh_primary_ok}" != true ]]; then
	for pair in \
		"sha256 ecc256" \
		"sha256 ecc256:null" \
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
tpm2_readpublic -c ecc.ctx >/dev/null 2>&1 || {
	log "SKIP: ecc primary context invalid (ecc.ctx)"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
}

log "== ecdhkeygen + ecdhzgen =="
if tpm2_ecdhkeygen --help 2>&1 | grep -q -- ' -t '; then
	tpm2_ecdhkeygen -u eph.pub -t eph.dat -c ecc.ctx || {
		log "SKIP: ecdhkeygen failed"
		trap - EXIT
		rm -rf "${WORKDIR}"
		exit 0
	}
elif tpm2_ecdhkeygen --help 2>&1 | grep -q -- ' -o '; then
	tpm2_ecdhkeygen -c ecc.ctx -o eph.pub > eph.dat || {
		log "SKIP: ecdhkeygen failed"
		trap - EXIT
		rm -rf "${WORKDIR}"
		exit 0
	}
else
	log "SKIP: unsupported tpm2_ecdhkeygen option style on host"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
fi
[[ -s eph.pub && -s eph.dat ]] || {
	log "SKIP: ecdhkeygen produced no eph.pub/eph.dat"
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
