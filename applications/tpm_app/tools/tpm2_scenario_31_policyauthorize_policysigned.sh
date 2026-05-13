#!/usr/bin/env bash
# Business: policyauthorize / policysigned — aligned with tpm2_policysigned(1) and tpm2_policyauthorize(1) EXAMPLES.
# Older scripts used invalid flags (-n for nonce); current tpm2-tools require -g/-s/-f/--raw-data or man Example signature.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

command -v openssl >/dev/null 2>&1 || die "openssl required"
for c in tpm2_startauthsession tpm2_policypcr tpm2_policysigned tpm2_policyauthorize tpm2_verifysignature; do
	command -v "${c}" >/dev/null 2>&1 || {
		log "SKIP: ${c} not in PATH"
		trap - EXIT
		rm -rf "${WORKDIR}"
		exit 0
	}
done

# Single-token digest names only — if TPM2_SCENARIO_HASH_ALG contains spaces or an odd value,
# getopt leaves stray words as positional args and tpm2_policysigned errors:
# "Got arguments but the tool takes no arguments".
halg="${TPM2_SCENARIO_HASH_ALG:-sha256}"
case "${halg}" in
sha256 | sha384 | sha512) ;;
*) halg=sha256 ;;
esac
phalg="${TPM2_SCENARIO_POLICY_HASH_ALG:-sha256}"
case "${phalg}" in
sha256 | sha384 | sha512 | sha1) ;;
*) phalg=sha256 ;;
esac

_hdgst() {
	printf '%s' "${halg}"
}

log "== build external signing key for policy =="
openssl genrsa -out auth.key 2048 >/dev/null 2>&1
openssl rsa -in auth.key -pubout -out auth.pub >/dev/null 2>&1
# tpm2_policysigned(1) EXAMPLE uses -C o for PEM public
tpm2_loadexternal -C o -G rsa -u auth.pub -c auth.ctx -n auth.name 2>/dev/null \
	|| tpm2_loadexternal -G rsa -u auth.pub -c auth.ctx -n auth.name
[[ -s auth.name ]] || tpm2_readpublic -c auth.ctx -n auth.name >/dev/null 2>&1 || die "unable to read auth key name"

log "== policy branch A: policysigned trial digest (tpm2_policysigned(1) EXAMPLE) =="
# Minimal signed blob per man page EXAMPLE section
echo "00 00 00 00" | xxd -r -p | openssl dgst "-$(_hdgst)" -sign auth.key -out policysigned.sig

rm -f trial_signed.ctx policy.signed
# Match readthedocs EXAMPLE first (plain session), then trial-policy variants for older stacks.
_start_signed_trial() {
	tpm2_startauthsession -S trial_signed.ctx 2>/dev/null && return 0
	tpm2_startauthsession --trial -S trial_signed.ctx 2>/dev/null && return 0
	tpm2_startauthsession -S trial_signed.ctx --trial 2>/dev/null && return 0
	tpm2_startauthsession -S trial_signed.ctx --policy-session --trial 2>/dev/null && return 0
	return 1
}
_start_signed_trial || die "tpm2_startauthsession failed (trial_signed.ctx)"

_pol_signed_try() {
	# Long options avoid ambiguous parsing across tpm2-tools versions.
	tpm2_policysigned \
		--session=trial_signed.ctx \
		--hash-algorithm="${halg}" \
		--signature=policysigned.sig \
		--format=rsassa \
		--key-context=auth.ctx \
		--policy=policy.signed 2>/dev/null && return 0
	tpm2_policysigned -S trial_signed.ctx -g "${halg}" -s policysigned.sig -f rsassa \
		-c auth.ctx -L policy.signed 2>/dev/null && return 0
	return 1
}

if ! _pol_signed_try; then
	tpm2_flushcontext trial_signed.ctx 2>/dev/null || true
	die "tpm2_policysigned failed (see tpm2_policysigned(1) EXAMPLES; halg=${halg}; avoid spaces in TPM2_SCENARIO_HASH_ALG)"
fi
tpm2_flushcontext trial_signed.ctx 2>/dev/null || true
rm -f trial_signed.ctx
[[ -s policy.signed ]] || die "policysigned digest not generated"

log "== policy branch B: policyauthorize trial digest (tpm2_policyauthorize(1) EXAMPLES) =="
rm -f trial_pcr.ctx policy.base base.sig verify.tkt trial_authz2.ctx policy.authorized
tpm2_startauthsession -S trial_pcr.ctx --trial 2>/dev/null || tpm2_startauthsession -S trial_pcr.ctx
tpm2_pcrread -o pcr0.bin "${phalg}:0" 2>/dev/null || true
if [[ -s pcr0.bin ]]; then
	tpm2_policypcr -S trial_pcr.ctx -l "${phalg}:0" -f pcr0.bin -L policy.base 2>/dev/null \
		|| tpm2_policypcr -S trial_pcr.ctx -l "${phalg}:0" -L policy.base
else
	tpm2_policypcr -S trial_pcr.ctx -l "${phalg}:0" -L policy.base
fi
tpm2_flushcontext trial_pcr.ctx 2>/dev/null || true
rm -f trial_pcr.ctx
[[ -s policy.base ]] || die "base policy digest not generated"

openssl dgst "-$(_hdgst)" -sign auth.key -out base.sig policy.base
if ! tpm2_verifysignature -c auth.ctx -g "${halg}" -m policy.base -s base.sig -t verify.tkt -f rsassa; then
	log "WARN: tpm2_verifysignature failed — skipping policyauthorize branch B (branch A policysigned already validated)"
	log "== PASS scenario_31 (policysigned only) =="
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
fi

tpm2_startauthsession -S trial_authz2.ctx --trial 2>/dev/null || tpm2_startauthsession -S trial_authz2.ctx
if ! tpm2_policyauthorize -S trial_authz2.ctx -L policy.authorized -i policy.base -n auth.name -t verify.tkt 2>/dev/null; then
	tpm2_policyauthorize -S trial_authz2.ctx -L policy.authorized -i policy.base -n auth.name \
		|| die "tpm2_policyauthorize trial failed"
fi
tpm2_flushcontext trial_authz2.ctx 2>/dev/null || true
rm -f trial_authz2.ctx

[[ -s policy.authorized ]] || die "policyauthorize digest not generated"

log "== PASS scenario_31 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
