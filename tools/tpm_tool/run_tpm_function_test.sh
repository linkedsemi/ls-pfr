#!/usr/bin/env bash

set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORKDIR="${SCRIPT_DIR}/.tpm_test_work"
LOG_DIR="${WORKDIR}/logs"

USE_SUDO=0
RUN_NV_TESTS=1
RUN_PERSISTENT_TESTS=1
RUN_EXTENDED=1
TPM_HANDLE="0x81010020"
TPM_NV_INDEX="0x1500016"
TCTI_ARGS=()

PASS_COUNT=0
FAIL_COUNT=0
SKIP_COUNT=0
SOFT_FAIL_COUNT=0

usage() {
    cat <<'EOF'
Usage:
  ./run_tpm_function_test.sh [options]

Options:
  --sudo                 Run all tpm2-tools commands with sudo.
  --no-nv                Skip NV define/write/read/undefine tests.
  --no-persistent        Skip persistent handle tests.
  --no-extended          Skip optional probes (extra getcap, ECC, HMAC, quote, etc.).
  --persistent HANDLE    Override persistent handle. Default: 0x81010020
  --nv-index INDEX       Override NV index. Default: 0x1500016
  --tcti NAME:CONF       Pass explicit TCTI to all commands.
  -h, --help             Show this help.

Notes:
  1. Core checks (RSA/AES/sign + optional NV/persistent) increment hard FAIL on failure.
  2. Extended probes (more getcap, readclock, ECC, HMAC, quote, …) are best-effort;
     failures only increment soft_fail and do not fail the script exit code.
  3. It creates temporary primary, RSA/ECC/HMAC/signing/AES child keys as needed.
  4. It cleans up transient and persistent objects that it creates.
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --sudo)
            USE_SUDO=1
            ;;
        --no-nv)
            RUN_NV_TESTS=0
            ;;
        --no-persistent)
            RUN_PERSISTENT_TESTS=0
            ;;
        --no-extended)
            RUN_EXTENDED=0
            ;;
        --persistent)
            shift
            TPM_HANDLE="${1:-}"
            ;;
        --nv-index)
            shift
            TPM_NV_INDEX="${1:-}"
            ;;
        --tcti)
            shift
            TCTI_ARGS=(--tcti "${1:-}")
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            usage
            exit 1
            ;;
    esac
    shift
done

SUDO=""
if [[ "${USE_SUDO}" -eq 1 ]]; then
    SUDO="sudo"
fi

mkdir -p "${LOG_DIR}"

tpm_run() {
    local tool="$1"
    shift

    if [[ -n "${SUDO}" ]]; then
        sudo "${tool}" "${TCTI_ARGS[@]}" "$@"
    else
        "${tool}" "${TCTI_ARGS[@]}" "$@"
    fi
}

run_cmd() {
    local name="$1"
    shift
    local logfile="${LOG_DIR}/${name}.log"

    echo
    echo "==== ${name} (required) ===="
    if [[ -n "${SUDO}" ]]; then
        echo "+ sudo $* ${TCTI_ARGS[*]}"
    else
        echo "+ $* ${TCTI_ARGS[*]}"
    fi

    if tpm_run "$@" >"${logfile}" 2>&1; then
        echo "PASS ${name}"
        PASS_COUNT=$((PASS_COUNT + 1))
        return 0
    fi

    echo "FAIL ${name}"
    sed 's/^/  | /' "${logfile}"
    FAIL_COUNT=$((FAIL_COUNT + 1))
    return 1
}

# Best-effort: does not affect script exit code; counted in soft_fail.
run_soft() {
    local name="$1"
    shift
    local logfile="${LOG_DIR}/${name}.log"

    echo
    echo "==== ${name} (optional) ===="
    if [[ -n "${SUDO}" ]]; then
        echo "+ sudo $* ${TCTI_ARGS[*]}"
    else
        echo "+ $* ${TCTI_ARGS[*]}"
    fi

    if tpm_run "$@" >"${logfile}" 2>&1; then
        echo "PASS ${name}"
        PASS_COUNT=$((PASS_COUNT + 1))
        return 0
    fi

    echo "SOFT-FAIL ${name}"
    sed 's/^/  | /' "${logfile}"
    SOFT_FAIL_COUNT=$((SOFT_FAIL_COUNT + 1))
    return 0
}

