#!/usr/bin/env bash
# Business: 常规 PCR 读（空选择 / 畸形包见 tpm2_scenario_20_raw_send_twpm_negative.sh）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

log "TCTI=${TPM2TOOLS_TCTI}"
log "== pcrread ${TPM2_SCENARIO_POLICY_HASH_ALG} banks 0-7 =="
tpm2_pcrread "${TPM2_SCENARIO_POLICY_HASH_ALG}:0,1,2,3,4,5,6,7"

log "== pcrread ${TPM2_SCENARIO_POLICY_HASH_ALG}:0 (single) =="
tpm2_pcrread "${TPM2_SCENARIO_POLICY_HASH_ALG}:0"

log "== PASS scenario_03 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
