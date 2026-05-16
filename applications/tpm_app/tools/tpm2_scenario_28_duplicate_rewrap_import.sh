#!/usr/bin/env bash
# Business: duplicate/rewrap/import — aligned with tpm2_duplicate(1) Example-1/2:
#   migratable child needs PolicyCommandCode(TPM2_CC_Duplicate) and duplicate must use
#   -p session:... after PolicyCommandCode on a policy session.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"

_scenario_28_exit_trap() {
	local pf="${WORKDIR:-}/.scenario28_persistent_handle"
	if [[ -n "${WORKDIR:-}" && -f "${pf}" ]]; then
		local ph
		ph="$(tr -d '\n\r ' <"${pf}")"
		[[ -n "${ph}" ]] && tpm2_evict_remove_persistent "${ph}" 2>/dev/null || true
		rm -f "${pf}"
	fi
	rm -rf "${WORKDIR:-}"
}

scenario_begin
SCENARIO28_OLD_PARENT_REF=oldparent.ctx
trap '_scenario_28_exit_trap' EXIT
pick_tcti
if [[ -n "${TPM2_SCENARIO_FORCE_TCTI:-}" ]]; then
	export TPM2TOOLS_TCTI="${TPM2_SCENARIO_FORCE_TCTI}"
fi
require_tpm2_tools
scenario_owner_init

for c in tpm2_duplicate tpm2_import tpm2_policycommandcode; do
	command -v "${c}" >/dev/null 2>&1 || {
		log "SKIP: ${c} not in PATH"
		trap - EXIT
		_scenario_28_exit_trap
		exit 0
	}
done

OBJ_AUTH="${TPM2_SCENARIO_DUP_OBJECT_AUTH:-}"
_obj_auth_args=()
[[ -n "${OBJ_AUTH}" ]] && _obj_auth_args=(-p "${OBJ_AUTH}")

log "== policy: TPM2_CC_Duplicate (trial) =="
# tpmrm / WSL: PolicyCommandCode often hits 0xA000A + errno 14 on first IO — retry like scenario_08 / README.
_build_dup_policy_trial() {
	rm -f dup.policy sess.trial
	tpm2_startauthsession -S sess.trial --trial 2>/dev/null \
		|| tpm2_startauthsession -S sess.trial \
		|| return 1
	tpm2_policycommandcode -S sess.trial -L dup.policy TPM2_CC_Duplicate \
		|| tpm2_policycommandcode -S sess.trial -L dup.policy 0x14b \
		|| return 1
	tpm2_flushcontext sess.trial 2>/dev/null || true
	rm -f sess.trial
	[[ -s dup.policy ]] || return 1
	return 0
}
tpm2_retry_transient 5 "policy TPM2_CC_Duplicate trial" _build_dup_policy_trial || die "dup.policy not generated (TCTI: TPM2TOOLS_TCTI=device:/dev/tpm0 or TPM2_SCENARIO_PREFER_TABRMD=1 or TPM2_SCENARIO_FORCE_TCTI=...; see tpm2_scenario_README.md)"

log "== create old/new parent + migratable child (with dup.policy) =="
_create_old_parent_primary() {
	tpm2_retry_transient 3 "create old parent" \
		tpm2_createprimary -C o "${_OWNER[@]}" -c oldparent.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048 >/dev/null
}
_create_old_parent_primary || die "create old parent failed"

_scenario_28_clear_persistent_for_retry() {
	local pf="${WORKDIR}/.scenario28_persistent_handle"
	[[ -f "${pf}" ]] || return 0
	local ph
	ph="$(tr -d '\n\r ' <"${pf}")"
	[[ -n "${ph}" ]] && tpm2_evict_remove_persistent "${ph}" 2>/dev/null || true
	rm -f "${pf}"
	rm -f oldparent.ctx
	SCENARIO28_OLD_PARENT_REF=oldparent.ctx
}

