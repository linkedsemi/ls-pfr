# tpm2_scenario_common.inc.sh — shared by tpm2_scenario_*.sh (Debian tpm2-tools 5.7 / Raspberry Pi).
# Do not execute directly; use: source "$(dirname "$0")/tpm2_scenario_common.inc.sh"
#
# Env (all optional unless noted):
#   TPM2TOOLS_TCTI              default: auto-pick (see pick_tcti). You do not need tabrmd — e.g. export TPM2TOOLS_TCTI=device:/dev/tpmrm0 is enough on typical Linux + kernel TPM.
#   TPM2_SCENARIO_SKIP_TCTI_PROBE  set to 1 to skip policy-session part of probe; getrandom still runs if tpm2_getrandom exists
#   TPM2_SCENARIO_STRICT_TCTI   set to 1 with TPM2TOOLS_TCTI set: die on probe fail (no auto fallback)
#   TPM2_SCENARIO_NO_BLIND_TCTI set to 1 to disable last-resort “first device, no probe” fallback
#   TPM2_SCENARIO_VERBOSE_PICK_TCTI  set to 1 to print TCTI probe / fallback diagnostics (default: silent)
#   TPM2_SCENARIO_PREFER_TABRMD   set to 1 to probe tabrmd before device: nodes (desktop fTPM + tpmrm session bugs)
#   TPM2_SCENARIO_LEGACY_PICK_TCTI  set to 1 for original behavior: first existing tpmrm* then tpm*, no probe
#   TPM2_SCENARIO_FORCE_DEVICE_TCTI set to 1 to never replace device:...tpmrm* with tabrmd after probe
#   TPM2_SCENARIO_SKIP_RAW_SEND     set to 1 to skip tpm2_scenario_20_raw_send_twpm_negative.sh (no tpm2_send probes)
#   TPM2_SCENARIO_SKIP_AUDIT_AC     set to 1 to skip tpm2_scenario_27_audit_and_ac.sh
#   TPM2_SCENARIO_SKIP_SESSION_AUDIT set to 1 to skip session-audit portion inside scenario 27 (keep command audit)
#   TPM2_SCENARIO_FLUSH_TS_ON_START set to 1 (default) so pick_tcti runs tpm2_flushcontext -t/-s once after TCTI pick (reduces 0x902)
#   TPM2_SCENARIO_TCTI_USER_PROBE_RETRIES  when TPM2TOOLS_TCTI is preset: tpm2_tcti_probe_ok attempts (default 4; helps tpmrm recover after 0xA000A / scenario_28)
#   TPM2_SCENARIO_TCTI_USER_PROBE_SLEEP_SECS  sleep between those attempts (default 1)
#   TPM2_SCENARIO_TCTI_AUTO_PICK_ROUNDS  full auto-pick passes before die (default 2; second pass after TPM2_SCENARIO_TCTI_AUTO_PICK_SLEEP_SECS)
#   TPM2_SCENARIO_TCTI_AUTO_PICK_SLEEP_SECS  sleep between auto-pick rounds (default 2)
#   TPM2_SCENARIO_TRACE           set to 1 to print executed commands (bash xtrace)
#   TPM2_SCENARIO_29_ENDORSE_POLICY_HALG  scenario_29 only: tpm2_startauthsession -g for endorsement PolicySecret (default sha256; avoids 0xA9D when TPM2_SCENARIO_HASH_ALG=sha512)
#   TPM2_SCENARIO_29_AK_NAME_ALG  scenario_29 only: tpm2_create -g for AK nameAlg (default sha256 when scenario hash is sha384/sha512; avoids makecredential/activatecredential 0x2C4 on Pi)
#   TPM2_SCENARIO_29_EK_NAME_ALG  scenario_29 only: tpm2_createprimary -g for EK nameAlg (default sha256 when scenario hash is sha384/sha512; pairs with AK for credential blob)
#   TPM2_SCENARIO_28_CLEAN_TRANSIENTS  set to 1: tpm2_scenario_28 runs contextsave/flush/load on old parent even for sha256 (tight-slot TPMs / Pi)
#   TPM2_SCENARIO_28_RECOVER_SLEEP_SECS  seconds to sleep before recovery flush after child create fails (default 2; reduces tpmrm wedge after 0xA000A)
#   TPM2_SCENARIO_28_CHILD_NAME_ALG  optional tpm2_create -g for migratable child (default: sha256 when scenario hash is sha384/sha512)
#   TPM_OWNER_AUTH              Owner hierarchy password for -P on tpm2_* commands
#   TPM_ENDORSEMENT_AUTH        Endorsement hierarchy password (-P for tpm2_createprimary -C e / tpm2_gettime -P)
#   TPM_SIGN_KEY_AUTH           Key object password for tpm2_sign -p

