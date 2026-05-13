#!/usr/bin/env bash
# Business: 命令审计 + AC 相关 CC 在审计表中的登记/清除 + variable 属性探针 +（可选）会话审计
#   对齐 tpm2-tools integration tests/commandaudit.sh、sessionaudit.sh 思路；**不**执行 tpm2_clear。
# Env:
#   TPM2_SCENARIO_SKIP_AUDIT_AC=1     跳过整脚本
#   TPM_ENDORSEMENT_AUTH              背书口令（会话审计段 createprimary -C e / getsessionauditdigest -P）
#   TPM2_SCENARIO_SKIP_SESSION_AUDIT  设为 1 跳过「审计会话 + getsessionauditdigest」段（仅跑 Owner 侧命令审计）
#   TPM2_SCENARIO_INCLUDE_AC_GETCAP_SEND=1  在具备 tpm2_send 时发送原始 TPM2_AC_GetCapability（正例探针；默认关闭以免无 AC 的主机 TPM 误报）
#   TPM2_SCENARIO_AC_HANDLE           AC 句柄，8 位十六进制无 0x（默认 90000001 = TPM_HT_AC<<24|1，与 Part 2 的 TPMI_RH_AC 编码一致）
#   TPM2_SCENARIO_AC_CAPABILITY       TPM_AT，8 hex（默认 00000000 = TPM_AT_ANY；ms-tpm AC_spt 模拟表含 TPM_AT_PV1=00000002）
#   TPM2_SCENARIO_AC_COUNT              UINT32，8 hex（默认 00000010）
#   TPM2_SCENARIO_STRICT_AC_RAW=1     与 INCLUDE 同用时：responseCode 非 0 则 die（否则仅 WARN）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init
scenario_endorse_init

if [[ "${TPM2_SCENARIO_SKIP_AUDIT_AC:-}" == 1 ]]; then
	log "SKIP: TPM2_SCENARIO_SKIP_AUDIT_AC=1"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
fi

# tpm2-tools 5.x: 多数字命令为 tpm2_setcommandauditstatus；部分安装为 tpm2 setcommandauditstatus
_scas() {
	if command -v tpm2_setcommandauditstatus >/dev/null 2>&1; then
		tpm2_setcommandauditstatus "$@"
	elif command -v tpm2 >/dev/null 2>&1 && tpm2 setcommandauditstatus --help >/dev/null 2>&1; then
		tpm2 setcommandauditstatus "$@"
	else
		return 127
	fi
}

_gcad() {
	if command -v tpm2_getcommandauditdigest >/dev/null 2>&1; then
		tpm2_getcommandauditdigest "$@"
	elif command -v tpm2 >/dev/null 2>&1 && tpm2 getcommandauditdigest --help >/dev/null 2>&1; then
		tpm2 getcommandauditdigest "$@"
	else
		return 127
	fi
}

_gsad() {
	if command -v tpm2_getsessionauditdigest >/dev/null 2>&1; then
		tpm2_getsessionauditdigest "$@"
	elif command -v tpm2 >/dev/null 2>&1 && tpm2 getsessionauditdigest --help >/dev/null 2>&1; then
		tpm2 getsessionauditdigest "$@"
	else
		return 127
	fi
}

_scas_retry() {
	local tries=${1:-3}
	shift || true
	tpm2_retry_transient "${tries}" "setcommandauditstatus" _scas "$@"
}

_gcad_retry() {
	local tries=${1:-3}
	shift || true
	tpm2_retry_transient "${tries}" "getcommandauditdigest" _gcad "$@"
}

_added_getrandom=0
_added_ac_get=0
_added_ac_send=0
_added_ac_pol=0

