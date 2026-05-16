#!/usr/bin/env bash
# Business: NV 普通索引定义/写/读/删（TwPM 推荐：nv-read-public-owner, tbl-nv-definespace/write/read/undefinespace）
# Env: NV_IDX default 0x0180FF02（避免与 tpm2_acceptance_pi.sh 默认冲突）。
#      若索引已存在（上次中断或其它脚本占用），脚本会先尝试 owner nvundefine 再定义；仍失败则报错并提示换 NV_IDX 或手工清理。
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

NV_IDX="${NV_IDX:-0x0180FF02}"
NV_SIZE=64

log "TCTI=${TPM2TOOLS_TCTI} NV_IDX=${NV_IDX}"
if tpm2_nvreadpublic "${NV_IDX}" >/dev/null 2>&1; then
	log "NOTE: NV ${NV_IDX} already defined; attempting owner nvundefine (rerun / leftover index)"
	tpm2_nvundefine -C o "${_OWNER[@]}" "${NV_IDX}" 2>/dev/null || true
fi
if tpm2_nvreadpublic "${NV_IDX}" >/dev/null 2>&1; then
	die "NV ${NV_IDX} still defined after nvundefine (check TPM_OWNER_AUTH, policy-only NV, or platform-reserved index). Use another index, e.g. NV_IDX=0x0180FF0A, or tpm2_nvundefine -C o -P \"...\" ${NV_IDX}"
fi

log "== nvreadpublic (probe; undefined index may error) =="
tpm2_nvreadpublic "${NV_IDX}" 2>/dev/null || log "(ok if undefined)"

log "== nvdefine / nvwrite / nvread / nvundefine =="
# Same transient TCTI failures (0xA000A / cascading 0x70007) as other scenarios — retry flushes + delay.
tpm2_retry_transient 5 "nvdefine" tpm2_nvdefine -C o "${_OWNER[@]}" -s "${NV_SIZE}" -a "ownerwrite|ownerread" "${NV_IDX}" ||
	die "nvdefine failed after retries (check TCTI / TPM busy)"
PAYLOAD="$(printf '%*s' "${NV_SIZE}" '' | tr ' ' 'B')"
printf '%s' "${PAYLOAD}" >nv_payload.bin
tpm2_retry_transient 5 "nvwrite" tpm2_nvwrite -C o "${_OWNER[@]}" "${NV_IDX}" -i nv_payload.bin ||
	die "nvwrite failed after retries"
tpm2_retry_transient 5 "nvread" tpm2_nvread -C o "${_OWNER[@]}" "${NV_IDX}" -s "${NV_SIZE}" -o nv_read.bin ||
	die "nvread failed after retries"
cmp -s nv_payload.bin nv_read.bin || die "NV mismatch"
tpm2_retry_transient 5 "nvundefine" tpm2_nvundefine -C o "${_OWNER[@]}" "${NV_IDX}" ||
	die "nvundefine failed after retries"

log "== PASS scenario_04 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
