#!/usr/bin/env bash
# Business: 完整 ECC 场景（在 ECDH 基础上）— 每轮：getcap 曲线 + geteccparameters + ECDSA 签验
#   + ECDH primary / ecdhkeygen / ecdhzgen（Z）
# TwPM: tbl-ecc-parameters, tbl-ecdh-keygen, tbl-ecc-ephemeral, tbl-ecdh-zgen, tbl-sign, tbl-verifysignature
# 无 ECC 则 SKIP(0)。曲线不在 ecc-curves 则 SKIP 该轮。签验失败 FAIL。ECDH/ZGen 失败仅 SKIP 该步。
#
# Env:
#   TPM2_SCENARIO_ECC_ALL_CURVES      默认 1：P256+P384 两轮（TwPM/驱动通常无 P521）；0=单轮
#   TPM2_SCENARIO_ECC_INCLUDE_P521    设为 1 时多轮追加 P521（仅软件 TPM 等支持时）
#   TPM2_SCENARIO_ECC_CURVE           单轮 p256|p384|p521|sm2（默认 p256）
#   TPM2_SCENARIO_ECC_INCLUDE_SM2     设为 1 多轮时追加 SM2
#   TPM2_SCENARIO_ECC_PRIMARY_G       仅 ECDH 段强制 -G
#   TPM2_SCENARIO_ECC_PRIMARY_HASH    与上联用 -g
#   TPM2_SCENARIO_VERBOSE_ECC=1       打印 ECDH createprimary 失败详情
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

SC14_ECC_CAP_FILE=""

# label  gh       curve    sign_G
# 默认两轮：TwPM/OTBN 侧通常仅保证 P256+P384（P521 见 TPM2_SCENARIO_ECC_INCLUDE_P521）
SC14_CURVES=(
	"P256 sha256 ecc256 ecc256:ecdsa"
	"P384 sha384 ecc384 ecc384:ecdsa"
)
SC14_P521_ROUND="P521 sha384 ecc521 ecc521:ecdsa"

_sc14_cap_probe() {
	log "== TPM ECC capabilities =="
	if ! tpm2_getcap algorithms 2>/dev/null | grep -qi ecc; then
		return 1
	fi
	SC14_ECC_CAP_FILE="$(mktemp "${TMPDIR:-/tmp}/tpm2-sc14-cap.XXXXXX")"
	if tpm2_getcap ecc-curves >"${SC14_ECC_CAP_FILE}" 2>/dev/null; then
		cat "${SC14_ECC_CAP_FILE}"
	else
		log "    (ecc-curves unavailable — try curves by name)"
		: >"${SC14_ECC_CAP_FILE}"
	fi
	return 0
}

_sc14_curve_in_cap() {
	local curve=$1
	[[ -s "${SC14_ECC_CAP_FILE}" ]] || return 0
	case "${curve}" in
	ecc256) grep -qE 'NIST_P256|TPM2_ECC_NIST_P256|:0x0*3([^0-9a-fA-F]|$)' "${SC14_ECC_CAP_FILE}" ;;
	ecc384) grep -qE 'NIST_P384|TPM2_ECC_NIST_P384|:0x0*4([^0-9a-fA-F]|$)' "${SC14_ECC_CAP_FILE}" ;;
	ecc521) grep -qE 'NIST_P521|TPM2_ECC_NIST_P521|:0x0*5([^0-9a-fA-F]|$)' "${SC14_ECC_CAP_FILE}" ;;
	ecc_sm2 | ecc_sm2_p256)
		grep -qEi 'SM2|TPM2_ECC_SM2|0x0*20' "${SC14_ECC_CAP_FILE}"
		;;
	*) return 0 ;;
	esac
}

_sc14_resolve_sm2_curve() {
	if _sc14_curve_in_cap ecc_sm2; then
		echo ecc_sm2
	elif _sc14_curve_in_cap ecc_sm2_p256; then
		echo ecc_sm2_p256
	else
		echo ecc_sm2
	fi
}

_sc14_geteccparameters() {
	local curve=$1 label=$2
	log "== [${label}] geteccparameters ${curve} =="
	tpm2_geteccparameters "${curve}" -o "ecc-${curve}.params" \
		|| log "SKIP [${label}] geteccparameters ${curve}"
}

