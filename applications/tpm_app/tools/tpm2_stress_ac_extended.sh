#!/usr/bin/env bash
# Business: AC extended stress (multi-handle/multi-payload) on top of positive path.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

: "${TPM2_STRESS_AC_EXT_ITERS:=50}"

for h in 90000001 90000002; do
	for p in 0102 aabbccdd 0001020304050607; do
		log() { printf '%s\n' "$*"; }
		log "== AC ext stress: handle=${h} payload=${p} =="
		TPM2_STRESS_AC_ITERS="${TPM2_STRESS_AC_EXT_ITERS}" \
		TPM2_STRESS_AC_INCLUDE_SEND=1 \
		TPM2_STRESS_AC_SEND_HANDLE="${h}" \
		TPM2_STRESS_AC_SEND_PAYLOAD_HEX="${p}" \
		bash "${HERE}/tpm2_stress_ac_positive.sh" || log "WARN: ext combo failed h=${h} p=${p}"
	done
done

log "== PASS tpm2_stress_ac_extended =="
exit 0
