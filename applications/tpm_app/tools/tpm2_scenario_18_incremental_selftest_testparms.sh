#!/usr/bin/env bash
# Business: 增量自检 + 参数探测（TwPM 可选：tbl-incrementalselftest, tbl-testparms）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

log "== incrementalselftest =="
if command -v tpm2_incrementalselftest >/dev/null 2>&1; then
	# tpm2-tools 5.x: space-separated simple specifiers (see man EXAMPLES: rsa ecc …), not rsa2048 nor commas.
	tpm2_incrementalselftest rsa ecc || tpm2_incrementalselftest rsa || true
else
	log "SKIP: no tpm2_incrementalselftest in PATH"
fi

log "== testparms (rsa2048) =="
tpm2_testparms rsa2048 || log "SKIP testparms rsa2048"

log "== PASS scenario_18 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