# 标准 ECDSA：独立 primary + 签名子密钥 + sign + verifysignature
_sc14_sign_verify() {
	local gh=$1 curve=$2 sign_g=$3 label=$4
	local scheme sign_hash h pairs=() line na sg_try
	log "== [${label}] ECDSA sign/verify (-g ${gh} -G ${curve}) =="
	if ! tpm2_createprimary -C o "${_OWNER[@]}" -c signpri.ctx -g "${gh}" -G "${curve}" >/dev/null 2>&1; then
		tpm2_createprimary -C o "${_OWNER[@]}" -c signpri.ctx -g "${gh}" -G "${curve}:null" >/dev/null 2>&1 \
			|| die "[${label}] createprimary (sign) failed"
	fi
	case "${curve}" in
	ecc_sm2 | ecc_sm2_p256)
		pairs=(
			"sha256 ${sign_g}"
			"sha256 ${curve}:sm2"
			"sha256 ecc_sm2:sm2"
		)
		;;
	ecc384)
		# 许多 TPM 的 ecc384 签名密钥仅支持 scheme-halg sha256，优先试 sha256 子密钥
		pairs=(
			"sha256 ${curve}:ecdsa-sha256"
			"sha256 ${curve}:ecdsa"
			"sha384 ${sign_g}"
			"sha384 ${curve}:ecdsa-sha384"
			"sha384 ${curve}:ecdsa"
		)
		;;
	ecc521)
		pairs=(
			"sha256 ${curve}:ecdsa-sha256"
			"sha512 ${curve}:ecdsa-sha512"
			"sha384 ${curve}:ecdsa-sha384"
			"sha384 ${sign_g}"
			"sha256 ${curve}:ecdsa"
		)
		;;
	*)
		pairs=(
			"sha256 ${sign_g}"
			"sha256 ${curve}:ecdsa-${gh}"
			"sha256 ${curve}:ecdsa"
		)
		;;
	esac
	scheme=""
	for line in "${pairs[@]}"; do
		na="${line%% *}"
		sg_try="${line#* }"
		rm -f ecc.pub ecc.priv
		if tpm2_create -C signpri.ctx -g "${na}" -G "${sg_try}" \
			-u ecc.pub -r ecc.priv \
			-a 'sign|fixedtpm|fixedparent|sensitivedataorigin|userwithauth' >/dev/null 2>&1 \
			&& [[ -s ecc.pub && -s ecc.priv ]]; then
			scheme="${sg_try}"
			log "    sign child: -g ${na} -G ${scheme}"
			break
		fi
	done
	[[ -n "${scheme}" ]] || die "[${label}] tpm2_create sign child failed"
	tpm2_load -C signpri.ctx -u ecc.pub -r ecc.priv -c ecc.ctx
	[[ -s ecc.ctx ]] || die "[${label}] tpm2_load failed"
	tpm2_readpublic -c ecc.ctx >/dev/null 2>&1 || die "[${label}] readpublic failed"
	printf '%s' 'Hello TPM ECC test' >msg.bin
	sign_hash=""
	case "${curve}" in
	ecc384) local -a _try_hash=(sha256 sha384) ;;
	ecc521) local -a _try_hash=(sha512 sha256 sha384) ;;
	*) local -a _try_hash=("${gh}" sha256) ;;
	esac
	for h in "${_try_hash[@]}"; do
		log "    [${label}] try sign/verify hash=${h}"
		if TPM2_SCENARIO_HASH_ALG="${h}" tpm2_sign_message ecc.ctx 2>/dev/null \
			&& tpm2_verifysignature -c ecc.ctx -g "${h}" -m msg.bin -s sig.bin >/dev/null 2>&1; then
			sign_hash="${h}"
			break
		fi
		log "    [${label}] sign/verify hash=${h} failed, try next"
	done
	[[ -n "${sign_hash}" ]] || die "[${label}] sign/verifysignature failed (hashes: ${_try_hash[*]})"
	tpm2_flushcontext -t 2>/dev/null || true
	tpm2_flush_context ecc.ctx 2>/dev/null || true
	log "    [${label}] sign/verify OK (sign hash ${sign_hash})"
	return 0
}