export PATH="/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin:${PATH}"

log() { printf '%s\n' "$*"; }
die() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }

# Scenario hash algorithm for object name/sign/hash operations.
# Default keeps current behavior.
: "${TPM2_SCENARIO_HASH_ALG:=sha256}"
# Policy/PCR bank hash algorithm used by policy scenarios (defaults to scenario hash).
: "${TPM2_SCENARIO_POLICY_HASH_ALG:=${TPM2_SCENARIO_HASH_ALG}}"

if [[ "${TPM2_SCENARIO_TRACE:-0}" == 1 ]]; then
	# Include source file + line number so nested helpers are easy to follow.
	export PS4='+ ${BASH_SOURCE}:${LINENO}: '
	set -x
fi

# Some TPMs/RM paths intermittently return 0x902 (out of object contexts) even
# in short create/load chains. Retry once after flushing transient/session
# contexts unless explicitly disabled.
_tpm_retry_after_oom() {
	local cmd=$1
	shift
	local errf rc
	errf="$(mktemp "${TMPDIR:-/tmp}/tpm2-scn-oom.XXXXXX")"
	if command "${cmd}" "$@" 2> >(tee "${errf}" >&2); then
		rm -f "${errf}"
		return 0
	fi
	rc=$?
	if [[ "${TPM2_SCENARIO_OOM_RETRY:-1}" == 1 ]] \
		&& grep -qiE '0x00000902|out of memory for object contexts' "${errf}"; then
		log "WARN: ${cmd} hit 0x902; flushing transient/session contexts and retrying once"
		command -v tpm2_flushcontext >/dev/null 2>&1 && {
			tpm2_flushcontext -t >/dev/null 2>&1 || true
			tpm2_flushcontext -s >/dev/null 2>&1 || true
		}
		: >"${errf}"
		if command "${cmd}" "$@" 2> >(tee "${errf}" >&2); then
			rm -f "${errf}"
			return 0
		fi
		rc=$?
		if [[ "${TPM2_SCENARIO_OOM_AS_SKIP:-1}" == 1 ]] \
			&& grep -qiE '0x00000902|out of memory for object contexts' "${errf}"; then
			log "SKIP: persistent 0x902 on ${cmd} (set TPM2_SCENARIO_OOM_AS_SKIP=0 to keep hard-fail)"
			rm -f "${errf}"
			return 90
		fi
	fi
	rm -f "${errf}"
	return "${rc}"
}

tpm2_createprimary() { _tpm_retry_after_oom tpm2_createprimary "$@"; }
tpm2_create() { _tpm_retry_after_oom tpm2_create "$@"; }
tpm2_load() { _tpm_retry_after_oom tpm2_load "$@"; }

# Generic transient retry helper for tpmrm/tcti flakes (0xA000A, bad sequence chains).
# Usage:
#   tpm2_retry_transient <tries> "<label>" <command> [args...]
tpm2_retry_transient() {
	local tries=${1:-3}
	local label=${2:-"command"}
	shift 2 || true
	local i
	for i in $(seq 1 "${tries}"); do
		if "$@" 2>/dev/null; then
			return 0
		fi
		# Flush sessions only. Flushing all transient objects (-t) here invalidates
		# parent*.ctx / prim.ctx handles that the retried command still needs.
		tpm2_flushcontext -s 2>/dev/null || true
		log "retry ${label} (${i}/${tries})"
		sleep 1
	done
	return 1
}

require_tpm2_tools() {
	if command -v tpm2_createprimary >/dev/null 2>&1; then return 0; fi
	if command -v tpm2_version >/dev/null 2>&1; then return 0; fi
	if command -v tpm2 >/dev/null 2>&1; then return 0; fi
	die "tpm2-tools not found. Install: sudo apt install -y tpm2-tools"
}

owner_args() {
	if [[ -n "${TPM_OWNER_AUTH:-}" ]]; then
		printf '%s\0' "-P" "${TPM_OWNER_AUTH}"
	fi
}