_cleanup_audit_lists() {
	set +e
	if [[ "${_added_getrandom}" -eq 1 ]]; then
		_scas -C o "${_OWNER[@]}" --clear-list TPM2_CC_GetRandom 2>/dev/null || true
	fi
	if [[ "${_added_ac_get}" -eq 1 ]]; then
		_scas -C o "${_OWNER[@]}" --clear-list TPM2_CC_AC_GetCapability 2>/dev/null || true
	fi
	if [[ "${_added_ac_send}" -eq 1 ]]; then
		_scas -C o "${_OWNER[@]}" --clear-list TPM2_CC_AC_Send 2>/dev/null || true
	fi
	if [[ "${_added_ac_pol}" -eq 1 ]]; then
		_scas -C o "${_OWNER[@]}" --clear-list TPM2_CC_Policy_AC_SendSelect 2>/dev/null || true
	fi
}

trap '_cleanup_audit_lists; rm -rf "${WORKDIR:-}"' EXIT

log "TCTI=${TPM2TOOLS_TCTI}"
SIG_SCHEME="rsa2048:rsassa-${TPM2_SCENARIO_HASH_ALG}:null"

if ! command -v tpm2_setcommandauditstatus >/dev/null 2>&1; then
	if ! command -v tpm2 >/dev/null 2>&1 || ! tpm2 setcommandauditstatus --help >/dev/null 2>&1; then
		log "SKIP: tpm2_setcommandauditstatus / tpm2 setcommandauditstatus not available"
		trap - EXIT
		rm -rf "${WORKDIR}"
		exit 0
	fi
fi

if ! command -v tpm2_getcommandauditdigest >/dev/null 2>&1; then
	if ! command -v tpm2 >/dev/null 2>&1 || ! tpm2 getcommandauditdigest --help >/dev/null 2>&1; then
		log "SKIP: tpm2_getcommandauditdigest not available"
		trap - EXIT
		rm -rf "${WORKDIR}"
		exit 0
	fi
fi

log "== tbl-commandcodeauditstatus / variable: audit-related caps (grep) =="
if tpm2_getcap properties-variable >/dev/null 2>&1; then
	( set +o pipefail
		tpm2_getcap properties-variable | grep -iE 'AUDIT|COMMAND' | head -20 || true
	)
else
	log "(SKIP: properties-variable)"
fi

log "== setcommandauditstatus -g ${TPM2_SCENARIO_HASH_ALG} (Owner) =="
_scas_retry 3 -C o "${_OWNER[@]}" -g "${TPM2_SCENARIO_HASH_ALG}" || die "setcommandauditstatus failed"

log "== Owner signing key for getcommandauditdigest =="
tpm2_createprimary -C o "${_OWNER[@]}" -c aprim.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048
rm -f sign.pub sign.priv
tpm2_create -C aprim.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G "${SIG_SCHEME}" -u sign.pub -r sign.priv \
	-a 'fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign' \
	|| die "tpm2_create signing child failed"
[[ -s sign.pub && -s sign.priv ]] || die "tpm2_create did not produce sign.pub/sign.priv"
tpm2_load -C aprim.ctx -u sign.pub -r sign.priv -c sign.ctx
[[ -s sign.ctx ]] || die "tpm2_load did not produce sign.ctx"

log "== tbl-getcommandauditdigest (baseline) =="
_gcad_retry 3 -g "${TPM2_SCENARIO_HASH_ALG}" -f plain -m ca0.msg -s ca0.sig -c sign.ctx || die "getcommandauditdigest baseline failed"
[[ -s ca0.msg ]] && [[ -s ca0.sig ]] || die "empty command audit attestation"

log "== add TPM2_CC_GetRandom to audit set, exercise, clear =="
_scas_retry 3 -C o "${_OWNER[@]}" TPM2_CC_GetRandom || die "add GetRandom to audit set"
_added_getrandom=1
tpm2_getrandom 8 --hex >/dev/null
_gcad_retry 3 -g "${TPM2_SCENARIO_HASH_ALG}" -f plain -m ca1.msg -s ca1.sig -c sign.ctx || die "getcommandauditdigest after GetRandom failed"
_scas_retry 3 -C o "${_OWNER[@]}" --clear-list TPM2_CC_GetRandom || true
_added_getrandom=0