# Raspberry Pi / kernel TPM: sha384/sha512 parents are larger; Create(CreateLoaded) for the
# migratable child often hits TPM_RC_OBJECT_MEMORY (0x902) while oldparent + RM junk still
# holds transient slots. Prefer ContextSave → flush → ContextLoad (tpm2_contextsave or
# "tpm2 contextsave"). If those are unavailable, persist Owner primary to 0x81010006..1f
# (frees transient slot; EXIT trap evicts).
_scenario_28_reload_old_parent_after_save() {
	local f=$1
	rm -f oldparent.ctx
	if tpm2_tool_contextload -i "${f}" -c oldparent.ctx 2>/dev/null && [[ -s oldparent.ctx ]]; then
		return 0
	fi
	if tpm2_tool_contextload -c "${f}" -o oldparent.ctx 2>/dev/null && [[ -s oldparent.ctx ]]; then
		return 0
	fi
	if tpm2_tool_contextload -c oldparent.ctx "${f}" 2>/dev/null && [[ -s oldparent.ctx ]]; then
		return 0
	fi
	return 1
}

_scenario_28_recover_transient_slots_before_child() {
	case "${TPM2_SCENARIO_HASH_ALG}" in
	sha384|sha512) ;;
	*)
		[[ "${TPM2_SCENARIO_28_CLEAN_TRANSIENTS:-}" == 1 ]] || return 0
		;;
	esac

	[[ -f oldparent.ctx ]] || {
		log "WARN: scenario_28 recover: oldparent.ctx missing (skip)"
		return 0
	}

	local saved="${WORKDIR}/oldparent.context.bin"
	rm -f "${saved}"
	if { tpm2_tool_contextsave -c oldparent.ctx -o "${saved}" 2>/dev/null \
		|| tpm2_tool_contextsave -c oldparent.ctx "${saved}" 2>/dev/null; } && [[ -s "${saved}" ]]; then
		tpm2_flushcontext oldparent.ctx 2>/dev/null || true
		rm -f oldparent.ctx
		tpm2_flushcontext -t 2>/dev/null || true
		tpm2_flushcontext -s 2>/dev/null || true
		if _scenario_28_reload_old_parent_after_save "${saved}"; then
			SCENARIO28_OLD_PARENT_REF=oldparent.ctx
			log "NOTE: scenario_28 freed transient slots (contextsave/flush/load) before migratable child (${TPM2_SCENARIO_HASH_ALG})"
			rm -f "${saved}"
			return 0
		fi
		log "WARN: contextload oldparent failed after save; recreating Owner primary"
		rm -f "${saved}"
		_create_old_parent_primary || return 1
		SCENARIO28_OLD_PARENT_REF=oldparent.ctx
		return 0
	fi

	# No tpm2_contextsave / tpm2 contextsave: persist Owner primary so transient map is empty for child Create.
	# Must use tpm2_evictcontrol -o serialized context for tpm2_create -C (raw 0x8101xxxx is unreliable).
	local ph="" i tmpout="${WORKDIR}/oldparent.after.persist.ctx"
	for i in $(seq 6 31); do
		ph="$(printf '0x810100%02x' "${i}")"
		if tpm2_readpublic -c "${ph}" >/dev/null 2>&1; then
			continue
		fi
		rm -f "${tmpout}"
		if tpm2_evict_try_persistent_out oldparent.ctx "${ph}" "${tmpout}" && [[ -s "${tmpout}" ]]; then
			echo "${ph}" >"${WORKDIR}/.scenario28_persistent_handle"
			tpm2_flushcontext -t 2>/dev/null || true
			tpm2_flushcontext -s 2>/dev/null || true
			mv -f "${tmpout}" oldparent.ctx
			SCENARIO28_OLD_PARENT_REF=oldparent.ctx
			log "NOTE: scenario_28 parent persisted at ${ph} (serialized context oldparent.ctx; no contextsave in PATH) — ${TPM2_SCENARIO_HASH_ALG}"
			log "      tpm2_create -C requires this file; see tpm2_evictcontrol(1) -o"
			return 0
		fi
		if tpm2_evict_try_persistent oldparent.ctx "${ph}"; then
			echo "${ph}" >"${WORKDIR}/.scenario28_persistent_handle"
			tpm2_flushcontext -t 2>/dev/null || true
			tpm2_flushcontext -s 2>/dev/null || true
			rm -f oldparent.ctx
			SCENARIO28_OLD_PARENT_REF="${ph}"
			log "WARN: evictcontrol -o unsupported or failed; using raw handle ${ph} for -C (upgrade tpm2-tools if child create fails)"
			return 0
		fi
	done

	log "WARN: could not persist owner primary to 0x81010006..1f; tpm2_flushcontext -s only"
	tpm2_flushcontext -s 2>/dev/null || true
	return 0
}