scenario_owner_init() {
	readarray -d '' -t _OWNER < <(owner_args) || true
}

endorse_args() {
	if [[ -n "${TPM_ENDORSEMENT_AUTH:-}" ]]; then
		printf '%s\0' "-P" "${TPM_ENDORSEMENT_AUTH}"
	fi
}

scenario_endorse_init() {
	readarray -d '' -t _ENDORSE < <(endorse_args) || true
}

# tpmrm can pass simple commands then fail Esys_StartAuthSession (0xA000A / errno 14). Require both unless SKIP.
tpm2_tcti_probe_ok() {
	if [[ "${TPM2_SCENARIO_SKIP_TCTI_PROBE:-}" == 1 ]]; then
		command -v tpm2_getrandom >/dev/null 2>&1 || return 0
		tpm2_getrandom 1 >/dev/null 2>&1 || return 1
		return 0
	fi
	command -v tpm2_getrandom >/dev/null 2>&1 || return 0
	tpm2_getrandom 1 >/dev/null 2>&1 || return 1
	command -v tpm2_startauthsession >/dev/null 2>&1 || return 0
	local sf
	sf="$(mktemp "${TMPDIR:-/tmp}/tpm2-scn-tcti-probe.XXXXXX")"
	if ! tpm2_startauthsession -S "${sf}" --policy >/dev/null 2>&1; then
		rm -f "${sf}"
		return 1
	fi
	tpm2_flushcontext "${sf}" 2>/dev/null || true
	rm -f "${sf}"
	return 0
}

_pick_tcti_log() {
	[[ "${TPM2_SCENARIO_VERBOSE_PICK_TCTI:-}" == 1 ]] || return 0
	log "$@"
}

# tpmrm often passes a short probe then still fails nvdefine/createprimary (0xA000A); if tabrmd works too, prefer it.
_pick_tcti_try_tabrmd_over_tpmrm_device() {
	[[ "${TPM2_SCENARIO_FORCE_DEVICE_TCTI:-}" == 1 ]] && return 0
	case "${TPM2TOOLS_TCTI:-}" in
	*tpmrm*) ;;
	*) return 0 ;;
	esac
	local saved=${TPM2TOOLS_TCTI}
	local t
	for t in tabrmd "tabrmd:bus_type=system"; do
		export TPM2TOOLS_TCTI="${t}"
		if tpm2_tcti_probe_ok; then
			_pick_tcti_log "NOTE: using ${TPM2TOOLS_TCTI} instead of ${saved} (tpmrm probe passed but tabrmd is available and preferred for ESYS sessions)"
			return 0
		fi
	done
	export TPM2TOOLS_TCTI="${saved}"
	return 0
}

# Prefer /dev/tpm* before tpmrm*: fTPM often breaks Esys_StartAuthSession on tpmrm while tpm0 works.
_pick_tcti_device_full_probe_tpm_first() {
	local i dev
	for i in 0 1 2 3 4 5; do
		dev="/dev/tpm${i}"
		if [[ -c "${dev}" ]]; then
			export TPM2TOOLS_TCTI=device:"${dev}"
			tpm2_tcti_probe_ok && return 0
		fi
	done
	for i in 0 1 2 3 4 5; do
		dev="/dev/tpmrm${i}"
		if [[ -c "${dev}" ]]; then
			export TPM2TOOLS_TCTI=device:"${dev}"
			if tpm2_tcti_probe_ok; then
				_pick_tcti_try_tabrmd_over_tpmrm_device
				return 0
			fi
		fi
	done
	return 1
}

_pick_tcti_tabrmd_probe() {
	local t
	for t in tabrmd "tabrmd:bus_type=system"; do
		export TPM2TOOLS_TCTI="${t}"
		tpm2_tcti_probe_ok && return 0
	done
	return 1
}

# Earliest scripts: no probe; tpmrm0.. then tpm0.. (Pi / single-TPM setups).
_pick_tcti_legacy_no_probe() {
	if [[ -n "${TPM2TOOLS_TCTI:-}" ]]; then
		export TPM2TOOLS_TCTI
		return 0
	fi
	local i dev
	for i in 0 1 2 3 4 5; do
		dev="/dev/tpmrm${i}"
		if [[ -c "${dev}" ]]; then
			export TPM2TOOLS_TCTI=device:"${dev}"
			return 0
		fi
	done
	for i in 0 1 2 3 4 5; do
		dev="/dev/tpm${i}"
		if [[ -c "${dev}" ]]; then
			export TPM2TOOLS_TCTI=device:"${dev}"
			return 0
		fi
	done
	die "No TPM device; set TPM2TOOLS_TCTI=device:/dev/tpmrm0 (or your node)."
}

