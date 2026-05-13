#!/usr/bin/env bash
# Business: NV extend（TwPM 可选：tbl-nv-extend）
# Env: NV_IDX 未设置时在本脚本专用候选区间自动选第一个未占用索引（避免 0x0180FF04 等残留与其它场景冲突）；
#      显式 NV_IDX=0x... 时仍要求该索引未定义。扩展大小需与定义一致（常见 sha256=32）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

# Reserved band for this scenario only (avoid 0x0180FF01–05 acceptance/04/15/22, 0x0180FF33 in 33).
_nv16_pick_free_idx() {
	local c
	for c in 0x0180FF06 0x0180FF07 0x0180FF08 0x0180FF09 0x0180FF0A 0x0180FF0B 0x0180FF0C 0x0180FF0D 0x0180FF0E 0x0180FF0F \
		0x0180FF10 0x0180FF11 0x0180FF12 0x0180FF13 0x0180FF14 0x0180FF15 0x0180FF16 0x0180FF17 0x0180FF18 0x0180FF19 \
		0x0180FF1A 0x0180FF1B 0x0180FF1C 0x0180FF1D 0x0180FF1E 0x0180FF1F; do
		if ! tpm2_nvreadpublic "${c}" >/dev/null 2>&1; then
			printf '%s' "${c}"
			return 0
		fi
	done
	return 1
}

if [[ -n "${NV_IDX:-}" ]]; then
	if tpm2_nvreadpublic "${NV_IDX}" >/dev/null 2>&1; then
		die "NV ${NV_IDX} already defined; pick another NV_IDX= or tpm2_nvundefine -C o ... ${NV_IDX}"
	fi
else
	NV_IDX="$(_nv16_pick_free_idx)" || die "scenario_16: no free NV index in 0x0180FF06–0x0180FF1F; nvundefine one or set NV_IDX="
	log "TCTI=${TPM2TOOLS_TCTI} NV_IDX=${NV_IDX} (auto-picked for nv-extend)"
fi

case "${TPM2_SCENARIO_HASH_ALG}" in
sha256) EXT_SIZE=32 ;;
sha384) EXT_SIZE=48 ;;
sha512) EXT_SIZE=64 ;;
*) EXT_SIZE=32 ;;
esac
ACTUAL_EXT_SIZE="${EXT_SIZE}"

_nvdefine_extend() {
	local sz="$1"
	tpm2_nvdefine -C o "${_OWNER[@]}" -s "${sz}" -a "ownerwrite|ownerread|nt=extend" "${NV_IDX}" \
		|| tpm2_nvdefine -C o "${_OWNER[@]}" -s "${sz}" -a "ownerwrite|nt=extend" "${NV_IDX}"
}

log "== nvdefine extend index (${EXT_SIZE} bytes, hash=${TPM2_SCENARIO_HASH_ALG}) =="
if ! _nvdefine_extend "${EXT_SIZE}"; then
	# Some TPM/toolchain combinations keep NV extend nameAlg at sha256 (size 32)
	# even when scenario hash traversal is running with sha384/sha512.
	if [[ "${EXT_SIZE}" -ne 32 ]]; then
		log "fallback: retry nvdefine extend with 32-byte digest size (sha256-compatible NV nameAlg)"
		ACTUAL_EXT_SIZE=32
		_nvdefine_extend "${ACTUAL_EXT_SIZE}" || die "unable to nvdefine extend index"
	else
		die "unable to nvdefine extend index"
	fi
fi

dd if=/dev/zero bs="${ACTUAL_EXT_SIZE}" count=1 status=none of=ext.bin
log "== nvextend =="
tpm2_nvextend -C o "${_OWNER[@]}" "${NV_IDX}" -i ext.bin

log "== nvundefine =="
tpm2_nvundefine -C o "${_OWNER[@]}" "${NV_IDX}"

log "== PASS scenario_16 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