_scenario_28_recover_transient_slots_before_child || die "recover transient slots / old parent failed"

_tpm_name_hex() {
	local f=$1
	[[ -s "${f}" ]] || return 1
	xxd -p "${f}" 2>/dev/null | tr -d '\n\r '
}

_mk_distinct_new_parent() {
	rm -f oldparent.name
	tpm2_readpublic -c "${SCENARIO28_OLD_PARENT_REF}" -n oldparent.name >/dev/null 2>&1 || {
		log "WARN: tpm2_readpublic -n oldparent.name failed"
		return 1
	}
	local old_name=""
	old_name="$(_tpm_name_hex oldparent.name)" || true
	if [[ -z "${old_name}" ]]; then
		log "WARN: empty old parent name digest (cannot compare); will use any successful new primary"
	fi

	local pair h g new_name
	# Prefer different nameAlg / key type so fTPM + restricted profiles still get a distinct parent name.
	for pair in \
		"sha384 rsa2048" \
		"sha512 rsa2048" \
		"sha256 rsa2048" \
		"sha256 ecc256" \
		"sha384 ecc384"; do
		h="${pair%% *}"
		g="${pair#* }"
		rm -f newparent.ctx newparent.name newparent.pub
		if ! tpm2_createprimary -C o "${_OWNER[@]}" -c newparent.ctx -g "${h}" -G "${g}" >/dev/null 2>&1; then
			continue
		fi
		if ! tpm2_readpublic -c newparent.ctx -n newparent.name >/dev/null 2>&1; then
			continue
		fi
		new_name="$(_tpm_name_hex newparent.name)" || new_name=""
		if [[ -z "${old_name}" || -z "${new_name}" || "${new_name}" != "${old_name}" ]]; then
			log "new parent selected: -g ${h} -G ${g}"
			tpm2_readpublic -c newparent.ctx -o newparent.pub >/dev/null 2>&1 || true
			return 0
		fi
	done

	# Last resort: second Owner primary with same template as old — still a different TPM object / name on real TPMs.
	# Do not tpm2_flushcontext -t here: migratable child may already be loaded under oldparent.
	log "WARN: name-distinct scan failed; retrying Owner RSA2048 primary (same -g as scenario hash)"
	rm -f newparent.ctx newparent.name newparent.pub
	if tpm2_createprimary -C o "${_OWNER[@]}" -c newparent.ctx -g "${TPM2_SCENARIO_HASH_ALG}" -G rsa2048 >/dev/null; then
		tpm2_readpublic -c newparent.ctx -n newparent.name >/dev/null 2>&1 || return 1
		tpm2_readpublic -c newparent.ctx -o newparent.pub >/dev/null 2>&1 || true
		new_name="$(_tpm_name_hex newparent.name)" || true
		if [[ -n "${old_name}" && -n "${new_name}" && "${new_name}" == "${old_name}" ]]; then
			log "ERROR: new primary name equals old (unexpected); another transient may still be open"
			return 1
		fi
		return 0
	fi
	return 1
}

# Child nameAlg: large parent digest (sha384/sha512) + policy child can stress small TPMs; default child to sha256 unless overridden.
_scenario_28_child_name_alg() {
	if [[ -n "${TPM2_SCENARIO_28_CHILD_NAME_ALG:-}" ]]; then
		printf '%s' "${TPM2_SCENARIO_28_CHILD_NAME_ALG}"
		return 0
	fi
	case "${TPM2_SCENARIO_HASH_ALG}" in
	sha384|sha512) printf '%s' "sha256" ;;
	*) printf '%s' "${TPM2_SCENARIO_HASH_ALG}" ;;
	esac
}

_scenario_28_retry_child() {
	local tries=${1:-3}
	local label=${2:-"tpm2 child step"}
	shift 2 || true
	local i errf="${WORKDIR}/.sc28.child.err.log"
	for i in $(seq 1 "${tries}"); do
		if "$@" 2>>"${errf}"; then
			return 0
		fi
		tpm2_flushcontext -s 2>/dev/null || true
		log "retry ${label} (${i}/${tries})"
		sleep 1
	done
	return 1
}