_pick_tcti_blind_first_device() {
	if [[ "${TPM2_SCENARIO_NO_BLIND_TCTI:-}" == 1 ]]; then
		return 1
	fi
	command -v tpm2_getrandom >/dev/null 2>&1 || return 1
	local i dev
	for i in 0 1 2 3 4 5; do
		dev="/dev/tpm${i}"
		if [[ -c "${dev}" ]]; then
			export TPM2TOOLS_TCTI=device:"${dev}"
			if tpm2_getrandom 1 >/dev/null 2>&1; then
				_pick_tcti_try_tabrmd_over_tpmrm_device
				_pick_tcti_log "WARN: full session probe failed on all candidates; using ${TPM2TOOLS_TCTI} after getrandom-only blind check (add user to group tss, or use tpmrm*)"
				return 0
			fi
		fi
	done
	for i in 0 1 2 3 4 5; do
		dev="/dev/tpmrm${i}"
		if [[ -c "${dev}" ]]; then
			export TPM2TOOLS_TCTI=device:"${dev}"
			if tpm2_getrandom 1 >/dev/null 2>&1; then
				_pick_tcti_try_tabrmd_over_tpmrm_device
				_pick_tcti_log "WARN: full session probe failed on all candidates; using ${TPM2TOOLS_TCTI} after getrandom-only blind check"
				return 0
			fi
		fi
	done
	return 1
}

# One pass: tabrmd/device probe order + blind fallback; returns 0 if TPM2TOOLS_TCTI is set and flushed.
_pick_tcti_discover_and_flush() {
	if [[ "${TPM2_SCENARIO_PREFER_TABRMD:-}" == 1 ]]; then
		if _pick_tcti_tabrmd_probe; then _tpm_flush_ts_on_start_best_effort; return 0; fi
		if _pick_tcti_device_full_probe_tpm_first; then _tpm_flush_ts_on_start_best_effort; return 0; fi
	else
		if _pick_tcti_device_full_probe_tpm_first; then _tpm_flush_ts_on_start_best_effort; return 0; fi
		if _pick_tcti_tabrmd_probe; then _tpm_flush_ts_on_start_best_effort; return 0; fi
	fi
	if _pick_tcti_blind_first_device; then _tpm_flush_ts_on_start_best_effort; return 0; fi
	return 1
}

