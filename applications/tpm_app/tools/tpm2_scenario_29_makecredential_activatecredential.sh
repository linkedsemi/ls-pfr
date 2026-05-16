#!/usr/bin/env bash
# Business: makecredential + activatecredential end-to-end.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
if [[ -n "${TPM2_SCENARIO_FORCE_TCTI:-}" ]]; then
	export TPM2TOOLS_TCTI="${TPM2_SCENARIO_FORCE_TCTI}"
fi
require_tpm2_tools
scenario_owner_init
scenario_endorse_init

for c in tpm2_makecredential tpm2_activatecredential; do
	command -v "${c}" >/dev/null 2>&1 || {
		log "SKIP: ${c} not in PATH"
		trap - EXIT
		rm -rf "${WORKDIR}"
		exit 0
	}
done

_create_ek_compat() {
	# Scenario hash (EK signing/name context for other tests); credential chain needs stable nameAlg on Pi.
	local eh="${TPM2_SCENARIO_HASH_ALG:-sha256}"
	case "${eh}" in
	sha256 | sha384 | sha512) ;;
	*) eh=sha256 ;;
	esac
	local ek_g="${TPM2_SCENARIO_29_EK_NAME_ALG:-}"
	if [[ -z "${ek_g}" ]]; then
		case "${eh}" in
		sha384 | sha512) ek_g=sha256 ;;
		*) ek_g="${eh}" ;;
		esac
	else
		ek_g="${TPM2_SCENARIO_29_EK_NAME_ALG}"
	fi
	case "${ek_g}" in
	sha256 | sha384 | sha512) ;;
	*) ek_g=sha256 ;;
	esac
	[[ "${ek_g}" != "${eh}" ]] \
		&& log "NOTE: scenario_29 EK nameAlg ${ek_g} (makecredential/activatecredential on Pi); scenario hash ${eh} (TPM2_SCENARIO_29_EK_NAME_ALG overrides)"

	if command -v tpm2_createek >/dev/null 2>&1; then
		if TPM2_SCENARIO_OOM_RETRY=0 tpm2_createek -C e "${_ENDORSE[@]}" -c ek.ctx -G rsa2048 -u ek.pub 2>/dev/null; then
			tpm2_readpublic -c ek.ctx -o ek.pub >/dev/null 2>&1 || tpm2_readpublic -c ek.ctx -f pem -o ek.pub
			[[ -s ek.pub ]] && return 0
		fi
		if TPM2_SCENARIO_OOM_RETRY=0 tpm2_createek -C e "${_ENDORSE[@]}" -c ek.ctx -G rsa -u ek.pub 2>/dev/null; then
			tpm2_readpublic -c ek.ctx -o ek.pub >/dev/null 2>&1 || tpm2_readpublic -c ek.ctx -f pem -o ek.pub
			[[ -s ek.pub ]] && return 0
		fi
	fi
	# OOM retry that flushes -t would evict a just-created EK before AK; keep disabled for this scenario.
	TPM2_SCENARIO_OOM_RETRY=0 tpm2_createprimary -C e "${_ENDORSE[@]}" -c ek.ctx -g "${ek_g}" -G rsa2048 \
		-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|decrypt" || return 1
	tpm2_readpublic -c ek.ctx -o ek.pub >/dev/null 2>&1 || tpm2_readpublic -c ek.ctx -f pem -o ek.pub
	[[ -s ek.pub ]] || return 1
	return 0
}

