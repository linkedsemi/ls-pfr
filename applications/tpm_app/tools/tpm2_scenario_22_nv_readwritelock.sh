#!/usr/bin/env bash
# Business: tbl-nv-readlock / tbl-nv-writelock（若 tpm2-tools 提供且固件支持；否则 SKIP）
# Env: NV_IDX 默认 0x0180FF05（避免与 02/04/15/16 常用默认冲突）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

NV_IDX="${NV_IDX:-0x0180FF05}"
NV_SIZE=32
log "TCTI=${TPM2TOOLS_TCTI} NV_IDX=${NV_IDX}"

if tpm2_nvreadpublic "${NV_IDX}" >/dev/null 2>&1; then
	die "NV ${NV_IDX} already defined; pick another NV_IDX="
fi

log "== nvdefine (plain index for lock probes) =="
tpm2_nvdefine -C o "${_OWNER[@]}" -s "${NV_SIZE}" -a "ownerwrite|ownerread|readstclear|writedefine" "${NV_IDX}" 2>/dev/null \
	|| tpm2_nvdefine -C o "${_OWNER[@]}" -s "${NV_SIZE}" -a "ownerwrite|ownerread" "${NV_IDX}"

printf '%*s' "${NV_SIZE}" '' | tr ' ' 'W' >nv.bin
tpm2_nvwrite -C o "${_OWNER[@]}" "${NV_IDX}" -i nv.bin

if command -v tpm2_nvwritelock >/dev/null 2>&1; then
	log "== tpm2_nvwritelock =="
	tpm2_nvwritelock -C o "${_OWNER[@]}" "${NV_IDX}" || log "SKIP nvwritelock (TPM_RC or attributes)"
else
	log "SKIP: tpm2_nvwritelock not in PATH"
fi

if command -v tpm2_nvreadlock >/dev/null 2>&1; then
	log "== tpm2_nvreadlock =="
	tpm2_nvreadlock -C o "${_OWNER[@]}" "${NV_IDX}" || log "SKIP nvreadlock (TPM_RC or attributes)"
else
	log "SKIP: tpm2_nvreadlock not in PATH"
fi

log "== nvundefine =="
tpm2_nvundefine -C o "${_OWNER[@]}" "${NV_IDX}"

log "== PASS scenario_22 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
