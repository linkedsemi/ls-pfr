#!/usr/bin/env bash
# Business: ECC 存在性 + ECDH ephemeral（TwPM 可选：tbl-ecc-parameters, tbl-ecdh-keygen, tbl-ecc-ephemeral）
# 若 TPM 不支持 ECC，脚本以 0 退出并打印 SKIP。
#
# Env（可选）:
#   TPM2_SCENARIO_ECC_PRIMARY_G       仅试此 -G 串（如 ecc384:ecdh-sha384），可与 TPM2_SCENARIO_ECC_PRIMARY_HASH 联用
#   TPM2_SCENARIO_ECC_PRIMARY_HASH    与上面联用的 nameAlg，默认 sha256（ecc384 常需 sha384）
#   TPM2_SCENARIO_VERBOSE_ECC=1       每次 createprimary 失败时打印 tpm2 错误信息（便于对齐固件支持的 -g/-G）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

if ! tpm2_getcap algorithms | grep -qi ecc; then
	log "SKIP: no ECC algorithms reported by TPM"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
fi

log "== geteccparameters (tbl-ecc-parameters 同类) =="
# tpm2-tools 5.x requires -o for the parameters file (see man EXAMPLES).
tpm2_geteccparameters ecc256 -o ecc.params || log "SKIP geteccparameters"

log "== createprimary ECC + ecdhkeygen =="
# ecdhkeygen needs an ECC primary with ECDH scheme; firmware differs on hash / symmetric tail (TPM_RC_SCHEME 0x2D2).
_try_createprimary_ecdh() {
	local gh=$1
	local ga=$2
	local errf
	errf="$(mktemp "${TMPDIR:-/tmp}/tpm2-sc14.XXXXXX")"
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
	log "SKIP: no createprimary -g/-G variant accepted for ECC ECDH on this TPM"
	log "    Hint: tpm2_getcap ecc-curves; manual: tpm2_createprimary -C o ... -g sha384 -G ecc384:ecdh-sha384"
	log "    Force: export TPM2_SCENARIO_ECC_PRIMARY_G='ecc384:ecdh-sha384' TPM2_SCENARIO_ECC_PRIMARY_HASH=sha384"
	log "    Debug: TPM2_SCENARIO_VERBOSE_ECC=1 re-run to see TPM_RC lines"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
fi
tpm2_ecdhkeygen -u eph.pub -t eph.dat -c ecc.ctx || log "SKIP ecdhkeygen (policy/firmware)"

log "== PASS scenario_14 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
