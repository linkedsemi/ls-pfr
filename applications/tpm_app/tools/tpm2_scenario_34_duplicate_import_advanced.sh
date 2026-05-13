#!/usr/bin/env bash
# Business: duplicate/import advanced combinations (child nameAlg / primary hash variants).
# Aligns with tpm2_scenario_28: migratable child needs dup.policy + policy session on tpm2_duplicate.
# Policy digest byte length MUST match object nameAlg (sha256→32B, sha384→48B, sha512→64B): trial/policy
# sessions must use tpm2_startauthsession -g "${halg}" or Create fails with 0x2D5 (wrong structure size).
# Previous revision called tpm2_import with -i/-r reversed (must be -i duplicate-private, -r imported-private).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

for c in tpm2_duplicate tpm2_import tpm2_policycommandcode tpm2_startauthsession; do
	command -v "${c}" >/dev/null 2>&1 || die "${c} required (scenario_34 matches scenario_28 policy duplicate chain)"
done

# Unique rounds: default scenario hash + common digests (avoid duplicate sha256 lines).
halgs=()
_add_halg() {
	local h=$1
	case "${h}" in
	sha256 | sha384 | sha512) ;;
	*) return 0 ;;
	esac
	local x
	for x in "${halgs[@]}"; do
		[[ "${x}" == "${h}" ]] && return 0
	done
	halgs+=("${h}")
}
# Override rounds: space-separated list, e.g. TPM2_SCENARIO_DUP34_HALGS="sha256" for Profile-only TPMs.
if [[ -n "${TPM2_SCENARIO_DUP34_HALGS:-}" ]]; then
	read -r -a halgs <<<"${TPM2_SCENARIO_DUP34_HALGS}"
else
	_add_halg "${TPM2_SCENARIO_HASH_ALG:-sha256}"
	_add_halg sha256
	_add_halg sha384
	_add_halg sha512
fi
[[ "${#halgs[@]}" -gt 0 ]] || die "TPM2_SCENARIO_DUP34_HALGS produced empty halg list"

_sc34_err_hint() {
	local tag=$1
	[[ -s .sc34.err.log ]] || return 0
	if grep -q '^=== try:' .sc34.err.log 2>/dev/null; then
		log "  attempt log (${tag}, tail):"
		tail -n 56 .sc34.err.log | sed 's/^/    /' || true
		return 0
	fi
	if grep -qiE 'ERROR|error:|TPM2_RC|Received TPM Error|0x[0-9a-f]{3,8}' .sc34.err.log 2>/dev/null; then
		log "  stderr excerpt (${tag}):"
		grep -iE 'ERROR|error:|TPM2_RC|Received TPM Error|unsupported|attributes|0x[0-9a-f]{3,8}' .sc34.err.log 2>/dev/null | tail -n 8 | sed 's/^/    /' || true
	else
		log "  stderr tail (${tag}):"
		tail -n 16 .sc34.err.log | sed 's/^/    /' || true
	fi
}

# Log stdout+stderr per attempt (some tpm2-tools print failures on stdout only).
_sc34_run_logged() {
	local errf=$1 ec
	shift
	printf '%s\n' "=== try: $* ===" >>"${errf}"
	if "$@" >>"${errf}" 2>&1; then
		printf '%s\n' "--- exit=0 ---" >>"${errf}"
		return 0
	fi
	ec=$?
	printf '%s\n' "--- exit=${ec} ---" >>"${errf}"
	return "${ec}"
}

# tpm2_retry_transient redirects stderr to /dev/null — policy trial failures were invisible in .sc34.err.log.
#
# Upstream tpm2_startauthsession (5.x/master): default session type is TPM2_SE_TRIAL unless --policy-session is set.
# There is NO --trial flag — passing it may print "unrecognized option" yet still exit 0 without creating -S file.
_start_policy_trial_session() {
	local halg=$1 errf=$2
	rm -f sess.trial
	_sc34_run_logged "${errf}" tpm2_startauthsession -S sess.trial -g "${halg}" && [[ -f sess.trial ]] && return 0
	rm -f sess.trial
	_sc34_run_logged "${errf}" tpm2_startauthsession -g "${halg}" -S sess.trial && [[ -f sess.trial ]] && return 0
	rm -f sess.trial
	_sc34_run_logged "${errf}" tpm2_startauthsession -S sess.trial --hash-algorithm="${halg}" && [[ -f sess.trial ]] && return 0
	rm -f sess.trial
	# Do not pass --trial: upstream tpm2-tools 5.x has no --trial (default session is already TRIAL unless --policy-session).
	printf '%s\n' "ERROR: tpm2_startauthsession trial policy session (digest hash=${halg}) failed — see === try: === above (expect -S path file to exist)" >>"${errf}"
	return 1
}

