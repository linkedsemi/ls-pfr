#!/bin/bash
set -e

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
KEY_DIR="${SCRIPT_DIR}/../.."
OUT_DIR="${SCRIPT_DIR}/../bin"
PROFILE_TAG="key2_svn2"

ensure_key_link() {
    dst="$1"
    shift
    if [ -f "${SCRIPT_DIR}/${dst}" ]; then
        return 0
    fi
    for src in "$@"; do
        if [ -f "${KEY_DIR}/${src}" ]; then
            ln -sf "${KEY_DIR}/${src}" "${SCRIPT_DIR}/${dst}"
            echo "Link key: ${dst} -> ${KEY_DIR}/${src}"
            return 0
        fi
    done
    echo "Missing key file for ${dst}. Tried: $*"
    exit 1
}

# Input setting
PLATFORM_NAME="plta"
BIOS_ACTIVE_IMAGE="$1"
if ! test -f "${BIOS_ACTIVE_IMAGE}"; then
    echo "Invalid BIOS active image: $1"
    exit 1
fi
mkdir -p "${OUT_DIR}"

# Ensure key file names referenced by XML exist in current directory.
ensure_key_link "rk_pub.pem" "rk_pub.pem"
ensure_key_link "rk_prv.pem" "rk_prv.pem"
ensure_key_link "csk_pub.pem" "csk_pub.pem"
ensure_key_link "csk_prv.pem" "csk_prv.pem"
ensure_key_link "rk384_pub.pem" "rk384_pub.pem"
ensure_key_link "rk384_prv.pem" "rk384_prv.pem"
ensure_key_link "csk384_pub.pem" "csk384_pub.pem"
ensure_key_link "csk384_prv.pem" "csk384_prv.pem"
# Also cover XMLs that directly reference numbered key names.
ensure_key_link "csk384_pub1.pem" "csk384_pub1.pem"
ensure_key_link "csk384_prv1.pem" "csk384_prv1.pem"
ensure_key_link "csk384_pub2.pem" "csk384_pub2.pem"
ensure_key_link "csk384_prv2.pem" "csk384_prv2.pem"

# 1 = SHA256
# 2 = SHA384
PFR_SHA="$2"
if test "x${PFR_SHA}" = "x1"; then
    echo "SHA256..."
    PFM_CONFIG_XML="${PLATFORM_NAME}_bios_pfm_config_secp256r1.xml"
    BIOS_CONFIG_XML="${PLATFORM_NAME}_bios_config_secp256r1.xml"
elif test "x${PFR_SHA}" = "x2"; then
    echo "SHA384..."
    PFM_CONFIG_XML="${PLATFORM_NAME}_bios_pfm_config_secp384r1_key_2.xml"
    BIOS_CONFIG_XML="${PLATFORM_NAME}_bios_config_secp384r1_key_2.xml"
else
    echo "Invalid hash algorithm:${PFR_SHA}"
    echo "Only support 1:sha256 and 2:sha384"
    exit 1
fi

# PFM setting
PFR_SVN="2"
PFR_BKC_VER="1"
PFR_BUILD_VER_MAJ="3"
PFR_BUILD_VER_MIN="0"
PFR_BUILD_NUM="787788"
PFM_JSON_FILE="${PLATFORM_NAME}_bios_pfm.json"
PFM_UNSIGNED_BIN="${OUT_DIR}/${PLATFORM_NAME}_${PROFILE_TAG}_pfm_unsigned.bin"
PFM_SIGNED_BIN="${OUT_DIR}/${PLATFORM_NAME}_${PROFILE_TAG}_pfm_signed.bin"

# Image setting
BIOS_IMAGE_TEMP="${OUT_DIR}/${PLATFORM_NAME}_${PROFILE_TAG}_temp.bin"
BIOS_PFR_IMAGE="${OUT_DIR}/${PLATFORM_NAME}_${PROFILE_TAG}_production.bin"
# Size unit kb
PFR_IMAGE_SIZE="1024"
PFR_RECOVERY_OFFSET="672"
PFR_PFM_OFFSET="992"

# Update capsule setting
BIOS_UPDATE_CAPSULE="${OUT_DIR}/${PLATFORM_NAME}_${PROFILE_TAG}_upgrade_unsigned.bin"
BIOS_PBC_BIN="${OUT_DIR}/${PLATFORM_NAME}_${PROFILE_TAG}_pbc.bin"
BIOS_COMPRESSED_BIN="${OUT_DIR}/${PLATFORM_NAME}_${PROFILE_TAG}_bios_compressed.bin"
BIOS_SIGNED_UPDATE_CAPSULE="${OUT_DIR}/${PLATFORM_NAME}_${PROFILE_TAG}_upgrade.bin"
BIOS_SIGNED_UPDATE_CAPSULE_LINK="${OUT_DIR}/${PLATFORM_NAME}_${PROFILE_TAG}_upgrade_latest.bin"
SIGN_TOOL="$(command -v intel-pfr-signing-utility)"

if [ -z "${SIGN_TOOL}" ]; then
    echo "Cannot find intel-pfr-signing-utility in PATH"
    exit 1
fi

mk_empty_image() {
    image_dst="$1"
    image_size_kb=$2
    dd if=/dev/zero bs=1k count=$image_size_kb \
        | tr '\000' '\377' > $image_dst
}

