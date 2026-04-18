#!/usr/bin/env bash
# Business: 健康检查 + 能力枚举（TwPM 推荐/可选：get-test-result, selftest-yes/no,
#   get-capability-manufacturer/algs/fw-ver, read-clock, stir-random）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# shellcheck source=tpm2_scenario_common.inc.sh
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

log "TCTI=${TPM2TOOLS_TCTI}"
log "== get-test-result (get-test-result) =="
tpm2_gettestresult

log "== selftest (selftest-yes / selftest-no 同类) =="
tpm2_selftest

log "== getcap properties-fixed (get-capability-* 同类) =="
# pipefail + head closes the pipe early → SIGPIPE (exit 141) from tpm2_getcap.
( set +o pipefail
	tpm2_getcap properties-fixed | head -40
)

log "== getcap algorithms =="
( set +o pipefail
	tpm2_getcap algorithms | head -40
)

log "== getcap properties-variable (fw / counters 等，TwPM get-capability-fw-ver 同类) =="
if tpm2_getcap properties-variable >/dev/null 2>&1; then
	( set +o pipefail
		tpm2_getcap properties-variable | head -30
	)
else
	log "(SKIP: tpm2_getcap properties-variable not supported)"
fi

log "== read-clock =="
tpm2_readclock

log "== stir-random 4 bytes (TwPM stir-random-4bytes) =="
printf '\x11\x22\x33\x44' | tpm2_stirrandom

log "== stir-random (16 bytes additional entropy) =="
# tpm2-tools 5.x: no -i; read up to 128 bytes from stdin when no file argument (see tpm2_stirrandom(1)).
dd if=/dev/urandom bs=16 count=1 status=none | tpm2_stirrandom

log "== PASS scenario_01 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