_create_ak_compat() {
	# Name algorithm for TPM2_Create / signing scheme (sanitized — bad TPM2_SCENARIO_HASH_ALG breaks ESYS).
	local halg="${TPM2_SCENARIO_HASH_ALG:-sha256}"
	case "${halg}" in
	sha256 | sha384 | sha512) ;;
	*) halg=sha256 ;;
	esac
	# AK object nameAlg (-g): Pi host tpm2_makecredential + ActivateCredential often return 0x2C4 when
	# TPM2B_NAME uses sha384/sha512 (long name). Default AK -g to sha256; keep rsassa-${halg} in -G.
	local ak_g="${TPM2_SCENARIO_29_AK_NAME_ALG:-}"
	if [[ -z "${ak_g}" ]]; then
		case "${halg}" in
		sha384 | sha512) ak_g=sha256 ;;
		*) ak_g="${halg}" ;;
		esac
	else
		ak_g="${TPM2_SCENARIO_29_AK_NAME_ALG}"
	fi
	case "${ak_g}" in
	sha256 | sha384 | sha512) ;;
	*) ak_g=sha256 ;;
	esac
	[[ "${ak_g}" != "${halg}" ]] \
		&& log "NOTE: scenario_29 AK nameAlg ${ak_g} (credential chain); signing scheme still rsassa-${halg} (TPM2_SCENARIO_29_AK_NAME_ALG overrides -g)"
	# tpm2_createak session hash: must be a digest ESYS supports; stick to sha256 (see user trace 0x7000B / alg 16384).
	local createak_halg=sha256
	# Restricted RSA signing AK template — match README / scenario_24 / scenario_32 (:null fixes many TPMs).
	local sig_full="rsa2048:rsassa-${halg}:null"
	local sig_plain="rsa2048:rsassa-${halg}"
	local errf=.ak.err.log
	: >"${errf}"

	# Optional auth for tpm2_create/tpm2_load parent (-C ek.ctx); rare platforms need hierarchy/object password here.
	local _pa=()
	if [[ -n "${TPM2_SCENARIO_AK_PARENT_AUTH:-}" ]]; then
		_pa=(-P "${TPM2_SCENARIO_AK_PARENT_AUTH}")
	elif [[ -n "${TPM_ENDORSEMENT_AUTH:-}" ]]; then
		_pa=(-P "${TPM_ENDORSEMENT_AUTH}")
	fi

	# tpm2_retry_transient hides child stderr (2>/dev/null); keep AK errors for diagnostics.
	_retry_ak_cmd() {
		local tries=$1
		local label=$2
		shift 2
		local i
		for i in $(seq 1 "${tries}"); do
			if TPM2_SCENARIO_OOM_RETRY=0 "$@" 2>>"${errf}"; then
				return 0
			fi
			tpm2_flushcontext -s 2>/dev/null || true
			[[ "${tries}" -gt 1 ]] && log "retry ${label} (${i}/${tries})"
			sleep 1
		done
		return 1
	}

	# Prefer manual Create under EK first (tpm2_createak stderr was discarded — masks real TPM_RC_* failures).
	_try_ak_createloaded() {
		rm -f ak.ctx ak.pub ak.priv ak.name
		local _argv=(
			tpm2_create "${_pa[@]}" -C ek.ctx -g "${ak_g}" -G "${sig_full}"
			-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign"
			-c ak.ctx
		)
		if ! _retry_ak_cmd 2 "AK createloaded" "${_argv[@]}"; then
			return 1
		fi
		[[ -s ak.ctx ]] || return 1
		tpm2_readpublic -c ak.ctx -o ak.pub >/dev/null 2>&1 || true
		tpm2_readpublic -c ak.ctx -n ak.name >/dev/null 2>&1 || return 1
		[[ -s ak.pub && -s ak.name ]] || return 1
		return 0
	}
	if _try_ak_createloaded; then
		return 0
	fi

	_try_ak_create_load() {
		local scheme=$1
		rm -f ak.ctx ak.pub ak.priv ak.name
		local _argv=(
			tpm2_create "${_pa[@]}" -C ek.ctx -g "${ak_g}" -G "${scheme}"
			-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign"
			-u ak.pub -r ak.priv
		)
		if ! _retry_ak_cmd 2 "AK create (${scheme})" "${_argv[@]}"; then
			return 1
		fi
		[[ -s ak.pub && -s ak.priv ]] || return 1
		local _load=( tpm2_load "${_pa[@]}" -C ek.ctx -u ak.pub -r ak.priv -c ak.ctx )
		if ! _retry_ak_cmd 2 "AK load" "${_load[@]}"; then
			return 1
		fi
		[[ -s ak.ctx ]] || return 1
		tpm2_readpublic -c ak.ctx -o ak.pub >/dev/null 2>&1 || true
		tpm2_readpublic -c ak.ctx -n ak.name >/dev/null 2>&1 || return 1
		[[ -s ak.name ]] || return 1
		return 0
	}
	if _try_ak_create_load "${sig_full}"; then
		return 0
	fi
	if _try_ak_create_load "${sig_plain}"; then
		return 0
	fi

	if command -v tpm2_createak >/dev/null 2>&1; then
		if TPM2_SCENARIO_OOM_RETRY=0 tpm2_createak -C e "${_ENDORSE[@]}" -c ak.ctx -G rsa2048 -g "${createak_halg}" \
			-s rsassa -u ak.pub -n ak.name 2>>"${errf}" \
			&& [[ -s ak.pub && -s ak.name ]]; then
			return 0
		fi
		if TPM2_SCENARIO_OOM_RETRY=0 tpm2_createak -C e -c ak.ctx -G rsa2048 -g "${createak_halg}" \
			-s rsassa -u ak.pub -n ak.name 2>>"${errf}" \
			&& [[ -s ak.pub && -s ak.name ]]; then
			return 0
		fi
		if TPM2_SCENARIO_OOM_RETRY=0 tpm2_createak -C e "${_ENDORSE[@]}" -c ak.ctx -G rsa2048 -g "${createak_halg}" \
			-u ak.pub -n ak.name 2>>"${errf}" \
			&& [[ -s ak.pub && -s ak.name ]]; then
			return 0
		fi
		if TPM2_SCENARIO_OOM_RETRY=0 tpm2_createak -C e "${_ENDORSE[@]}" -c ak.ctx -G rsa -g "${createak_halg}" \
			-s rsassa -u ak.pub -n ak.name 2>>"${errf}" \
			&& [[ -s ak.pub && -s ak.name ]]; then
			return 0
		fi
	fi

	# Some fTPMs refuse TPM2_Create under EK. EK + Owner primary + AK often exceeds transient slots (0x902):
	# context-save EK, flush it from TPM, build Owner+AK, then context-load EK back.
	_reload_ek_from_saved() {
		[[ -f ek.saved ]] || return 1
		tpm2_contextload -i ek.saved -c ek.ctx 2>>"${errf}" && [[ -s ek.ctx ]] && return 0
		tpm2_contextload -c ek.saved -o ek.ctx 2>>"${errf}" && [[ -s ek.ctx ]] && return 0
		tpm2_contextload -c ek.ctx ek.saved 2>>"${errf}" && [[ -s ek.ctx ]] && return 0
		return 1
	}
	_try_ak_under_owner_primary() {
		rm -f shoprim.ctx ak.ctx ak.pub ak.priv ak.name ek.saved
		local stashed=0
		if command -v tpm2_contextsave >/dev/null 2>&1 && command -v tpm2_contextload >/dev/null 2>&1; then
			if tpm2_contextsave -c ek.ctx -o ek.saved 2>>"${errf}" || tpm2_contextsave -c ek.ctx ek.saved 2>>"${errf}"; then
				tpm2_flushcontext ek.ctx 2>>"${errf}" || true
				rm -f ek.ctx
				stashed=1
			fi
		else
			log "WARN: tpm2_contextsave/load missing; Owner AK path may fail with 0x902 (EK+Owner+AK)" >>"${errf}"
		fi

		if ! TPM2_SCENARIO_OOM_RETRY=0 tpm2_createprimary -C o "${_OWNER[@]}" -c shoprim.ctx \
			-g "${halg}" -G rsa2048 \
			-a "restricted|decrypt|fixedtpm|fixedparent|sensitivedataorigin|userwithauth" 2>>"${errf}"; then
			if [[ "${stashed}" -eq 1 ]]; then
				_reload_ek_from_saved || true
			fi
			return 1
		fi

		local _cl=(
			tpm2_create -C shoprim.ctx -g "${ak_g}" -G "${sig_full}"
			-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign"
			-c ak.ctx
		)
		if _retry_ak_cmd 2 "AK createloaded (owner parent)" "${_cl[@]}" && [[ -s ak.ctx ]]; then
			tpm2_readpublic -c ak.ctx -o ak.pub >/dev/null 2>&1 || true
			tpm2_readpublic -c ak.ctx -n ak.name >/dev/null 2>&1 || {
				[[ "${stashed}" -eq 1 ]] && _reload_ek_from_saved || true
				return 1
			}
			if [[ -s ak.pub && -s ak.name ]]; then
				# Do not flush shoprim — AK is its descendant. Reload stashed EK only (peak slots: shoprim+ak+ek).
				if [[ "${stashed}" -eq 1 ]] && ! _reload_ek_from_saved; then
					log "ERROR: contextload EK after Owner AK failed" >>"${errf}"
					return 1
				fi
				log "NOTE: AK created under Owner storage primary (EK-child path unavailable on this TPM)"
				return 0
			fi
		fi

		rm -f ak.ctx ak.pub ak.priv ak.name
		local _argv=(
			tpm2_create -C shoprim.ctx -g "${ak_g}" -G "${sig_full}"
			-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign"
			-u ak.pub -r ak.priv
		)
		if ! _retry_ak_cmd 2 "AK create (owner parent)" "${_argv[@]}"; then
			[[ "${stashed}" -eq 1 ]] && _reload_ek_from_saved || true
			return 1
		fi
		[[ -s ak.pub && -s ak.priv ]] || {
			[[ "${stashed}" -eq 1 ]] && _reload_ek_from_saved || true
			return 1
		}
		local _oload=( tpm2_load -C shoprim.ctx -u ak.pub -r ak.priv -c ak.ctx )
		if ! _retry_ak_cmd 2 "AK load (owner parent)" "${_oload[@]}"; then
			[[ "${stashed}" -eq 1 ]] && _reload_ek_from_saved || true
			return 1
		fi
		[[ -s ak.ctx ]] || {
			[[ "${stashed}" -eq 1 ]] && _reload_ek_from_saved || true
			return 1
		}
		tpm2_readpublic -c ak.ctx -o ak.pub >/dev/null 2>&1 || true
		tpm2_readpublic -c ak.ctx -n ak.name >/dev/null 2>&1 || {
			[[ "${stashed}" -eq 1 ]] && _reload_ek_from_saved || true
			return 1
		}
		[[ -s ak.name ]] || {
			[[ "${stashed}" -eq 1 ]] && _reload_ek_from_saved || true
			return 1
		}
		if [[ "${stashed}" -eq 1 ]] && ! _reload_ek_from_saved; then
			log "ERROR: contextload EK after Owner AK failed" >>"${errf}"
			return 1
		fi
		log "NOTE: AK created under Owner storage primary (EK-child path unavailable on this TPM)"
		return 0
	}
	if _try_ak_under_owner_primary; then
		return 0
	fi

	if [[ -s "${errf}" ]]; then
		log "WARN: AK provisioning stderr (head — tpm2_create / load failures often appear here):"
		head -n 40 "${errf}" | sed 's/^/  /' || true
		log "WARN: AK provisioning stderr (tail — tpm2_createak / ESYS session):"
		tail -n 24 "${errf}" | sed 's/^/  /' || true
	fi
	return 1
}

