# tpm2_fieldupgrade_demo_assets.inc.sh — demo bundle for fieldupgrade validate/apply (source only).
# When TPM2_FIELDUPGRADE_DEMO_ASSETS=1, validate/apply write files under ${WORKDIR}/fieldupgrade_demo
# and set TPM2_FIELDUPGRADE_{BUNDLE,MANIFEST,SIGNATURE,PUBKEY}. If current/target are both 0, set 100/101.

fieldupgrade_write_demo_assets_to() {
	local d=$1
	[[ -n "${d}" ]] || return 1
	mkdir -p "${d}"
	command -v openssl >/dev/null 2>&1 || return 1
	printf 'fake-fw-payload\n' >"${d}/fw.bin"
	printf '%s\n' '{"info":"demo manifest; validate/apply scripts do not parse JSON."}' >"${d}/manifest.json"
	openssl genrsa -out "${d}/sign_priv.pem" 2048 >/dev/null 2>&1
	openssl rsa -in "${d}/sign_priv.pem" -pubout -out "${d}/pub.pem" >/dev/null 2>&1
	openssl dgst -sha256 -sign "${d}/sign_priv.pem" -out "${d}/fw.sig" "${d}/fw.bin"
}

fieldupgrade_export_paths_from_dir() {
	local d=$1
	export TPM2_FIELDUPGRADE_BUNDLE="${d}/fw.bin"
	export TPM2_FIELDUPGRADE_MANIFEST="${d}/manifest.json"
	export TPM2_FIELDUPGRADE_SIGNATURE="${d}/fw.sig"
	export TPM2_FIELDUPGRADE_PUBKEY="${d}/pub.pem"
}

_fieldupgrade_maybe_install_demo_assets() {
	case "${TPM2_FIELDUPGRADE_DEMO_ASSETS:-}" in
	1 | yes | true | YES | TRUE) ;;
	*) return 0 ;;
	esac
	[[ -n "${WORKDIR:-}" ]] || {
		printf 'ERROR: TPM2_FIELDUPGRADE_DEMO_ASSETS requires WORKDIR (scenario_begin)\n' >&2
		return 1
	}
	local d="${WORKDIR}/fieldupgrade_demo"
	fieldupgrade_write_demo_assets_to "${d}" || {
		printf 'ERROR: demo asset generation failed (need openssl)\n' >&2
		return 1
	}
	fieldupgrade_export_paths_from_dir "${d}"
	if [[ "${TPM2_FIELDUPGRADE_CURRENT_VERSION:-0}" -eq 0 && "${TPM2_FIELDUPGRADE_TARGET_VERSION:-0}" -eq 0 ]]; then
		export TPM2_FIELDUPGRADE_CURRENT_VERSION=100
		export TPM2_FIELDUPGRADE_TARGET_VERSION=101
	fi
	if type log >/dev/null 2>&1; then
		log "NOTE: TPM2_FIELDUPGRADE_DEMO_ASSETS=1 — demo bundle under ${d} (not for production)"
	else
		printf 'NOTE: TPM2_FIELDUPGRADE_DEMO_ASSETS=1 — demo bundle under %s\n' "${d}" >&2
	fi
}