log "== tbl-ac-* on audit list (setcommandauditstatus friendly CC) =="
if _scas_retry 3 -C o "${_OWNER[@]}" TPM2_CC_AC_GetCapability; then
	_added_ac_get=1
else
	log "WARN: could not add TPM2_CC_AC_GetCapability to audit list (SKIP AC-get branch)"
fi
if _scas_retry 3 -C o "${_OWNER[@]}" TPM2_CC_AC_Send; then
	_added_ac_send=1
else
	log "WARN: could not add TPM2_CC_AC_Send to audit list"
fi
if _scas_retry 3 -C o "${_OWNER[@]}" TPM2_CC_Policy_AC_SendSelect; then
	_added_ac_pol=1
else
	log "WARN: could not add TPM2_CC_Policy_AC_SendSelect to audit list"
fi
_gcad_retry 3 -g "${TPM2_SCENARIO_HASH_ALG}" -f plain -m ca_ac.msg -s ca_ac.sig -c sign.ctx || log "WARN: getcommandauditdigest after AC CC registration failed"

# Optional: full TPM2_AC_GetCapability command buffer (TPM_ST_NO_SESSIONS, CC=0x194).
_ac_hex8() {
	local v="${1,,}"
	v="${v#0x}"
	while [[ ${#v} -lt 8 ]]; do v="0${v}"; done
	if [[ ${#v} -ne 8 ]] || ! [[ "${v}" =~ ^[0-9a-f]{8}$ ]]; then
		return 1
	fi
	printf '%s' "${v}"
}
_tpm_rsp_rc() {
	local f=$1
	[[ -s "${f}" ]] || return 1
	local h
	h="$(xxd -p -s 6 -l 4 "${f}" 2>/dev/null)" || return 1
	[[ -n "${h}" ]] || return 1
	printf '%u' "$((16#${h}))"
}

if [[ "${TPM2_SCENARIO_INCLUDE_AC_GETCAP_SEND:-}" == 1 ]]; then
	if command -v tpm2_send >/dev/null 2>&1 && command -v xxd >/dev/null 2>&1; then
		log "== TPM2_AC_GetCapability raw (tpm2_send, defaults from ms-tpm / Part 2) =="
		_ach="$(_ac_hex8 "${TPM2_SCENARIO_AC_HANDLE:-90000001}")" || die "bad TPM2_SCENARIO_AC_HANDLE (need 8 hex digits)"
		_acc="$(_ac_hex8 "${TPM2_SCENARIO_AC_CAPABILITY:-00000000}")" || die "bad TPM2_SCENARIO_AC_CAPABILITY"
		_acn="$(_ac_hex8 "${TPM2_SCENARIO_AC_COUNT:-00000010}")" || die "bad TPM2_SCENARIO_AC_COUNT"
		# TPM2_CC_AC_GetCapability = 0x194; commandSize = 10 + 12 = 22 = 0x16
		printf '%s' "80010000001600000194${_ach}${_acc}${_acn}" | xxd -r -p >ac_getcap_cmd.bin
		log "    handle=0x${_ach} capability=0x${_acc} count=0x${_acn}"
		tpm2_send -o ac_getcap_rsp.bin <ac_getcap_cmd.bin 2>/dev/null || true
		if _rc="$(_tpm_rsp_rc ac_getcap_rsp.bin)"; then
			log "    responseCode=0x$(printf '%08x' "${_rc}") (decimal ${_rc})"
			if [[ "${_rc}" -eq 0 ]]; then
				log "    AC_GetCapability tpm2_send OK"
			else
				if [[ "${TPM2_SCENARIO_STRICT_AC_RAW:-}" == 1 ]]; then
					die "AC_GetCapability tpm2_send RC ${_rc} (strict)"
				fi
				log "WARN: AC_GetCapability tpm2_send non-zero RC (no AC / wrong handle?); export TPM2_SCENARIO_AC_HANDLE=... or unset INCLUDE"
			fi
		else
			if [[ "${TPM2_SCENARIO_STRICT_AC_RAW:-}" == 1 ]]; then
				die "AC_GetCapability tpm2_send: no/short response"
			fi
			log "WARN: AC_GetCapability tpm2_send: no/short response"
		fi
	else
		log "SKIP AC_GetCapability raw: need tpm2_send and xxd in PATH"
	fi
fi

log "== tbl-getsessionauditdigest (endorsement signing key + audit session) =="
if [[ "${TPM2_SCENARIO_SKIP_SESSION_AUDIT:-}" == 1 ]]; then
	log "SKIP session audit: TPM2_SCENARIO_SKIP_SESSION_AUDIT=1"
else
	_gsess_P=()
	[[ -n "${TPM_ENDORSEMENT_AUTH:-}" ]] && _gsess_P=(-P "${TPM_ENDORSEMENT_AUTH}")
	if tpm2_createprimary -C e "${_ENDORSE[@]}" -c eprim.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048 2>/dev/null; then
		rm -f es.pub es.priv
		tpm2_create -C eprim.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G "${SIG_SCHEME}" -u es.pub -r es.priv \
			-a 'fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign' 2>/dev/null \
			|| tpm2_create -C eprim.ctx -G rsa2048 -u es.pub -r es.priv
		[[ -s es.pub && -s es.priv ]] || {
			log "SKIP: endorsement child create produced no es.pub/es.priv"
			tpm2_flushcontext eprim.ctx 2>/dev/null || true
			log "SKIP session audit: endorsement signing child create failed"
			goto_session_done=1
		}
		if [[ "${goto_session_done:-0}" -eq 1 ]]; then
			:
		else
		tpm2_load -C eprim.ctx -u es.pub -r es.priv -c esign.ctx
		[[ -s esign.ctx ]] || {
			log "SKIP: endorsement child load produced no esign.ctx"
			tpm2_flushcontext eprim.ctx 2>/dev/null || true
			log "SKIP session audit: endorsement signing child load failed"
			goto_session_done=1
		}
		fi
		if [[ "${goto_session_done:-0}" -eq 1 ]]; then
			unset goto_session_done
		else
		tpm2_startauthsession -S aud.ctx --audit-session
		tpm2_getrandom 8 -S aud.ctx 2>/dev/null || tpm2_getrandom 1 -S aud.ctx
		_gsad -g "${TPM2_SCENARIO_HASH_ALG}" -f plain -m sa.msg -s sa.sig -c esign.ctx -S aud.ctx "${_gsess_P[@]}" \
			|| _gsad -m sa.msg -s sa.sig -c esign.ctx -S aud.ctx "${_gsess_P[@]}" \
			|| log "SKIP: getsessionauditdigest failed (endorsement / session)"
		[[ -s sa.msg ]] 2>/dev/null && [[ -s sa.sig ]] 2>/dev/null && log "    session audit attestation OK" || true
		tpm2_flushcontext aud.ctx 2>/dev/null || true
		tpm2_flushcontext esign.ctx 2>/dev/null || true
		tpm2_flushcontext eprim.ctx 2>/dev/null || true
		fi
	else
		log "SKIP session audit: createprimary -C e failed (set TPM_ENDORSEMENT_AUTH or TPM2_SCENARIO_SKIP_SESSION_AUDIT=1)"
	fi
fi

tpm2_flushcontext sign.ctx 2>/dev/null || true
tpm2_flushcontext aprim.ctx 2>/dev/null || true

_cleanup_audit_lists
trap - EXIT
rm -rf "${WORKDIR}"

log "== PASS scenario_27 =="
exit 0