record_skip() {
    echo
    echo "==== $1 ===="
    echo "SKIP $1: $2"
    SKIP_COUNT=$((SKIP_COUNT + 1))
}

require_tools() {
    local missing=0
    local tool
    for tool in \
        tpm2_createprimary \
        tpm2_create \
        tpm2_load \
        tpm2_rsaencrypt \
        tpm2_rsadecrypt \
        tpm2_sign \
        tpm2_verifysignature \
        tpm2_encryptdecrypt \
        tpm2_readpublic \
        tpm2_flushcontext; do
        if ! command -v "${tool}" >/dev/null 2>&1; then
            echo "Missing required tool: ${tool}" >&2
            missing=1
        fi
    done

    if [[ "${RUN_NV_TESTS}" -eq 1 ]]; then
        for tool in tpm2_nvdefine tpm2_nvwrite tpm2_nvread tpm2_nvundefine; do
            if ! command -v "${tool}" >/dev/null 2>&1; then
                echo "Missing NV tool: ${tool}" >&2
                missing=1
            fi
        done
    fi

    if [[ "${RUN_PERSISTENT_TESTS}" -eq 1 ]]; then
        if ! command -v tpm2_evictcontrol >/dev/null 2>&1; then
            echo "Missing persistent tool: tpm2_evictcontrol" >&2
            missing=1
        fi
    fi

    return "${missing}"
}

cleanup() {
    set +e

    if [[ -f "${WORKDIR}/aes.ctx" ]]; then
        tpm_run tpm2_flushcontext -c "${WORKDIR}/aes.ctx" >/dev/null 2>&1
    fi
    if [[ -f "${WORKDIR}/sign.ctx" ]]; then
        tpm_run tpm2_flushcontext -c "${WORKDIR}/sign.ctx" >/dev/null 2>&1
    fi
    if [[ -f "${WORKDIR}/rsa.ctx" ]]; then
        tpm_run tpm2_flushcontext -c "${WORKDIR}/rsa.ctx" >/dev/null 2>&1
    fi
    if [[ -f "${WORKDIR}/ecc.ctx" ]]; then
        tpm_run tpm2_flushcontext -c "${WORKDIR}/ecc.ctx" >/dev/null 2>&1
    fi
    if [[ -f "${WORKDIR}/hmac.ctx" ]]; then
        tpm_run tpm2_flushcontext -c "${WORKDIR}/hmac.ctx" >/dev/null 2>&1
    fi
    if [[ -f "${WORKDIR}/primary.ctx" ]]; then
        tpm_run tpm2_flushcontext -c "${WORKDIR}/primary.ctx" >/dev/null 2>&1
    fi

    if [[ "${RUN_PERSISTENT_TESTS}" -eq 1 ]]; then
        tpm_run tpm2_evictcontrol -C o -c "${TPM_HANDLE}" >/dev/null 2>&1
    fi

    if [[ "${RUN_NV_TESTS}" -eq 1 ]]; then
        tpm_run tpm2_nvundefine -C o "${TPM_NV_INDEX}" >/dev/null 2>&1
    fi
}

trap cleanup EXIT

assert_file_contains() {
    local file="$1"
    local expected="$2"

    if python3 - "$file" "$expected" <<'PY'
import pathlib
import sys

path = pathlib.Path(sys.argv[1])
expected = sys.argv[2].encode()
data = path.read_bytes()
sys.exit(0 if expected in data else 1)
PY
    then
        return 0
    fi

    echo "Expected content not found in ${file}: ${expected}" >&2
    return 1
}