_sc14_try_ecdh_primary() {
	local gh=$1 ga=$2
	local errf
	errf="$(mktemp "${TMPDIR:-/tmp}/tpm2-sc14.XXXXXX")"
	if tpm2_createprimary -C o "${_OWNER[@]}" -c ecc.ctx -g "${gh}" -G "${ga}" 2>"${errf}" \
		&& tpm2_readpublic -c ecc.ctx >/dev/null 2>&1; then
		rm -f "${errf}"
		return 0
	fi
	if [[ "${TPM2_SCENARIO_VERBOSE_ECC:-}" == 1 ]]; then
		log "    ECDH createprimary -g ${gh} -G ${ga} failed:"
		sed 's/^/      /' "${errf}" || true
	fi
	rm -f "${errf}"
	return 1
}

_sc14_ecdh_keygen() {
	local gh=$1 curve=$2 label=$3
	local ga tried=false
	log "== [${label}] ECDH primary + ecdhkeygen =="
	if [[ -n "${TPM2_SCENARIO_ECC_PRIMARY_G:-}" ]]; then
		ga="${TPM2_SCENARIO_ECC_PRIMARY_G}"
		gh="${TPM2_SCENARIO_ECC_PRIMARY_HASH:-${gh}}"
		_sc14_try_ecdh_primary "${gh}" "${ga}" && tried=true
	else
		case "${curve}" in
		ecc384)
			for ga in ecc384:ecdh-sha384 ecc384:ecdh-sha256 ecc384:null ecc384:ecdh; do
				_sc14_try_ecdh_primary "${gh}" "${ga}" && { tried=true; break; }
			done
			;;
		ecc521)
			for ga in ecc521:ecdh-sha384 ecc521:ecdh-sha256 ecc521:null ecc521:ecdh; do
				_sc14_try_ecdh_primary "${gh}" "${ga}" && { tried=true; break; }
			done
			;;
		ecc_sm2 | ecc_sm2_p256)
			for ga in "${curve}:null" "${curve}" "${curve}:ecdh-sha256"; do
				_sc14_try_ecdh_primary "${gh}" "${ga}" && { tried=true; break; }
			done
			;;
		*)
			for ga in ecc256:ecdh-sha256 ecc256:ecdh ecc256:null ecc256 ecc256:ecdh-sha384; do
				_sc14_try_ecdh_primary "${gh}" "${ga}" && { tried=true; break; }
			done
			;;
		esac
	fi
	if [[ "${tried}" != true ]]; then
		log "SKIP [${label}] ECDH createprimary"
		return 1
	fi
	rm -f eph.pub eph.dat zpoint.bin
	if tpm2_ecdhkeygen --help 2>&1 | grep -q -- ' -t '; then
		tpm2_ecdhkeygen -u eph.pub -t eph.dat -c ecc.ctx \
			|| { log "SKIP [${label}] ecdhkeygen"; return 1; }
	elif tpm2_ecdhkeygen --help 2>&1 | grep -q -- ' -o '; then
		tpm2_ecdhkeygen -c ecc.ctx -o eph.pub >eph.dat \
			|| { log "SKIP [${label}] ecdhkeygen"; return 1; }
	else
		log "SKIP [${label}] tpm2_ecdhkeygen option style unsupported"
		return 1
	fi
	if [[ ! -s eph.pub || ! -s eph.dat ]]; then
		log "SKIP [${label}] ecdhkeygen produced no eph.pub/eph.dat"
		return 1
	fi
	log "    [${label}] ecdhkeygen OK"
	return 0
}

_sc14_ecdh_zgen() {
	local label=$1
	# bash: return 0 = 成功（if 为真），return 1 = 失败/SKIP
	if ! command -v tpm2_ecdhzgen >/dev/null 2>&1; then
		log "SKIP [${label}] ecdhzgen (not in PATH)"
		return 1
	fi
	log "== [${label}] ecdhzgen (ECDH Z) =="
	tpm2_ecdhzgen -u eph.pub -o zpoint.bin -c ecc.ctx >/dev/null 2>&1 \
		|| { log "SKIP [${label}] ecdhzgen"; return 1; }
	[[ -s zpoint.bin ]] || { log "SKIP [${label}] ecdhzgen empty zpoint.bin"; return 1; }
	log "    [${label}] ecdhzgen OK"
	return 0
}

