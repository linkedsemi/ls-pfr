#!/usr/bin/env bash
# Generate fake fw.bin + manifest + RSA keypair + sha256 signature for fieldupgrade validate/apply demos.
#
# Prefer (no eval): TPM2_FIELDUPGRADE_DEMO_ASSETS=1 ./tpm2_scenario_fieldupgrade_validate.sh
#
# This script still supports:
#   eval "$(./tpm2_fieldupgrade_prepare_testdata.sh [--out DIR] [--current-version N] [--target-version M])"
#
# Logs go to stderr; stdout is only shell "export ..." lines safe for eval.
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUTDIR=""
CURRENT=100
TARGET=101

log() { printf '%s\n' "$*" >&2; }
die() { printf 'ERROR: %s\n' "$*" >&2; exit 1; }

while [[ $# -gt 0 ]]; do
	case "$1" in
	--out)
		[[ $# -ge 2 ]] || die "--out needs a directory"
		OUTDIR=$2
		shift 2
		;;
	--current-version)
		[[ $# -ge 2 ]] || die "--current-version needs an integer"
		CURRENT=$2
		shift 2
		;;
	--target-version)
		[[ $# -ge 2 ]] || die "--target-version needs an integer"
		TARGET=$2
		shift 2
		;;
	-h | --help)
		log "Usage: TPM2_FIELDUPGRADE_DEMO_ASSETS=1 ./tpm2_scenario_fieldupgrade_validate.sh   # simplest"
		log "   or: eval \"\$( ${HERE}/tpm2_fieldupgrade_prepare_testdata.sh [--out DIR] [--current-version N] [--target-version M] )\""
		log "  Default OUTDIR: mktemp under TMPDIR."
		exit 0
		;;
	*)
		die "unknown option: $1 (try --help)"
		;;
	esac
done

# shellcheck source=/dev/null
source "${HERE}/tpm2_fieldupgrade_demo_assets.inc.sh"

if [[ -z "${OUTDIR}" ]]; then
	OUTDIR="$(mktemp -d "${TMPDIR:-/tmp}/fu_test.XXXXXX")"
else
	mkdir -p "${OUTDIR}"
fi

fieldupgrade_write_demo_assets_to "${OUTDIR}" || die "openssl / write failed"

log "fieldupgrade demo assets: ${OUTDIR}"
log "  (private key: ${OUTDIR}/sign_priv.pem — demo only; do not use in production)"

printf 'export TPM2_FIELDUPGRADE_BUNDLE=%q\n' "${OUTDIR}/fw.bin"
printf 'export TPM2_FIELDUPGRADE_MANIFEST=%q\n' "${OUTDIR}/manifest.json"
printf 'export TPM2_FIELDUPGRADE_SIGNATURE=%q\n' "${OUTDIR}/fw.sig"
printf 'export TPM2_FIELDUPGRADE_PUBKEY=%q\n' "${OUTDIR}/pub.pem"
printf 'export TPM2_FIELDUPGRADE_CURRENT_VERSION=%q\n' "${CURRENT}"
printf 'export TPM2_FIELDUPGRADE_TARGET_VERSION=%q\n' "${TARGET}"

exit 0
