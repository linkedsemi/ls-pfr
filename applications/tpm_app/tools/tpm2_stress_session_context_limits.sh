#!/usr/bin/env bash
# Business: session/context boundary stress.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

# 与 tpm2_scenario_09 相同：不少发行版 tpm2-tools 5.x 精简包不带独立 tpm2_contextsave/load 命令。
: "${TPM2_STRESS_CTX_REQUIRE_SAVELOAD:=0}"
_CTX_SAVELOAD=0
if command -v tpm2_contextsave >/dev/null 2>&1 && command -v tpm2_contextload >/dev/null 2>&1; then
	_CTX_SAVELOAD=1
elif [[ "${TPM2_STRESS_CTX_REQUIRE_SAVELOAD}" == 1 ]]; then
	die "tpm2_contextsave / tpm2_contextload not in PATH (精简 tpm2-tools 常见)。装带 ContextSave/Load 的 tpm2-tools，或取消 TPM2_STRESS_CTX_REQUIRE_SAVELOAD=1 以运行降级压测（仅 startauthsession + flush）。"
else
	log "WARN: 无 tpm2_contextsave/tpm2_contextload — 降级为「建会话 + flush」循环，不测 save/load；要硬依赖 save/load 请设 TPM2_STRESS_CTX_REQUIRE_SAVELOAD=1。"
fi

: "${TPM2_STRESS_CTX_ITERS:=80}"
# policy | trial | auto — auto 先试 trial（与 tpm2-tools 默认会话类型一致，ContextSave 兼容性更好），再试 policy。
: "${TPM2_STRESS_CTX_SESSION_KIND:=auto}"

# tpm2_scenario_09 风格（对象）：save → flush → load。会话在 TPM2 规范里 ContextSave 成功后句柄已失效，
# 中间再 flush 会话 ctx 常导致整条 && 失败；因此先试「save → load」，再试带 flush 的变体。
_sess_flush() {
	local ctx=$1
	if tpm2_flushcontext -c "${ctx}" >/dev/null 2>&1; then
		return 0
	fi
	if tpm2_flushcontext "${ctx}" >/dev/null 2>&1; then
		return 0
	fi
	return 1
}

_start_stress_session() {
	local sc=$1 kind=${TPM2_STRESS_CTX_SESSION_KIND}
	local g="${TPM2_SCENARIO_POLICY_HASH_ALG}"
	_try_policy() {
		tpm2_startauthsession -S "${sc}" -g "${g}" --policy >/dev/null 2>&1 \
			|| tpm2_startauthsession -S "${sc}" --policy >/dev/null 2>&1 \
			|| tpm2_startauthsession -S "${sc}" -g "${g}" --policy-session >/dev/null 2>&1 \
			|| tpm2_startauthsession -S "${sc}" --policy-session >/dev/null 2>&1
	}
	_try_trial() {
		tpm2_startauthsession -S "${sc}" -g "${g}" --trial >/dev/null 2>&1 \
			|| tpm2_startauthsession -S "${sc}" --trial >/dev/null 2>&1 \
			|| tpm2_startauthsession -S "${sc}" -g "${g}" >/dev/null 2>&1 \
			|| tpm2_startauthsession -S "${sc}" >/dev/null 2>&1
	}
	case "${kind}" in
	policy) _try_policy ;;
	trial) _try_trial ;;
	auto) _try_trial || _try_policy ;;
	*) die "TPM2_STRESS_CTX_SESSION_KIND must be policy|trial|auto (got ${kind})" ;;
	esac
}

# 返回 0 若任一变体成功：先试 save→load（无中间 flush），再试 scenario_09 式 save→flush→load。
_sess_save_flush_load() {
	local sc=$1 sv=$2
	_try() {
		local flush_mid=$1
		if [[ "${flush_mid}" == 1 ]]; then
			tpm2_contextsave -c "${sc}" "${sv}" >/dev/null 2>&1 \
				&& _sess_flush "${sc}" \
				&& tpm2_contextload -c "${sv}" -o "${sc}" >/dev/null 2>&1 && return 0
			tpm2_contextsave -c "${sc}" -o "${sv}" >/dev/null 2>&1 \
				&& _sess_flush "${sc}" \
				&& tpm2_contextload -c "${sv}" -o "${sc}" >/dev/null 2>&1 && return 0
			tpm2_contextsave -c "${sc}" -o "${sv}" >/dev/null 2>&1 \
				&& _sess_flush "${sc}" \
				&& tpm2_contextload -i "${sv}" -c "${sc}" >/dev/null 2>&1 && return 0
		else
			tpm2_contextsave -c "${sc}" "${sv}" >/dev/null 2>&1 \
				&& tpm2_contextload -c "${sv}" -o "${sc}" >/dev/null 2>&1 && return 0
			tpm2_contextsave -c "${sc}" -o "${sv}" >/dev/null 2>&1 \
				&& tpm2_contextload -c "${sv}" -o "${sc}" >/dev/null 2>&1 && return 0
			tpm2_contextsave -c "${sc}" -o "${sv}" >/dev/null 2>&1 \
				&& tpm2_contextload -i "${sv}" -c "${sc}" >/dev/null 2>&1 && return 0
		fi
		return 1
	}
	_try 0 || _try 1
}

log "== create baseline primary =="
tpm2_createprimary -C o "${_OWNER[@]}" -c p.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048

ok=0
fail=0
for i in $(seq 1 "${TPM2_STRESS_CTX_ITERS}"); do
	if _start_stress_session "s${i}.ctx"; then
		if [[ "${_CTX_SAVELOAD}" == 1 ]]; then
			if _sess_save_flush_load "s${i}.ctx" "s${i}.sav"; then
				ok=$((ok + 1))
			else
				fail=$((fail + 1))
			fi
		else
			if _sess_flush "s${i}.ctx"; then
				ok=$((ok + 1))
			else
				fail=$((fail + 1))
			fi
		fi
		_sess_flush "s${i}.ctx" >/dev/null 2>&1 || true
	else
		fail=$((fail + 1))
		tpm2_flushcontext -s >/dev/null 2>&1 || true
		tpm2_flushcontext -t >/dev/null 2>&1 || true
	fi
done

_ctx_sl=no
[[ "${_CTX_SAVELOAD}" == 1 ]] && _ctx_sl=yes
log "session/context stress: ok=${ok} fail=${fail} save_load=${_ctx_sl}"
[[ "${ok}" -gt 0 ]] || die "session/context stress: no successful iteration"

if [[ "${_CTX_SAVELOAD}" == 1 ]]; then
	log "== PASS tpm2_stress_session_context_limits =="
else
	log "== PASS tpm2_stress_session_context_limits (degraded: start+flush only; install tpm2_contextsave/load for full test) =="
fi
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