main() {
    if ! require_tools; then
        exit 1
    fi

    rm -rf "${WORKDIR}"
    mkdir -p "${LOG_DIR}"

    printf 'Hello TPM RSA test\n' > "${WORKDIR}/plain.txt"
    printf 'Hello TPM AES test' > "${WORKDIR}/plain_aes.txt"
    printf 'Hello TPM sign test\n' > "${WORKDIR}/sign_input.txt"
    printf 'hello nv data\n' > "${WORKDIR}/nv_input.txt"

    if [[ "${RUN_EXTENDED}" -eq 1 ]]; then
        run_soft getcap_fixed tpm2_getcap properties-fixed
        run_soft getcap_commands tpm2_getcap commands
        run_soft getcap_algorithms tpm2_getcap algorithms
        run_soft getcap_properties_variable tpm2_getcap properties-variable
        run_soft getcap_ecc_curves tpm2_getcap ecc-curves
        run_soft getcap_handles_transient tpm2_getcap handles-transient
        run_soft getcap_handles_persistent tpm2_getcap handles-persistent
        run_soft getcap_handles_permanent tpm2_getcap handles-permanent
        if command -v tpm2_readclock >/dev/null 2>&1; then
            run_soft readclock tpm2_readclock
        fi
        if command -v tpm2_gettestresult >/dev/null 2>&1; then
            run_soft gettestresult tpm2_gettestresult
        fi
        if command -v tpm2_selftest >/dev/null 2>&1; then
            run_soft selftest tpm2_selftest
        fi
    else
        record_skip extended_probes "disabled by --no-extended"
    fi

    if command -v tpm2_getrandom >/dev/null 2>&1; then
        run_soft getrandom tpm2_getrandom 16 -o "${WORKDIR}/random.bin"
    fi
    if command -v tpm2_pcrread >/dev/null 2>&1; then
        run_soft pcrread_sha256 tpm2_pcrread sha256:0,1,2
    fi
    if command -v tpm2_hash >/dev/null 2>&1; then
        run_soft hash_sha256 tpm2_hash -C o -g sha256 -o "${WORKDIR}/hash.bin" "${WORKDIR}/plain.txt"
    fi

    run_cmd create_primary tpm2_createprimary -C o -c "${WORKDIR}/primary.ctx" || exit 1

    run_soft readpublic_primary tpm2_readpublic -c "${WORKDIR}/primary.ctx" -o "${WORKDIR}/primary.pub.out"

    run_cmd create_rsa_child \
        tpm2_create -C "${WORKDIR}/primary.ctx" -G rsa2048 \
        -a "decrypt|fixedtpm|fixedparent|sensitivedataorigin|userwithauth" \
        -u "${WORKDIR}/rsa.pub" -r "${WORKDIR}/rsa.priv" || exit 1

    run_cmd load_rsa_child \
        tpm2_load -C "${WORKDIR}/primary.ctx" \
        -u "${WORKDIR}/rsa.pub" -r "${WORKDIR}/rsa.priv" \
        -c "${WORKDIR}/rsa.ctx" || exit 1

    run_soft readpublic_rsa tpm2_readpublic -c "${WORKDIR}/rsa.ctx" -o "${WORKDIR}/rsa.pub.out"

    run_cmd rsa_encrypt \
        tpm2_rsaencrypt -c "${WORKDIR}/rsa.ctx" \
        -o "${WORKDIR}/rsa_cipher.bin" "${WORKDIR}/plain.txt" || exit 1

    run_cmd rsa_decrypt \
        tpm2_rsadecrypt -c "${WORKDIR}/rsa.ctx" \
        -o "${WORKDIR}/rsa_plain_out.txt" "${WORKDIR}/rsa_cipher.bin" || exit 1

    if tpm_run cmp "${WORKDIR}/plain.txt" "${WORKDIR}/rsa_plain_out.txt" >/dev/null 2>&1; then
        echo "PASS rsa_roundtrip_check"
        PASS_COUNT=$((PASS_COUNT + 1))
    else
        echo "FAIL rsa_roundtrip_check"
        FAIL_COUNT=$((FAIL_COUNT + 1))
    fi

    run_cmd create_sign_child \
        tpm2_create -C "${WORKDIR}/primary.ctx" -G rsa2048:rsassa-sha256 \
        -a "sign|fixedtpm|fixedparent|sensitivedataorigin|userwithauth" \
        -u "${WORKDIR}/sign.pub" -r "${WORKDIR}/sign.priv" || exit 1

    run_cmd load_sign_child \
        tpm2_load -C "${WORKDIR}/primary.ctx" \
        -u "${WORKDIR}/sign.pub" -r "${WORKDIR}/sign.priv" \
        -c "${WORKDIR}/sign.ctx" || exit 1

    run_cmd sign_data \
        tpm2_sign -c "${WORKDIR}/sign.ctx" -g sha256 \
        -o "${WORKDIR}/signature.bin" "${WORKDIR}/sign_input.txt" || exit 1

    run_cmd verify_signature \
        tpm2_verifysignature -c "${WORKDIR}/sign.ctx" -g sha256 \
        -m "${WORKDIR}/sign_input.txt" -s "${WORKDIR}/signature.bin" || exit 1

    run_soft readpublic_sign tpm2_readpublic -c "${WORKDIR}/sign.ctx" -o "${WORKDIR}/sign.pub.out"

    if [[ "${RUN_EXTENDED}" -eq 1 ]] && command -v tpm2_quote >/dev/null 2>&1; then
        run_soft quote_sha256_pcr0 tpm2_quote -c "${WORKDIR}/sign.ctx" -l sha256:0 \
            -g sha256 -m "${WORKDIR}/quote_message.bin" -s "${WORKDIR}/quote_sig.bin" \
            -o "${WORKDIR}/quote_pcr.bin"
    fi

    run_cmd create_aes_child \
        tpm2_create -C "${WORKDIR}/primary.ctx" -G aes128cfb \
        -a "sign|decrypt|fixedtpm|fixedparent|sensitivedataorigin|userwithauth" \
        -u "${WORKDIR}/aes.pub" -r "${WORKDIR}/aes.priv" || exit 1

    run_cmd load_aes_child \
        tpm2_load -C "${WORKDIR}/primary.ctx" \
        -u "${WORKDIR}/aes.pub" -r "${WORKDIR}/aes.priv" \
        -c "${WORKDIR}/aes.ctx" || exit 1

    run_cmd aes_encrypt \
        tpm2_encryptdecrypt -c "${WORKDIR}/aes.ctx" \
        -o "${WORKDIR}/aes_cipher.bin" "${WORKDIR}/plain_aes.txt" || exit 1

    run_cmd aes_decrypt \
        tpm2_encryptdecrypt -c "${WORKDIR}/aes.ctx" -d \
        -o "${WORKDIR}/aes_plain_out.txt" "${WORKDIR}/aes_cipher.bin" || exit 1

    if tpm_run cmp "${WORKDIR}/plain_aes.txt" "${WORKDIR}/aes_plain_out.txt" >/dev/null 2>&1; then
        echo "PASS aes_roundtrip_check"
        PASS_COUNT=$((PASS_COUNT + 1))
    else
        echo "FAIL aes_roundtrip_check"
        FAIL_COUNT=$((FAIL_COUNT + 1))
    fi

    run_soft readpublic_aes tpm2_readpublic -c "${WORKDIR}/aes.ctx" -o "${WORKDIR}/aes.pub.out"

    if [[ "${RUN_EXTENDED}" -eq 1 ]] && command -v tpm2_encryptdecrypt2 >/dev/null 2>&1; then
        run_soft aes_encryptdecrypt2_encrypt tpm2_encryptdecrypt2 -c "${WORKDIR}/aes.ctx" \
            -o "${WORKDIR}/aes2_cipher.bin" "${WORKDIR}/plain_aes.txt"
        if [[ -f "${WORKDIR}/aes2_cipher.bin" ]]; then
            run_soft aes_encryptdecrypt2_decrypt tpm2_encryptdecrypt2 -c "${WORKDIR}/aes.ctx" -d \
                -o "${WORKDIR}/aes2_plain_out.txt" "${WORKDIR}/aes2_cipher.bin"
        fi
    fi

    if [[ "${RUN_EXTENDED}" -eq 1 ]]; then
        run_soft create_ecc_child \
            tpm2_create -C "${WORKDIR}/primary.ctx" -G ecc256:ecdsa \
            -a "sign|fixedtpm|fixedparent|sensitivedataorigin|userwithauth" \
            -u "${WORKDIR}/ecc.pub" -r "${WORKDIR}/ecc.priv"
        if [[ -f "${WORKDIR}/ecc.pub" && -f "${WORKDIR}/ecc.priv" ]]; then
            run_soft load_ecc_child \
                tpm2_load -C "${WORKDIR}/primary.ctx" \
                -u "${WORKDIR}/ecc.pub" -r "${WORKDIR}/ecc.priv" \
                -c "${WORKDIR}/ecc.ctx"
            if [[ -f "${WORKDIR}/ecc.ctx" ]]; then
                run_soft ecc_sign tpm2_sign -c "${WORKDIR}/ecc.ctx" -g sha256 \
                    -o "${WORKDIR}/ecc_signature.bin" "${WORKDIR}/sign_input.txt"
                if [[ -f "${WORKDIR}/ecc_signature.bin" ]]; then
                    run_soft ecc_verify tpm2_verifysignature -c "${WORKDIR}/ecc.ctx" -g sha256 \
                        -m "${WORKDIR}/sign_input.txt" -s "${WORKDIR}/ecc_signature.bin"
                fi
            fi
        fi

        if command -v tpm2_hmac >/dev/null 2>&1; then
            run_soft create_hmac_child \
                tpm2_create -C "${WORKDIR}/primary.ctx" -G hmac \
                -a "sign|fixedtpm|fixedparent|sensitivedataorigin|userwithauth" \
                -u "${WORKDIR}/hmac.pub" -r "${WORKDIR}/hmac.priv"
            if [[ -f "${WORKDIR}/hmac.pub" && -f "${WORKDIR}/hmac.priv" ]]; then
                run_soft load_hmac_child \
                    tpm2_load -C "${WORKDIR}/primary.ctx" \
                    -u "${WORKDIR}/hmac.pub" -r "${WORKDIR}/hmac.priv" \
                    -c "${WORKDIR}/hmac.ctx"
                if [[ -f "${WORKDIR}/hmac.ctx" ]]; then
                    run_soft hmac_sha256 tpm2_hmac -c "${WORKDIR}/hmac.ctx" -g sha256 \
                        -o "${WORKDIR}/hmac.out" "${WORKDIR}/plain.txt"
                fi
            fi
        fi
    fi

    if [[ "${RUN_NV_TESTS}" -eq 1 ]]; then
        run_cmd nv_define \
            tpm2_nvdefine "${TPM_NV_INDEX}" -C o -s 32 -a "ownerread|ownerwrite" || exit 1
        if command -v tpm2_nvreadpublic >/dev/null 2>&1; then
            # tpm2_nvreadpublic 列出所有 NV 元数据（不需要 -C / -o / index 参数）。
            run_soft nv_readpublic tpm2_nvreadpublic
        fi
        run_cmd nv_write \
            tpm2_nvwrite "${TPM_NV_INDEX}" -C o -i "${WORKDIR}/nv_input.txt" || exit 1
        run_cmd nv_read \
            tpm2_nvread "${TPM_NV_INDEX}" -C o -s 14 -o "${WORKDIR}/nv_output.txt" || exit 1

        if tpm_run cmp "${WORKDIR}/nv_input.txt" "${WORKDIR}/nv_output.txt" >/dev/null 2>&1; then
            echo "PASS nv_roundtrip_check"
            PASS_COUNT=$((PASS_COUNT + 1))
        else
            echo "FAIL nv_roundtrip_check"
            FAIL_COUNT=$((FAIL_COUNT + 1))
        fi
    else
        record_skip nv_tests "disabled by --no-nv"
    fi

    if [[ "${RUN_PERSISTENT_TESTS}" -eq 1 ]]; then
        run_soft persist_primary \
            tpm2_evictcontrol -C o -c "${WORKDIR}/primary.ctx" "${TPM_HANDLE}"
        run_soft read_persistent_pub \
            tpm2_readpublic -c "${TPM_HANDLE}" -o "${WORKDIR}/persistent.pub.out"
        run_soft unpersist_primary \
            tpm2_evictcontrol -C o -c "${TPM_HANDLE}"
    else
        record_skip persistent_tests "disabled by --no-persistent"
    fi

    echo
    echo "Summary: pass=${PASS_COUNT} hard_fail=${FAIL_COUNT} soft_fail=${SOFT_FAIL_COUNT} skip=${SKIP_COUNT}"
    echo "Logs: ${LOG_DIR}"

    if [[ "${FAIL_COUNT}" -ne 0 ]]; then
        exit 1
    fi
}

main "$@"