log "== create EK + AK =="
# One outer retry unit: tight TPMs return 0x902 on the 2nd/3rd Create. Retrying "AK only" leaves a stale
# ek.ctx if something flushed transients. Each round: flush, fresh EK, then AK.
_provision_ek_ak() {
	rm -f ek.ctx ek.pub ak.ctx ak.pub ak.priv ak.name
	tpm2_flushcontext -t 2>/dev/null || true
	tpm2_flushcontext -s 2>/dev/null || true
	TPM2_SCENARIO_OOM_RETRY=0 _create_ek_compat || return 1
	TPM2_SCENARIO_OOM_RETRY=0 _create_ak_compat || return 1
	[[ -s ek.pub && -s ak.name ]] || return 1
	return 0
}
tpm2_retry_transient 5 "provision EK+AK" _provision_ek_ak || die "unable to create EK+AK (see .ak.err.log in workdir; Owner AK fallback needs TPM_OWNER_AUTH; try TPM2_SCENARIO_AK_PARENT_AUTH / TPM_ENDORSEMENT_AUTH)"

[[ -s ek.pub ]] || die "missing ek.pub"
[[ -s ak.name ]] || die "missing ak.name"

# Re-read AK TPM2B_NAME so makecredential matches ActivateCredential (sha512 names are longer than sha256).
tpm2_readpublic -c ak.ctx -n ak.name >/dev/null 2>&1 || true
[[ -s ak.name ]] || die "missing ak.name after tpm2_readpublic -n"