_start_policy_dup_session() {
	local halg=$1 errf=$2
	rm -f sess.dup
	_sc34_run_logged "${errf}" tpm2_startauthsession -S sess.dup --policy-session -g "${halg}" && [[ -f sess.dup ]] && return 0
	rm -f sess.dup
	_sc34_run_logged "${errf}" tpm2_startauthsession --policy-session -S sess.dup -g "${halg}" && [[ -f sess.dup ]] && return 0
	rm -f sess.dup
	_sc34_run_logged "${errf}" tpm2_startauthsession -S sess.dup -g "${halg}" --policy-session && [[ -f sess.dup ]] && return 0
	rm -f sess.dup
	_sc34_run_logged "${errf}" tpm2_startauthsession -g "${halg}" -S sess.dup --policy-session && [[ -f sess.dup ]] && return 0
	rm -f sess.dup
	_sc34_run_logged "${errf}" tpm2_startauthsession -S sess.dup --policy-session --hash-algorithm="${halg}" && [[ -f sess.dup ]] && return 0
	rm -f sess.dup
	_sc34_run_logged "${errf}" tpm2_startauthsession --policy-session -S sess.dup --hash-algorithm="${halg}" && [[ -f sess.dup ]] && return 0
	printf '%s\n' "ERROR: tpm2_startauthsession --policy-session (hash=${halg}) failed — see === try: === above" >>"${errf}"
	return 1
}

_build_dup_policy_trial() {
	local halg=${1:-sha256}
	local errf=${2:-/dev/null}
	rm -f dup.policy sess.trial
	_start_policy_trial_session "${halg}" "${errf}" || return 1
	if ! tpm2_policycommandcode -S sess.trial -L dup.policy TPM2_CC_Duplicate 2>>"${errf}" \
		&& ! tpm2_policycommandcode -S sess.trial -L dup.policy 0x14b 2>>"${errf}"; then
		printf '%s\n' "ERROR: tpm2_policycommandcode (trial) failed" >>"${errf}"
		tpm2_flushcontext sess.trial 2>>"${errf}" || true
		rm -f sess.trial
		return 1
	fi
	tpm2_flushcontext sess.trial 2>>"${errf}" || true
	rm -f sess.trial
	[[ -s dup.policy ]] || return 1
	return 0
}

_prep_dup_policy_session() {
	local halg=${1:-sha256}
	local errf=${2:-/dev/null}
	rm -f sess.dup
	_start_policy_dup_session "${halg}" "${errf}" || return 1
	if ! tpm2_policycommandcode -S sess.dup -L dup.policy TPM2_CC_Duplicate 2>>"${errf}" \
		&& ! tpm2_policycommandcode -S sess.dup -L dup.policy 0x14b 2>>"${errf}"; then
		printf '%s\n' "ERROR: tpm2_policycommandcode (dup session) failed" >>"${errf}"
		tpm2_flushcontext sess.dup 2>>"${errf}" || true
		rm -f sess.dup
		return 1
	fi
	return 0
}

