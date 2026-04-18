#!/usr/bin/env bash
# Business: 时钟读取；GetTime 常需背书策略（TwPM 可选：read-clock, tbl-gettime）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

log "== read-clock (推荐) =="
tpm2_readclock

log "== gettime (可选；本脚本不自动调用) =="
# Debian tpm2_gettime(1): 需要背书侧签名密钥等（-c、-P、-g、-s、-o 签名输出等），
# 误用 -o 会当成 --signature 触发 Usage。完整验证请单独按 man 搭建 endorsement 密钥链。
log "SKIP: tbl-gettime — 见 tpm2_gettime(1)；需要 endorsement 策略/密钥时再写专用脚本"

log "== PASS scenario_10 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