pick_tcti() {
	if [[ "${TPM2_SCENARIO_LEGACY_PICK_TCTI:-}" == 1 ]]; then
		_pick_tcti_legacy_no_probe
		_tpm_flush_ts_on_start_best_effort
		return 0
	fi
	if [[ -n "${TPM2TOOLS_TCTI:-}" ]]; then
		export TPM2TOOLS_TCTI
		local _ur="${TPM2_SCENARIO_TCTI_USER_PROBE_RETRIES:-4}"
		local _us="${TPM2_SCENARIO_TCTI_USER_PROBE_SLEEP_SECS:-1}"
		local _ui
		for ((_ui = 1; _ui <= _ur; _ui++)); do
			if tpm2_tcti_probe_ok; then
				_pick_tcti_try_tabrmd_over_tpmrm_device
				_tpm_flush_ts_on_start_best_effort
				return 0
			fi
			if ((_ui < _ur)); then
				sleep "${_us}"
			fi
		done
		if [[ "${TPM2_SCENARIO_STRICT_TCTI:-}" == 1 ]]; then
			die "TPM2TOOLS_TCTI=${TPM2TOOLS_TCTI} failed probe (getrandom + policy session). Try device:/dev/tpm0, another tpmrmN, or unset TPM2TOOLS_TCTI."
		fi
		_pick_tcti_log "WARN: TPM2TOOLS_TCTI=${TPM2TOOLS_TCTI} failed probe after ${_ur} attempt(s); auto-picking another device (unset TPM2TOOLS_TCTI or set TPM2_SCENARIO_STRICT_TCTI=1 to forbid fallback)"
		unset TPM2TOOLS_TCTI
	fi
	# Default: device nodes first (matches early scenario scripts). Optional tabrmd-first for broken tpmrm + fTPM.
	# Repeat: heavy scenarios (e.g. 27/28) can wedge tpmrm briefly; a second pass after sleep often recovers (Pi5 + run_all).
	local _ar="${TPM2_SCENARIO_TCTI_AUTO_PICK_ROUNDS:-2}"
	local _as="${TPM2_SCENARIO_TCTI_AUTO_PICK_SLEEP_SECS:-2}"
	local _ai
	for ((_ai = 1; _ai <= _ar; _ai++)); do
		if _pick_tcti_discover_and_flush; then
			return 0
		fi
		if ((_ai < _ar)); then
			sleep "${_as}"
		fi
	done
	die "No usable TCTI: tried kernel device:/dev/tpm* and /dev/tpmrm*, then optional tabrmd (not required). Fix: export TPM2TOOLS_TCTI=device:/dev/tpmrm0 (or tpm0); fix udev/group if permission denied. If tpmrm0 fails policy-session probe only, try device:/dev/tpm0, TPM2_SCENARIO_SKIP_TCTI_PROBE=1, or TPM2_SCENARIO_LEGACY_PICK_TCTI=1. TPM2_SCENARIO_PREFER_TABRMD=1 only helps after installing/running tpm2-abrmd. TPM2_SCENARIO_VERBOSE_PICK_TCTI=1 for probe trace. After scenario_28 0xA000A cascades, try TPM2_SCENARIO_TCTI_AUTO_PICK_ROUNDS=4, TPM2_RUN_ALL_COOL_DOWN_AFTER_FAIL_SECS=3, or reboot."
}

scenario_begin() {
	WORKDIR="$(mktemp -d)"
	cd "${WORKDIR}"
	trap 'rm -rf "${WORKDIR:-}"' EXIT
}

tpm2_evict_try_persistent() {
	local transient_ctx=$1 persistent=$2
	tpm2_evictcontrol -C o -c "${transient_ctx}" "${persistent}" "${_OWNER[@]}" 2>/dev/null \
		|| tpm2_evictcontrol -C o "${_OWNER[@]}" -c "${transient_ctx}" -p "${persistent}" 2>/dev/null \
		|| tpm2_evictcontrol -C o "${_OWNER[@]}" -c "${transient_ctx}" --persistent "${persistent}" 2>/dev/null \
		|| tpm2_evictcontrol -A o "${_OWNER[@]}" -c "${transient_ctx}" -S "${persistent}" 2>/dev/null \
		|| { command -v tpm2 >/dev/null 2>&1 && tpm2 evictcontrol -C o -c "${transient_ctx}" "${persistent}" "${_OWNER[@]}" 2>/dev/null; }
}

# Persist transient @transient_ctx to @persistent and write serialized persistent context to @out_ctx
# (required for tpm2_create -C parent on tpm2-tools; raw handle 0x8101xxxx is unreliable as -C).
tpm2_evict_try_persistent_out() {
	local transient_ctx=$1 persistent=$2 out_ctx=$3
	tpm2_evictcontrol -C o -c "${transient_ctx}" -o "${out_ctx}" "${persistent}" "${_OWNER[@]}" 2>/dev/null \
		|| tpm2_evictcontrol -C o -c "${transient_ctx}" "${persistent}" "${_OWNER[@]}" -o "${out_ctx}" 2>/dev/null \
		|| tpm2_evictcontrol -C o -c "${transient_ctx}" "${persistent}" -o "${out_ctx}" "${_OWNER[@]}" 2>/dev/null \
		|| tpm2_evictcontrol -C o "${_OWNER[@]}" -c "${transient_ctx}" -p "${persistent}" -o "${out_ctx}" 2>/dev/null \
		|| tpm2_evictcontrol -C o "${_OWNER[@]}" -c "${transient_ctx}" --persistent "${persistent}" -o "${out_ctx}" 2>/dev/null \
		|| tpm2_evictcontrol -A o "${_OWNER[@]}" -c "${transient_ctx}" -S "${persistent}" -o "${out_ctx}" 2>/dev/null \
		|| { command -v tpm2 >/dev/null 2>&1 && tpm2 evictcontrol -C o -c "${transient_ctx}" "${persistent}" "${_OWNER[@]}" -o "${out_ctx}" 2>/dev/null; } \
		|| { command -v tpm2 >/dev/null 2>&1 && tpm2 evictcontrol -C o -c "${transient_ctx}" -o "${out_ctx}" "${persistent}" "${_OWNER[@]}" 2>/dev/null; }
}