_scenario_28_die_child_failed() {
	if [[ -s "${WORKDIR}/.sc28.child.err.log" ]]; then
		log "Last tpm2_create/load stderr (.sc28.child.err.log, tail):"
		tail -n 45 "${WORKDIR}/.sc28.child.err.log" | sed 's/^/  /' || true
	fi
	die "create/load migratable child failed (see stderr above; try TPM2TOOLS_TCTI=device:/dev/tpm0 or TPM2_SCENARIO_TRACE=1)"
}

# Load child before second Owner primary: tpm2_load needs a free transient slot; with
# oldparent + newparent already resident, tight TPMs hit 0x902 and retry logic must not
# flush -t (would invalidate parent contexts — see tpm2_retry_transient in common.inc).
#
# Some tpm2-tools / shells occasionally drop -u/-r so Create succeeds (YAML on stdout) but
# pub/priv files never appear. We try classic tpm2_create + tpm2_load first, then CreateLoaded (-c).
#
# tpm2_scenario_common.inc.sh wraps tpm2_create/tpm2_load with _tpm_retry_after_oom: on 0x902 it runs
# tpm2_flushcontext -t, which evicts *all* transients including oldparent — the next tpm2_create then
# keeps failing with 0x902. Disable that flush for child steps (TPM2_SCENARIO_OOM_RETRY=0). If we
# still fail, explicitly flush + recreate Owner primary then retry.
#
# tpm2_retry_transient hides stderr (2>/dev/null); use _scenario_28_retry_child + .sc28.child.err.log.
# Order: classic tpm2_create -u/-r + tpm2_load first (same as tpm2_scenario_34); CreateLoaded last.
_mk_migratable_child() {
	rm -f "${WORKDIR}/.sc28.child.err.log"
	local _par="${SCENARIO28_OLD_PARENT_REF}"
	local _cgn
	_cgn="$(_scenario_28_child_name_alg)"
	[[ "${_cgn}" != "${TPM2_SCENARIO_HASH_ALG}" ]] \
		&& log "NOTE: scenario_28 child nameAlg ${_cgn} (parent primary ${TPM2_SCENARIO_HASH_ALG}; set TPM2_SCENARIO_28_CHILD_NAME_ALG to force)"
	local _base=(
		tpm2_create -C "${_par}" -g "${_cgn}" -G rsa2048
		-L dup.policy
		-a "sensitivedataorigin|userwithauth|sign|decrypt"
	)
	_base+=("${_obj_auth_args[@]}")

	local _tries_first=3 _tries_retry=2
	case "${TPM2_SCENARIO_HASH_ALG}" in
	sha384|sha512)
		_tries_first=6
		_tries_retry=4
		;;
	esac

	_try_one_round() {
		local tries=$1
		local errf="${WORKDIR}/.sc28.child.err.log"

		# 1) Classic create + load (stable on Pi + persistent parent; matches scenario_34).
		rm -f obj.ctx obj.pub obj.priv
		local _cr=( "${_base[@]}" -u obj.pub -r obj.priv )
		if TPM2_SCENARIO_OOM_RETRY=0 _scenario_28_retry_child "${tries}" "create child (pub/priv)" "${_cr[@]}"; then
			if [[ -s obj.pub && -s obj.priv ]] \
				&& TPM2_SCENARIO_OOM_RETRY=0 _scenario_28_retry_child "${tries}" "load child" tpm2_load -C "${_par}" -u obj.pub -r obj.priv -c obj.ctx \
				&& [[ -s obj.ctx ]]; then
				return 0
			fi
		fi

		# 2) CreateLoaded fallback
		rm -f obj.ctx obj.pub obj.priv
		local _cl=( "${_base[@]}" -c obj.ctx )
		if TPM2_SCENARIO_OOM_RETRY=0 _scenario_28_retry_child "${tries}" "create child (createloaded)" "${_cl[@]}" && [[ -s obj.ctx ]]; then
			if tpm2_readpublic -c obj.ctx -o obj.pub >/dev/null 2>>"${errf}" && [[ -s obj.pub ]]; then
				return 0
			fi
		fi

		return 1
	}

	if _try_one_round "${_tries_first}"; then
		return 0
	fi

	log "WARN: migratable child failed; cool-down + tpm2_flushcontext -s/-t + fresh Owner primary + retry (see .sc28.child.err.log if present)"
	rm -f obj.ctx obj.pub obj.priv
	# tpmrm + kernel TPM: immediate -t after Esys IO errors (0xA000A / errno 14) can cascade; brief sleep first (Pi5 run_all after scenario_27).
	sleep "${TPM2_SCENARIO_28_RECOVER_SLEEP_SECS:-2}"
	tpm2_flushcontext -s 2>/dev/null || true
	tpm2_flushcontext -t 2>/dev/null || true
	_scenario_28_clear_persistent_for_retry || true
	_create_old_parent_primary || return 1
	SCENARIO28_OLD_PARENT_REF=oldparent.ctx
	_scenario_28_recover_transient_slots_before_child || return 1
	_try_one_round "${_tries_retry}"
}
_mk_migratable_child || _scenario_28_die_child_failed

