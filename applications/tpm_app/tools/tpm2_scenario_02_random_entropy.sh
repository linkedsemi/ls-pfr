#!/usr/bin/env bash
# Business: 熵与随机数（TwPM 推荐：get-random-8, get-random-32-fragmented 同类命令）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

log "TCTI=${TPM2TOOLS_TCTI}"
log "== getrandom 1 byte (hex) =="
tpm2_getrandom 1 --hex
echo

log "== getrandom 8 bytes =="
tpm2_getrandom 8 --hex
echo

log "== getrandom 32 bytes =="
tpm2_getrandom 32 --hex
echo

log "== getrandom 64 bytes (binary to /dev/null) =="
tpm2_getrandom 64 >/dev/null

log "== PASS scenario_02 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
