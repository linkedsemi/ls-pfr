#!/usr/bin/env bash
# Business: NV extend（TwPM 可选：tbl-nv-extend）
# Env: NV_IDX 默认 0x0180FF04；扩展大小需与定义一致（常见 sha256=32）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

NV_IDX="${NV_IDX:-0x0180FF04}"
EXT_SIZE=32
if tpm2_nvreadpublic "${NV_IDX}" >/dev/null 2>&1; then
	die "NV ${NV_IDX} exists"
fi

log "== nvdefine extend index (${EXT_SIZE} bytes) =="
tpm2_nvdefine -C o "${_OWNER[@]}" -s "${EXT_SIZE}" -a "ownerwrite|ownerread|nt=extend" "${NV_IDX}" \
	|| tpm2_nvdefine -C o "${_OWNER[@]}" -s "${EXT_SIZE}" -a "ownerwrite|nt=extend" "${NV_IDX}"

dd if=/dev/zero bs="${EXT_SIZE}" count=1 status=none of=ext.bin
log "== nvextend =="
tpm2_nvextend -C o "${_OWNER[@]}" "${NV_IDX}" -i ext.bin

log "== nvundefine =="
tpm2_nvundefine -C o "${_OWNER[@]}" "${NV_IDX}"

log "== PASS scenario_16 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