_mk_distinct_new_parent || die "unable to create distinct new parent (try: tpm2_flushcontext -t/-s, or TPM_OWNER_AUTH)"

log "== duplicate under new parent (policy session) =="
rm -f dup.priv dup.seed dup.pub sess.dup
_prep_sess_dup_policy() {
	rm -f sess.dup
	tpm2_startauthsession -S sess.dup --policy-session 2>/dev/null \
		|| tpm2_startauthsession --policy-session -S sess.dup \
		|| return 1
	tpm2_policycommandcode -S sess.dup -L dup.policy TPM2_CC_Duplicate \
		|| tpm2_policycommandcode -S sess.dup -L dup.policy 0x14b \
		|| return 1
	return 0
}
tpm2_retry_transient 5 "policy session for duplicate" _prep_sess_dup_policy || {
	tpm2_flushcontext sess.dup 2>/dev/null || true
	die "could not start policy session for duplicate (same TCTI hints as trial policy)"
}

_do_dup() {
	local errf=".dup.err.log"
	: >"${errf}"
	# tpm2_duplicate(1) Example-1 / Example-2 (same-machine parent ctx)
	if tpm2_duplicate -C newparent.ctx -c obj.ctx -G null -p "session:sess.dup" -r dup.priv -s dup.seed -u dup.pub 2>>"${errf}"; then
		return 0
	fi
	if tpm2_duplicate -C newparent.ctx -c obj.ctx -G null -p "session:sess.dup" -r dup.priv -s dup.seed 2>>"${errf}"; then
		# tpm2_import always needs a public blob path; duplicate public matches obj.pub.
		[[ -s dup.pub ]] || cp -f obj.pub dup.pub
		return 0
	fi
	if [[ -s "${errf}" ]]; then
		log "duplicate last error:"
		sed 's/^/  /' "${errf}" || true
	fi
	return 1
}

tpm2_retry_transient 3 "duplicate" _do_dup || {
	tpm2_flushcontext sess.dup 2>/dev/null || true
	die "duplicate failed (see tpm2_duplicate(1): policy + -p session: required)"
}
tpm2_flushcontext sess.dup 2>/dev/null || true
rm -f sess.dup

[[ -s dup.priv && -s dup.seed ]] || die "duplicate did not produce dup.priv/dup.seed"

# tpm2_import: -u is required — duplicate-import reads TPM2B_PUBLIC from that path (mislabeled "output" in tool).
# Use fixed filename dup.pub (no variable expansion quirks); stage from obj.pub when duplicate omitted -u dup.pub.
cp -f obj.pub dup.pub
[[ -s dup.pub ]] || die "dup.pub/obj.pub missing before import"

log "== import duplicated blob under new parent =="
rm -f imp.priv .imp.err.log
command tpm2_import -C newparent.ctx -i dup.priv -s dup.seed -u dup.pub -r imp.priv -L dup.policy 2>.imp.err.log \
	|| command tpm2_import -C newparent.ctx -i dup.priv -s dup.seed -u dup.pub -r imp.priv 2>>.imp.err.log \
	|| true
[[ -s imp.priv ]] || {
	[[ -s .imp.err.log ]] && { log "import last error:"; sed 's/^/  /' .imp.err.log || true; }
	die "import failed"
}

tpm2_retry_transient 3 "load imported" tpm2_load -C newparent.ctx -u dup.pub -r imp.priv -c imported.ctx \
	|| die "load imported failed"
[[ -s imported.ctx ]] || die "imported.ctx missing"

log "== PASS scenario_28 =="
trap - EXIT
_scenario_28_exit_trap
exit 0
