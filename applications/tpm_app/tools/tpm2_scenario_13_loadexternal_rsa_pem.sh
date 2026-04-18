#!/usr/bin/env bash
# Business: 外部 PEM RSA 导入（TwPM 可选：tbl-loadexternal）
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

command -v openssl >/dev/null 2>&1 || die "openssl required"
openssl genrsa -out ext.pem 2048 >/dev/null 2>&1

log "== loadexternal rsa2048 from PEM =="
# Owner hierarchy (-C o) is wrong for typical PEM private import; TPM returns 0x3C5.
# Null hierarchy (-C n) matches tpm2_loadexternal default and avoids hierarchy auth.
tpm2_loadexternal -C n -G rsa2048 -r ext.pem -c ext.ctx
tpm2_readpublic -c ext.ctx -o ext.pub.pem -f pem
[[ -s ext.pub.pem ]] || die "readpublic empty"

tpm2_flush_context ext.ctx

log "== PASS scenario_13 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