_sc14_one_curve() {
	local label=$1 gh=$2 curve=$3 sign_g=$4
	local st_sign=st_ecdh=st_zgen="SKIP"
	log "======== scenario_14: ${label} (${curve}, hash ${gh}) ========"
	if ! _sc14_curve_in_cap "${curve}"; then
		log "== [${label}] ROUND SKIP (curve not in getcap) =="
		return 0
	fi
	_sc14_geteccparameters "${curve}" "${label}"
	if _sc14_sign_verify "${gh}" "${curve}" "${sign_g}" "${label}"; then
		st_sign="OK"
	else
		log "== [${label}] ROUND FAIL (sign/verify) =="
		return 1
	fi
	if _sc14_ecdh_keygen "${gh}" "${curve}" "${label}"; then
		st_ecdh="OK"
		if _sc14_ecdh_zgen "${label}"; then
			st_zgen="OK"
		else
			st_zgen="SKIP"
		fi
	fi
	log "== [${label}] ROUND PASS: sign=${st_sign} ecdh=${st_ecdh} ecdhzgen=${st_zgen} =="
	return 0
}

_sc14_parse_row() {
	local row=$1
	SC14_LABEL="${row%% *}"
	local rest="${row#* }"
	SC14_GH="${rest%% *}"
	rest="${rest#* }"
	SC14_CURVE="${rest%% *}"
	SC14_SIGN_G="${rest#* }"
}

_sc14_run_rounds() {
	local rows=("$@")
	local row pass=0 fail=0
	for row in "${rows[@]}"; do
		_sc14_parse_row "${row}"
		log "-- [${SC14_LABEL}] -g ${SC14_GH} curve ${SC14_CURVE}"
		if _sc14_one_curve "${SC14_LABEL}" "${SC14_GH}" "${SC14_CURVE}" "${SC14_SIGN_G}"; then
			pass=$((pass + 1))
		else
			fail=$((fail + 1))
		fi
	done
	log "=========================================="
	log "== scenario_14 FINAL: pass=${pass} fail=${fail} =="
	if [[ "${fail}" -eq 0 ]]; then
		log "== RESULT: PASS (all rounds completed) =="
	else
		log "== RESULT: FAIL (${fail} round(s) failed) =="
	fi
	log "=========================================="
	rm -f "${SC14_ECC_CAP_FILE}"
	[[ "${fail}" -eq 0 ]]
}

# ---------- main ----------
if ! _sc14_cap_probe; then
	log "SKIP: no ECC algorithms reported by TPM"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
fi

if [[ "${TPM2_SCENARIO_ECC_ALL_CURVES:-1}" == 1 && -z "${TPM2_SCENARIO_ECC_PRIMARY_G:-}" ]]; then
	log "== ECC full test (scenario_14): P256 / P384 =="
	_run=("${SC14_CURVES[@]}")
	if [[ "${TPM2_SCENARIO_ECC_INCLUDE_P521:-}" == 1 ]]; then
		log "    (optional) include P521 round"
		_run+=("${SC14_P521_ROUND}")
	fi
	if [[ "${TPM2_SCENARIO_ECC_INCLUDE_SM2:-}" == 1 ]]; then
		_run+=("SM2 sha256 $(_sc14_resolve_sm2_curve) ecc_sm2:sm2")
	fi
	_sc14_run_rounds "${_run[@]}"
	_sc14_rc=$?
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit "${_sc14_rc}"
fi

_curve_sel="${TPM2_SCENARIO_ECC_CURVE:-p256}"
case "${_curve_sel}" in
p384|P384) _row="P384 sha384 ecc384 ecc384:ecdsa" ;;
p521|P521) _row="${SC14_P521_ROUND}" ;;
sm2|SM2) _row="SM2 sha256 $(_sc14_resolve_sm2_curve) ecc_sm2:sm2" ;;
*) _row="P256 sha256 ecc256 ecc256:ecdsa" ;;
esac
_sc14_parse_row "${_row}"
_sc14_one_curve "${SC14_LABEL}" "${SC14_GH}" "${SC14_CURVE}" "${SC14_SIGN_G}" \
	|| die "scenario_14 single-curve failed"

rm -f "${SC14_ECC_CAP_FILE}"
log "== PASS scenario_14 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
