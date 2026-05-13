#!/usr/bin/env bash
# Business: certifycreation + partial X509 helper (tpm2_certifyX509certutil) + optional TPM certifyx509 wrapper.
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "${HERE}/tpm2_scenario_common.inc.sh"
scenario_begin
pick_tcti
require_tpm2_tools
scenario_owner_init

command -v tpm2_certifycreation >/dev/null 2>&1 || {
	log "SKIP: tpm2_certifycreation not in PATH"
	trap - EXIT
	rm -rf "${WORKDIR}"
	exit 0
}

# tpm2_certifycreation(1) current: -o/--signature = signature out, --attestation = attest blob, -s/--scheme = e.g. rsassa.
# Older tools used -o for attestation and -s for signature — that maps "cc.sig" as scheme → Unknown signing scheme.
halg="${TPM2_SCENARIO_HASH_ALG:-sha256}"
case "${halg}" in
sha256 | sha384 | sha512) ;;
*) halg=sha256 ;;
esac

log "== create signer AK and child object with creation data =="
tpm2_createprimary -C o "${_OWNER[@]}" -c prim.ctx -g "${halg}" -G rsa2048
tpm2_create -C prim.ctx -g "${halg}" \
	-G "rsa2048:rsassa-${halg}:null" \
	-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|restricted|sign" \
	-u ak.pub -r ak.priv
tpm2_load -C prim.ctx -u ak.pub -r ak.priv -c ak.ctx

# tpm2_create(1): -d / --creation-hash = digest file for certifycreation; --creation-data = creation blob;
# -c / --key-context enables CreateLoaded — do NOT use -c for the hash path (breaks creation outputs).
_create_child_with_creation_artifacts() {
	if tpm2_create -C prim.ctx -g "${halg}" -G rsa2048 \
		-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|decrypt|sign" \
		-u obj.pub -r obj.priv \
		--creation-data=creation.data -t creation.ticket -d creation.hash; then
		return 0
	fi
	tpm2_create -C prim.ctx -g "${halg}" -G rsa2048 \
		-a "fixedtpm|fixedparent|sensitivedataorigin|userwithauth|decrypt|sign" \
		-u obj.pub -r obj.priv \
		--creation-data creation.data -t creation.ticket -d creation.hash
}
_create_child_with_creation_artifacts || die "tpm2_create (child + creation hash/ticket/data) failed"
[[ -s creation.hash && -s creation.ticket ]] || die "creation.hash or creation.ticket missing after tpm2_create"
tpm2_load -C prim.ctx -u obj.pub -r obj.priv -c obj.ctx

log "== certifycreation =="
_certifycreation_run() {
	local errf=cc.err.log
	: >"${errf}"
	# tpm2_certifycreation: -o = signature file, --attestation = attest blob, -s = scheme (e.g. rsassa).
	_try() {
		tpm2_certifycreation -C ak.ctx -c obj.ctx -d creation.hash -t creation.ticket \
			-g "${halg}" "$@" 2>>"${errf}"
	}
	if _try -o cc.sig --attestation=cc.attest -s rsassa; then return 0; fi
	if _try -o cc.sig --attestation cc.attest -s rsassa; then return 0; fi
	if _try -o cc.sig --attestation cc.attest; then return 0; fi
	log "WARN: tpm2_certifycreation failed; stderr tail (${WORKDIR}/${errf}):"
	tail -n 30 "${errf}" | sed 's/^/  /' || true
	return 1
}
_certifycreation_run || die "tpm2_certifycreation failed"
[[ -s cc.attest && -s cc.sig ]] || die "certifycreation output missing"

log "== certify X509 helpers (partial cert + optional TPM wrapper) =="
# Most distros do NOT ship tpm2_certifyx509; upstream provides tpm2_certifyX509certutil(1) for the
# partialCertificate blob used with TPM2_CertifyX509 (host-side, no TPM call).
_certifyx509_certutil() {
	local cu out="${TPM2_SCENARIO_PARTIAL_X509_OUT:-scen32_partial_x509.der}"
	for cu in tpm2_certifyX509certutil tpm2-certifyX509certutil; do
		if command -v "${cu}" >/dev/null 2>&1; then
			rm -f "${out}"
			if "${cu}" -o "${out}" \
				${TPM2_SCENARIO_PARTIAL_X509_DAYS:+-d "${TPM2_SCENARIO_PARTIAL_X509_DAYS}"} \
				${TPM2_SCENARIO_PARTIAL_X509_SUBJECT:+-s "${TPM2_SCENARIO_PARTIAL_X509_SUBJECT}"} \
				${TPM2_SCENARIO_PARTIAL_X509_ISSUER:+-i "${TPM2_SCENARIO_PARTIAL_X509_ISSUER}"}; then
				[[ -s "${out}" ]] || return 1
				log "NOTE: wrote partial X.509 input ${WORKDIR}/${out} via ${cu} (see tpm2_certifyX509certutil(1))"
				return 0
			fi
			return 1
		fi
	done
	return 1
}

_certifyx509_tpm_try() {
	local cmd=$1
	if "${cmd}" -C ak.ctx -c obj.ctx -g "${halg}" -o x509.sig --attestation=x509.out -s rsassa 2>/dev/null; then
		return 0
	fi
	if "${cmd}" -C ak.ctx -c obj.ctx -g "${halg}" -o x509.sig --attestation x509.out -s rsassa 2>/dev/null; then
		return 0
	fi
	if "${cmd}" -C ak.ctx -c obj.ctx -g "${halg}" -o x509.sig --attestation x509.out 2>/dev/null; then
		return 0
	fi
	"${cmd}" -C ak.ctx -c obj.ctx -g "${halg}" -o x509.out -s x509.sig 2>/dev/null
}

if [[ "${TPM2_SCENARIO_SKIP_CERTIFYX509_BLOCK:-0}" == 1 ]]; then
	log "SKIP certify X509 block (TPM2_SCENARIO_SKIP_CERTIFYX509_BLOCK=1)"
else
	_cu_ok=0
	if _certifyx509_certutil; then
		_cu_ok=1
	fi
	_tpm_ok=0
	if command -v tpm2_certifyX509 >/dev/null 2>&1; then
		_certifyx509_tpm_try tpm2_certifyX509 && _tpm_ok=1 || true
	elif command -v tpm2_certifyx509 >/dev/null 2>&1; then
		_certifyx509_tpm_try tpm2_certifyx509 && _tpm_ok=1 || true
	fi
	if [[ "${_tpm_ok}" -eq 1 ]]; then
		log "NOTE: TPM certifyx509-style wrapper produced x509.out / x509.sig"
	elif [[ "${_cu_ok}" -eq 1 ]]; then
		log "NOTE: TPM wrapper tpm2_certify[xX]509 not found — only partial cert helper ran (normal on Debian/Ubuntu tpm2-tools)"
	else
		msg="no tpm2_certifyX509certutil and no tpm2_certify[xX]509 in PATH (install recent tpm2-tools, or build from tpm2-software/tpm2-tools)"
		if [[ "${TPM2_SCENARIO_REQUIRE_CERTIFYX509_HELPER:-0}" == 1 ]]; then
			die "${msg}; set TPM2_SCENARIO_REQUIRE_CERTIFYX509_HELPER=0 to allow certifycreation-only pass"
		fi
		log "WARN: ${msg}"
	fi
fi

log "== PASS scenario_32 =="
trap - EXIT
rm -rf "${WORKDIR}"
exit 0