rm -f "${BIOS_IMAGE_TEMP}" "${BIOS_PFR_IMAGE}" \
      "${PFM_UNSIGNED_BIN}" "${PFM_SIGNED_BIN}" \
      "${BIOS_UPDATE_CAPSULE}" "${BIOS_PBC_BIN}" "${BIOS_COMPRESSED_BIN}" \
      "${BIOS_SIGNED_UPDATE_CAPSULE}" "${BIOS_SIGNED_UPDATE_CAPSULE_LINK}" \
      "${PLATFORM_NAME}-pfm.bin" "${PLATFORM_NAME}-pbc.bin" "${PLATFORM_NAME}-bmc_compressed.bin"

# Generate the unsigned PFM from the BIOS active image
echo "Generate the unsigned PFM from the ${BIOS_ACTIVE_IMAGE} image..."

# Assemble the flash image
mk_empty_image ${BIOS_IMAGE_TEMP} ${PFR_IMAGE_SIZE}
dd bs=1k conv=notrunc seek=0 \
    if=${BIOS_ACTIVE_IMAGE}\
    of=${BIOS_IMAGE_TEMP}

python3 pfr_image.py \
    -m ${PFM_JSON_FILE} \
    -p ${PLATFORM_NAME} \
    -i ${BIOS_IMAGE_TEMP} \
    -j ${PFR_BUILD_VER_MAJ} \
    -n ${PFR_BUILD_VER_MIN} \
    -b ${PFR_BUILD_NUM} \
    -v ${PFR_BKC_VER} \
    -s ${PFR_SVN} \
    -a ${PFR_SHA} \
    -o ${BIOS_PFR_IMAGE}

if [ $? -ne 0 ]; then
    echo "!!!Generate the unsigned PFM failed.!!!"
    exit 1
fi

mv "${PLATFORM_NAME}-pfm.bin" "${PFM_UNSIGNED_BIN}"
mv "${PLATFORM_NAME}-pbc.bin" "${BIOS_PBC_BIN}"
mv "${PLATFORM_NAME}-bmc_compressed.bin" "${BIOS_COMPRESSED_BIN}"

# Sign the PFM
echo "Sign the PFM..."
"${SIGN_TOOL}" -c ${PFM_CONFIG_XML} -o ${PFM_SIGNED_BIN} ${PFM_UNSIGNED_BIN} -v
if [ $? -ne 0 ]; then
    echo "!!!Sign the PFM failed.!!!"
    exit 1
fi

# Verify the PFM
echo "Verify the PFM.."
"${SIGN_TOOL}" -p ${PFM_SIGNED_BIN} -c ${PFM_CONFIG_XML}
if [ $("${SIGN_TOOL}" -p ${PFM_SIGNED_BIN} -c ${PFM_CONFIG_XML} 2>&1 | grep "ERR" | wc -c) -gt 0 ]; then
    echo  "!!!Verify the PFM failed.!!!"
    exit 1
fi

# Add the signed PFM to the BIOS full ROM image at the PFM offset
echo "Add the signed PFM to the BIOS full ROM image at the offset: ${PFR_PFM_OFFSET}kb"
dd bs=1k conv=notrunc seek=${PFR_PFM_OFFSET} \
  if=${PFM_SIGNED_BIN} \
  of=${BIOS_PFR_IMAGE}

# Create the unsigned BIOS image update capsule
# append with 1. pfm_signed, 2. pbc, 3. bios compressed
echo "Create the unsigned BIOS image update capsule..."
echo "append with 1:${PFM_SIGNED_BIN}, 2:${BIOS_PBC_BIN}, 3:${BIOS_COMPRESSED_BIN}"
dd if=${PFM_SIGNED_BIN} bs=1k >> ${BIOS_UPDATE_CAPSULE}
dd if=${BIOS_PBC_BIN} bs=1k >> ${BIOS_UPDATE_CAPSULE}
dd if=${BIOS_COMPRESSED_BIN} bs=1k >> ${BIOS_UPDATE_CAPSULE}

# Sign the BIOS update capsule
echo "Sign the BIOS update capsule..."
"${SIGN_TOOL}" -c ${BIOS_CONFIG_XML} -o ${BIOS_SIGNED_UPDATE_CAPSULE} ${BIOS_UPDATE_CAPSULE} -v
if [ $? -ne 0 ]; then
    echo "!!!Sign the BIOS update capsule failed.!!!"
    exit 1
fi

# Verify the update capsule
echo "Verify the update capsule.."
"${SIGN_TOOL}" -p ${BIOS_SIGNED_UPDATE_CAPSULE} -c ${BIOS_CONFIG_XML}
if [ $("${SIGN_TOOL}" -p ${BIOS_SIGNED_UPDATE_CAPSULE} -c ${BIOS_CONFIG_XML} 2>&1 | grep "ERR" | wc -c) -gt 0 ]; then
    echo  "!!!Verify the update capsule failed.!!!"
    exit 1
fi

ln -sf "$(basename "${BIOS_SIGNED_UPDATE_CAPSULE}")" "${BIOS_SIGNED_UPDATE_CAPSULE_LINK}"

# Add the signed BIOS update capsule to the BIOS full ROM image at the Recovery offset
echo "Add the signed BIOS update capsule to the BIOS full ROM image at the Recovery offset: ${PFR_RECOVERY_OFFSET}kb"
dd bs=1k conv=notrunc seek=${PFR_RECOVERY_OFFSET} \
  if=${BIOS_SIGNED_UPDATE_CAPSULE} \
  of=${BIOS_PFR_IMAGE}

echo "Successfully create production image: ${BIOS_PFR_IMAGE}"
echo "Successfully create upgrade image: ${BIOS_SIGNED_UPDATE_CAPSULE}"