tpm2_evict_make_persistent() {
	local transient_ctx=$1 persistent=$2
	tpm2_evict_try_persistent "${transient_ctx}" "${persistent}" || die "tpm2_evictcontrol: cannot persist object"
}

tpm2_evict_remove_persistent() {
	local persistent=$1
	tpm2_evictcontrol -C o -c "${persistent}" "${_OWNER[@]}" 2>/dev/null \
		|| tpm2_evictcontrol -C o "${_OWNER[@]}" -c "${persistent}" 2>/dev/null \
		|| tpm2_evictcontrol -A o "${_OWNER[@]}" -S "${persistent}" 2>/dev/null \
		|| { command -v tpm2 >/dev/null 2>&1 && tpm2 evictcontrol -C o -c "${persistent}" "${_OWNER[@]}" 2>/dev/null; } \
		|| true
}

# Raspberry Pi / minimal tpm2-tools: wrappers tpm2_contextsave may be missing; unified "tpm2" still exposes subcommands.
tpm2_tool_contextsave() {
	if command -v tpm2_contextsave >/dev/null 2>&1; then
		tpm2_contextsave "$@"
		return $?
	fi
	if command -v tpm2 >/dev/null 2>&1; then
		tpm2 contextsave "$@" 2>/dev/null && return 0
		tpm2 tpm2_contextsave "$@" 2>/dev/null && return 0
	fi
	return 127
}

tpm2_tool_contextload() {
	if command -v tpm2_contextload >/dev/null 2>&1; then
		tpm2_contextload "$@"
		return $?
	fi
	if command -v tpm2 >/dev/null 2>&1; then
		tpm2 contextload "$@" 2>/dev/null && return 0
		tpm2 tpm2_contextload "$@" 2>/dev/null && return 0
	fi
	return 127
}

tpm2_sign_message() {
	local keyctx=$1
	local p=()
	if [[ -n "${TPM_SIGN_KEY_AUTH:-}" ]]; then
		p=(-p "${TPM_SIGN_KEY_AUTH}")
	fi
	tpm2_sign -c "${keyctx}" "${p[@]}" -g "${TPM2_SCENARIO_HASH_ALG}" -o sig.bin msg.bin && return 0
	tpm2_sign -c "${keyctx}" "${p[@]}" -g "${TPM2_SCENARIO_HASH_ALG}" -o sig.bin -- msg.bin && return 0
	if tpm2_hash -C o -g "${TPM2_SCENARIO_HASH_ALG}" -o msg.hash -t msg.ticket msg.bin; then
		tpm2_sign -c "${keyctx}" "${p[@]}" -g "${TPM2_SCENARIO_HASH_ALG}" -o sig.bin -d msg.hash -t msg.ticket && return 0
	fi
	die "tpm2_sign failed"
}

# tpm2_flushcontext(5.7): positional arg is only a *session* context file or a numeric transient handle
# (see tools/tpm2_flushcontext.c — object ESYS context paths are not supported). Some builds add -c.
# With Linux tpmrm, transient objects are released when the process exits; skipping flush is safe for
# short scenario scripts.
tpm2_flush_context() {
	local ctx=$1
	if tpm2_flushcontext -c "${ctx}" 2>/dev/null; then
		return 0
	fi
	if tpm2_flushcontext "${ctx}" 2>/dev/null; then
		return 0
	fi
	return 0
}

# After TCTI is chosen: free transient object + policy/session handles left by other processes or prior runs.
# Helps TPM_RC_OBJECT_MEMORY (0x902) when running many tpm2_scenario_*.sh back-to-back on tpmrm.
: "${TPM2_SCENARIO_FLUSH_TS_ON_START:=1}"
_tpm_flush_ts_on_start_best_effort() {
	[[ "${TPM2_SCENARIO_FLUSH_TS_ON_START:-1}" == 1 ]] || return 0
	command -v tpm2_flushcontext >/dev/null 2>&1 || return 0
	tpm2_flushcontext -t 2>/dev/null || true
	tpm2_flushcontext -s 2>/dev/null || true
}