_round_dup_import() {
	local halg=$1
	local errf=.sc34.err.log
	: >"${errf}"

	rm -f pold.ctx pnew.ctx ob.ctx ob.pub ob.priv db.priv db.seed db.pub ib.priv ib.ctx sess.dup dup.policy

	local att
	for att in 1 2 3; do
		if _build_dup_policy_trial "${halg}" "${errf}"; then
			break
		fi
		tpm2_flushcontext sess.trial 2>/dev/null || true
		tpm2_flushcontext -s 2>/dev/null || true
		if [[ "${att}" -lt 3 ]]; then
			log "retry sc34 dup.policy trial (${halg}) (${att}/3)"
			sleep 1
		fi
	done
	[[ -s dup.policy ]] || return 1

	TPM2_SCENARIO_OOM_RETRY=0 tpm2_createprimary -C o "${_OWNER[@]}" -c pold.ctx -g "${halg}" -G rsa2048 >/dev/null 2>>"${errf}" || return 1
	TPM2_SCENARIO_OOM_RETRY=0 tpm2_createprimary -C o "${_OWNER[@]}" -c pnew.ctx -g sha256 -G rsa2048 >/dev/null 2>>"${errf}" || return 1

	TPM2_SCENARIO_OOM_RETRY=0 tpm2_create -C pold.ctx -g "${halg}" -G rsa2048 \
		-L dup.policy \
		-a "sensitivedataorigin|userwithauth|sign|decrypt" \
		-u ob.pub -r ob.priv >/dev/null 2>>"${errf}" || return 1
	[[ -s ob.pub && -s ob.priv ]] || return 1
	TPM2_SCENARIO_OOM_RETRY=0 tpm2_load -C pold.ctx -u ob.pub -r ob.priv -c ob.ctx >/dev/null 2>>"${errf}" || return 1

	local prep_ok=0
	for att in 1 2 3; do
		if _prep_dup_policy_session "${halg}" "${errf}"; then
			prep_ok=1
			break
		fi
		tpm2_flushcontext sess.dup 2>/dev/null || true
		tpm2_flushcontext -s 2>/dev/null || true
		if [[ "${att}" -lt 3 ]]; then
			log "retry sc34 policy session duplicate (${halg}) (${att}/3)"
			sleep 1
		fi
	done
	[[ "${prep_ok}" -eq 1 ]] || return 1

	if ! tpm2_duplicate -C pnew.ctx -c ob.ctx -G null -p "session:sess.dup" -r db.priv -s db.seed -u db.pub 2>>"${errf}"; then
		if ! tpm2_duplicate -C pnew.ctx -c ob.ctx -G null -p "session:sess.dup" -r db.priv -s db.seed 2>>"${errf}"; then
			tpm2_flushcontext sess.dup 2>/dev/null || true
			return 1
		fi
		[[ -s db.pub ]] || cp -f ob.pub db.pub
	fi
	tpm2_flushcontext sess.dup 2>/dev/null || true
	rm -f sess.dup

	[[ -s db.priv && -s db.seed ]] || return 1
	[[ -s db.pub ]] || cp -f ob.pub db.pub

	if tpm2_import -C pnew.ctx -i db.priv -s db.seed -u db.pub -r ib.priv -L dup.policy 2>>"${errf}"; then
		:
	elif tpm2_import -C pnew.ctx -i db.priv -s db.seed -u db.pub -r ib.priv 2>>"${errf}"; then
		:
	elif tpm2_import -C pnew.ctx -i db.priv -s db.seed -u db.pub -o ib.priv -L dup.policy 2>>"${errf}"; then
		:
	elif tpm2_import -C pnew.ctx -i db.priv -s db.seed -u db.pub -o ib.priv 2>>"${errf}"; then
		:
	else
		return 1
	fi
	[[ -s ib.priv ]] || return 1

	TPM2_SCENARIO_OOM_RETRY=0 tpm2_load -C pnew.ctx -u db.pub -r ib.priv -c ib.ctx >/dev/null 2>>"${errf}" || return 1
	[[ -s ib.ctx ]] || return 1
	return 0
}

pass=0
fail=0
for halg in "${halgs[@]}"; do
	log "== advanced migration round hash=${halg} =="
	set +e
	_round_dup_import "${halg}"
	rc=$?
	set -e
	if [[ "${rc}" -eq 0 ]]; then
		pass=$((pass + 1))
	else
		fail=$((fail + 1))
		log "WARN: round hash=${halg} failed (see excerpt below; full log: ${WORKDIR}/.sc34.err.log with TPM2_SCENARIO_VERBOSE_SC34=1)"
		_sc34_err_hint "${halg}"
		if [[ "${halg}" != sha256 ]] && grep -q 'no variant succeeded' .sc34.err.log 2>/dev/null; then
			log "  NOTE: StartAuthSession trial/policy digest ${halg} not accepted — common on TwPM / firmware that only implements SHA256 policy sessions. Cannot combine SHA384 nameAlg child with matching-length authPolicy on this stack. Use TPM2_SCENARIO_DUP34_HALGS=sha256."
		fi
		if [[ "${TPM2_SCENARIO_VERBOSE_SC34:-0}" == 1 ]] && [[ -s .sc34.err.log ]]; then
			log "  full tail:"
			tail -n 40 .sc34.err.log | sed 's/^/    /' || true
		fi
	fi
	rm -f .sc34.err.log pold.ctx pnew.ctx ob.ctx ob.pub ob.priv db.priv db.seed db.pub ib.priv ib.ctx sess.dup dup.policy sess.trial >/dev/null 2>&1 || true
done

log "summary: pass=${pass} fail=${fail} (fail = hash rounds that errored; script PASS only needs pass≥1 — sha384/sha512 often fail on firmware limited to sha256 nameAlg)"
[[ "${pass}" -gt 0 ]] || die "advanced duplicate/import: no successful round"

log "== PASS scenario_34 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
