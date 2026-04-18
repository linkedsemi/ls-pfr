#!/usr/bin/env bash
# Business: 上下文保存/加载/冲刷（TwPM 可选：tbl-contextsave, tbl-contextload, tbl-flushcontext）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

tpm2_createprimary -C o "${_OWNER[@]}" -c pri.ctx -g sha256 -G rsa2048
tpm2_create -C pri.ctx -G rsa2048:rsassa-sha256 \
	-u k.pub -r k.priv \
	-a 'sign|fixedtpm|fixedparent|sensitivedataorigin|userwithauth'
tpm2_load -C pri.ctx -u k.pub -r k.priv -c key.ctx

log "== contextsave / flush / contextload =="
# Debian tpm2-tools 5.x multicall omits ContextSave/ContextLoad wrappers (no tpm2_contextsave in PATH).
if command -v tpm2_contextsave >/dev/null 2>&1 && command -v tpm2_contextload >/dev/null 2>&1; then
	tpm2_contextsave -c key.ctx key.out
	tpm2_flush_context key.ctx
	tpm2_contextload -c key.out -o key.reload.ctx
else
	log "SKIP tpm2_contextsave/load — not in this tpm2-tools build; reload key via tpm2_load after flush"
	tpm2_flush_context key.ctx
	tpm2_load -C pri.ctx -u k.pub -r k.priv -c key.reload.ctx
fi

printf 'ctx-msg' >msg.bin
tpm2_sign -c key.reload.ctx -g sha256 -o sig.bin msg.bin

tpm2_flush_context key.reload.ctx

log "== PASS scenario_09 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
