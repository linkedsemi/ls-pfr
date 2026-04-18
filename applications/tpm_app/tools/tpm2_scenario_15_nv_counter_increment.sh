#!/usr/bin/env bash
# Business: NV 计数器（TwPM 可选：tbl-nv-increment + NV 定义）
# Env: NV_IDX 默认 0x0180FF03
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

NV_IDX="${NV_IDX:-0x0180FF03}"
if tpm2_nvreadpublic "${NV_IDX}" >/dev/null 2>&1; then
	die "NV ${NV_IDX} exists"
fi

log "== nvdefine counter index =="
tpm2_nvdefine -C o "${_OWNER[@]}" -s 8 -a "ownerwrite|ownerread|policywrite|policyread|nt=counter" "${NV_IDX}" \
	|| tpm2_nvdefine -C o "${_OWNER[@]}" -s 8 -a "ownerwrite|nt=counter" "${NV_IDX}"

log "== nvincrement =="
tpm2_nvincrement -C o "${_OWNER[@]}" "${NV_IDX}"

log "== nvundefine =="
tpm2_nvundefine -C o "${_OWNER[@]}" "${NV_IDX}"

log "== PASS scenario_15 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