log "== makecredential -> activatecredential =="
printf 'scen29-credential' > secret.dat
# tpm2_makecredential(1): with -G, -u is PEM + TCG EK profile; raw TPM2B_PUBLIC from readpublic often fails without -G.
# For sha384/sha512 scenario hash, host-side TCTI=none can still produce blobs that ActivateCredential rejects (0x2C4);
# try real TPM TCTI first, then none (upstream default avoids tpmrm flakes on some hosts).
_do_makecredential() {
	local errf=.mkcred.err.log
	: >"${errf}"
	rm -f ek.pem mkcred.bin
	tpm2_readpublic -c ek.ctx -o ek.pem -f pem >/dev/null 2>&1 || true

	_mc() {
		TPM2TOOLS_TCTI="${1:-}" tpm2_makecredential "${@:2}" 2>>"${errf}"
	}

	local tcti="${TPM2TOOLS_TCTI:-}"
	local prefer_hw=0
	case "${TPM2_SCENARIO_HASH_ALG:-sha256}" in
	sha384 | sha512) prefer_hw=1 ;;
	esac

	local nh=""
	nh="$(xxd -p ak.name 2>/dev/null | tr -d '\n\r ')" || nh=""

	if [[ "${prefer_hw}" -eq 1 && -n "${tcti}" ]]; then
		if _mc "${tcti}" -u ek.pub -s secret.dat -n ak.name -o mkcred.bin; then
			return 0
		fi
		if [[ -s ek.pem ]] && _mc "${tcti}" -u ek.pem -G rsa -s secret.dat -n ak.name -o mkcred.bin; then
			return 0
		fi
		if [[ -n "${nh}" && -s ek.pem ]] && _mc "${tcti}" -u ek.pem -G rsa -s secret.dat -n "${nh}" -o mkcred.bin; then
			return 0
		fi
	fi

	if [[ -s ek.pem ]] && _mc none -u ek.pem -G rsa -s secret.dat -n ak.name -o mkcred.bin; then
		return 0
	fi
	if _mc none -u ek.pub -s secret.dat -n ak.name -o mkcred.bin; then
		return 0
	fi
	if [[ -n "${tcti}" ]]; then
		if [[ -s ek.pem ]] && _mc "${tcti}" -u ek.pem -G rsa -s secret.dat -n ak.name -o mkcred.bin; then
			return 0
		fi
		if _mc "${tcti}" -u ek.pub -s secret.dat -n ak.name -o mkcred.bin; then
			return 0
		fi
	fi
	if [[ -n "${nh}" && -s ek.pem ]] && _mc none -u ek.pem -G rsa -s secret.dat -n "${nh}" -o mkcred.bin; then
		return 0
	fi
	return 1
}
tpm2_retry_transient 3 "makecredential" _do_makecredential || {
	[[ -s .mkcred.err.log ]] && { log "makecredential last error:"; sed 's/^/  /' .mkcred.err.log || true; }
	die "makecredential failed (need PEM EK + -G rsa for many tpm2-tools; try TPM2TOOLS_TCTI=none)"
}
[[ -s mkcred.bin ]] || die "makecredential output missing"

