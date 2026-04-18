#!/usr/bin/env bash
# Business: TPM 状态机 shutdown/startup（TwPM 可选：shutdown-clear, startup-clear-cold 等）
# 默认 **不执行**（会改变 TPM 状态）。仅当 TPM2_SCENARIO_ALLOW_SHUTDOWN=1 时执行。
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

if [[ "${TPM2_SCENARIO_ALLOW_SHUTDOWN:-0}" != "1" ]]; then
	log "SKIP: set TPM2_SCENARIO_ALLOW_SHUTDOWN=1 to run tpm2_shutdown + tpm2_startup (DANGEROUS for production TPM)"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
fi

log "DANGER: shutdown clear + startup clear"
tpm2_shutdown -c
sleep 1
tpm2_startup -c

log "== PASS scenario_17 (state changed) =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
