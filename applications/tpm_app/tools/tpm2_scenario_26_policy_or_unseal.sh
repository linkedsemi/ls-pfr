#!/usr/bin/env bash
# scenario_26: PolicyOR(policypcr + policypassword), then unseal via password branch
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"

scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

if [[ -n "${TPM2_SCENARIO_FORCE_TCTI:-}" ]]; then
    export TPM2TOOLS_TCTI="${TPM2_SCENARIO_FORCE_TCTI}"
fi

log "TCTI=${TPM2TOOLS_TCTI}"
POLICY_HASH_ALG="${TPM2_SCENARIO_POLICY_HASH_ALG}"

_start_trial_session() {
    local ctx=$1
    tpm2_startauthsession -S "${ctx}" --trial 2>/dev/null \
        || tpm2_startauthsession -S "${ctx}" --policy-session
}

_start_trial_session_retry() {
    local ctx=$1
    local tries=${2:-3}
    local i
    for i in $(seq 1 "${tries}"); do
        rm -f "${ctx}"
        if _start_trial_session "${ctx}" 2>/dev/null; then
            return 0
        fi
        tpm2_flushcontext "${ctx}" 2>/dev/null || true
        log "retry start trial session ${ctx} (${i}/${tries})"
        sleep 1
    done
    return 1
}

_build_policypassword_digest_retry() {
    local tries=${1:-3}
    local i
    for i in $(seq 1 "${tries}"); do
        rm -f s2.ctx
        _start_trial_session s2.ctx || true
        if tpm2_policypassword -S s2.ctx 2>/dev/null \
            && tpm2_getpolicydigest -S s2.ctx -o policy.pass 2>/dev/null; then
            tpm2_flushcontext s2.ctx 2>/dev/null || true
            return 0
        fi
        tpm2_flushcontext s2.ctx 2>/dev/null || true
        log "retry policypassword digest (${i}/${tries})"
        sleep 1
    done
    return 1
}

_policyor_build() {
    local sctx=$1
    local out=$2
    local errf=".policyor.err.log"
    local -a LARG=()
    [[ -n "${out}" ]] && LARG=(-L "${out}")

    # This toolchain expects a single list argument with explicit algorithm
    # and digest file paths.
    tpm2_policyor -S "${sctx}" "${LARG[@]}" -l "${POLICY_HASH_ALG}:policy.pass,policy.pcr" 2>"${errf}" && return 0
    # Compatibility fallback for toolchains that only accept hardcoded sha256 list syntax.
    tpm2_policyor -S "${sctx}" "${LARG[@]}" -l "sha256:policy.pass,policy.pcr" 2>"${errf}" && return 0

    log "policyor last error:"
    [[ -s "${errf}" ]] && sed 's/^/  /' "${errf}" || log "  (no stderr)"
    return 1
}

_policy_session_password_or_unseal_retry() {
    local tries=${1:-3}
    local i
    for i in $(seq 1 "${tries}"); do
        rm -f ps.ctx
        if tpm2_startauthsession -S ps.ctx --policy-session 2>/dev/null \
            && tpm2_policypassword -S ps.ctx 2>/dev/null \
            && _policyor_build ps.ctx "" \
            && tpm2_unseal -c seal.ctx -p session:ps.ctx -o unseal.out 2>/dev/null; then
            tpm2_flushcontext ps.ctx 2>/dev/null || true
            return 0
        fi
        tpm2_flushcontext ps.ctx 2>/dev/null || true
        log "retry policy session unseal (${i}/${tries})"
        sleep 1
    done
    return 1
}

log "== pcrread for policy.pcr (${POLICY_HASH_ALG}:0) =="
tpm2_pcrread -o pcr0.bin "${POLICY_HASH_ALG}:0"

log "== trial: policypcr -> policy.pcr =="
_start_trial_session_retry s1.ctx 3 || die "unable to start trial session for policypcr (TCTI/session unstable)"
tpm2_policypcr -S s1.ctx -l "${POLICY_HASH_ALG}:0" -f pcr0.bin -L policy.pcr
tpm2_flushcontext s1.ctx

log "== trial: policypassword -> policy.pass =="
_build_policypassword_digest_retry 3 || die "unable to build policypassword digest (TCTI/session unstable)"

log "== trial: policyor -> policy.or =="
_start_trial_session_retry s3.ctx 3 || die "unable to start trial session for policyor (TCTI/session unstable)"
# For TPM2_PolicyOR, session policyDigest must match one branch first.
# Seed s3 with password branch before OR.
tpm2_policypassword -S s3.ctx
_policyor_build s3.ctx policy.or || die "policyor build failed (incompatible tpm2_policyor syntax)"
tpm2_flushcontext s3.ctx

log "== createprimary + sealed object (-L policy.or) =="
tpm2_createprimary -C o "${_OWNER[@]}" -c prim.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048
printf 'scen26-secret' > seal.input
# Older tpm2-tools reject "-G ... -i ..."; use file input mode only.
tpm2_create -C prim.ctx -L policy.or -u seal.pub -r seal.priv -i seal.input \
    || die "unable to create sealed object"
tpm2_load -C prim.ctx -u seal.pub -r seal.priv -c seal.ctx \
    || die "unable to load sealed object"

log "== policy session: password branch + policyor + unseal =="
_policy_session_password_or_unseal_retry 3 || die "policy session unseal failed (TCTI/session unstable)"

cmp -s unseal.out <(printf 'scen26-secret') || die "unseal content mismatch"
tpm2_flushcontext seal.ctx 2>/dev/null || true

log "== PASS scenario_26 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