# tpm2_activatecredential(1) EXAMPLES: endorsement hierarchy auth via policy session + PolicySecret(-c e),
# then -P "session:..." on activatecredential. That path only matches an EK whose authPolicy includes that
# policy (e.g. TCG template). A plain tpm2_createprimary EK (no -L) has empty authPolicy — PolicySecret
# then fails with TPM_RC_POLICY (0xA9D). Try password/empty auth first, then PolicySecret.
_do_activatecredential() {
	local errf=.actcred.err.log
	: >"${errf}"
	rm -f actcred.out ac_sess.ctx

	_run_plain_activatecredential() {
		tpm2_flushcontext -s 2>/dev/null || true
		tpm2_activatecredential -c ak.ctx -C ek.ctx -i mkcred.bin -o actcred.out 2>>"${errf}" || return 1
		[[ -s actcred.out ]] || return 1
		return 0
	}

	_run_ac_with_endorse_policy() {
		rm -f ac_sess.ctx
		# Endorsement PolicySecret policy trees on real TPMs are built with SHA256 session digest in practice.
		# common.inc sets TPM2_SCENARIO_POLICY_HASH_ALG := TPM2_SCENARIO_HASH_ALG, so sha512 would wrongly use
		# a sha512 policy session here and PolicySecret fails (0xA9D). Override with TPM2_SCENARIO_29_ENDORSE_POLICY_HALG if needed.
		local pol_g="${TPM2_SCENARIO_29_ENDORSE_POLICY_HALG:-sha256}"
		case "${pol_g}" in
		sha256 | sha384 | sha512) ;;
		*) pol_g=sha256 ;;
		esac
		tpm2_startauthsession --policy-session -g "${pol_g}" -S ac_sess.ctx 2>>"${errf}" \
			|| tpm2_startauthsession -S ac_sess.ctx -g "${pol_g}" --policy-session 2>>"${errf}" \
			|| tpm2_startauthsession --policy-session -S ac_sess.ctx 2>>"${errf}" \
			|| return 1
		if [[ -n "${TPM_ENDORSEMENT_AUTH:-}" ]]; then
			tpm2_policysecret -S ac_sess.ctx -c e "${TPM_ENDORSEMENT_AUTH}" 2>>"${errf}" || {
				tpm2_flushcontext ac_sess.ctx 2>/dev/null || true
				return 1
			}
		else
			tpm2_policysecret -S ac_sess.ctx -c e 2>>"${errf}" || {
				tpm2_flushcontext ac_sess.ctx 2>/dev/null || true
				return 1
			}
		fi
		tpm2_activatecredential -c ak.ctx -C ek.ctx -i mkcred.bin -o actcred.out \
			-P "session:ac_sess.ctx" 2>>"${errf}" || {
			tpm2_flushcontext ac_sess.ctx 2>/dev/null || true
			rm -f ac_sess.ctx
			return 1
		}
		tpm2_flushcontext ac_sess.ctx 2>/dev/null || true
		rm -f ac_sess.ctx
		[[ -s actcred.out ]] || return 1
		return 0
	}

	# 1) EK from this script has empty authPolicy — plain activatecredential is the usual success path.
	if _run_plain_activatecredential; then
		return 0
	fi

	# 2) TCG-style EK with endorsement policy: PolicySecret on endorsement hierarchy.
	if command -v tpm2_policysecret >/dev/null 2>&1 && _run_ac_with_endorse_policy; then
		return 0
	fi

	# 3) Retry plain once (clear any stale policy session state after step 2).
	_run_plain_activatecredential || return 1
	return 0
}
tpm2_retry_transient 3 "activatecredential" _do_activatecredential || {
	[[ -s .actcred.err.log ]] && { log "activatecredential last error:"; sed 's/^/  /' .actcred.err.log || true; }
	die "activatecredential failed (see .actcred.err.log; Pi: EK/AK nameAlg sha256 for credential + try TPM makecredential first; TPM2_SCENARIO_29_EK_NAME_ALG / TPM2_SCENARIO_29_AK_NAME_ALG; TCG EK: TPM_ENDORSEMENT_AUTH)"
}
cmp -s secret.dat actcred.out || die "activatecredential output mismatch"

log "== PASS scenario_29 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
