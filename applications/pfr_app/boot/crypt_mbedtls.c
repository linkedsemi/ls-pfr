#include <stdint.h>
#include <stddef.h>

#include "log.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/ecp.h"
#include "mbedtls/bignum.h"

#define P384_BYTE_SIZE 48
#define SM2_BYTE_SIZE 32

/*
 * Verify SHA-384 digest against ECDSA P-384 signature.
 * Returns 0 on success, non-zero on failure.
 */
int crypt_mbedtls_ecdsa_verify_middlelayer(uint8_t *public_key_x, uint8_t *public_key_y,
                                    const uint8_t *digest, size_t length,
                                    uint8_t *signature_r, uint8_t *signature_s)
{
    mbedtls_ecdsa_context verify_ctx;
    mbedtls_mpi r;
    mbedtls_mpi s;
    uint8_t z = 1;
    int ret = 1;

    if (public_key_x == NULL || public_key_y == NULL || digest == NULL ||
        signature_r == NULL || signature_s == NULL) {
        return ret;
    }

    if (length != P384_BYTE_SIZE) {
        LOG_E("digest length not supported: %d", (int)length);
        return ret;
    }

    mbedtls_ecdsa_init(&verify_ctx);
    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);

    ret = mbedtls_ecp_group_load(&verify_ctx.MBEDTLS_PRIVATE(grp),
                                 MBEDTLS_ECP_DP_SECP384R1);
    if (ret != 0) {
        LOG_E("mbedtls_ecp_group_load failed: %d", ret);
        goto cleanup;
    }

    ret = mbedtls_mpi_read_binary(&verify_ctx.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(X),
                                  public_key_x, length);
    if (ret != 0) {
        goto cleanup;
    }

    ret = mbedtls_mpi_read_binary(&verify_ctx.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Y),
                                  public_key_y, length);
    if (ret != 0) {
        goto cleanup;
    }

    ret = mbedtls_mpi_read_binary(&verify_ctx.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Z), &z, 1);
    if (ret != 0) {
        goto cleanup;
    }

    ret = mbedtls_mpi_read_binary(&r, signature_r, length);
    if (ret != 0) {
        goto cleanup;
    }

    ret = mbedtls_mpi_read_binary(&s, signature_s, length);
    if (ret != 0) {
        goto cleanup;
    }

    ret = mbedtls_ecdsa_verify(&verify_ctx.MBEDTLS_PRIVATE(grp), digest, length,
                               &verify_ctx.MBEDTLS_PRIVATE(Q), &r, &s);
    if (ret != 0) {
        LOG_E("mbedtls_ecdsa_verify failed: %d", ret);
    }

cleanup:
    mbedtls_mpi_free(&s);
    mbedtls_mpi_free(&r);
    mbedtls_ecdsa_free(&verify_ctx);
    return ret;
}

/*
 * Verify sm2 digest against sm2 signature.
 * Returns 0 on success, non-zero on failure.
 */
int crypt_mbedtls_sm2_verify_middlelayer(uint8_t *public_key,
    const uint8_t *digest, size_t length,
    uint8_t *signature_r, uint8_t *signature_s)
{
    mbedtls_ecdsa_context verify_ctx;
    mbedtls_mpi r;
    mbedtls_mpi s;
    uint8_t z = 1;
    uint8_t *public_key_x = public_key;
    uint8_t *public_key_y = public_key + SM2_BYTE_SIZE;
    int ret = 1;

    if (public_key == NULL || digest == NULL ||
        signature_r == NULL || signature_s == NULL) {
        return ret;
    }

    if (length != SM2_BYTE_SIZE) {
        LOG_E("sm2 digest length not supported: %d", (int)length);
        return ret;
    }

    mbedtls_ecdsa_init(&verify_ctx);
    mbedtls_mpi_init(&r);
    mbedtls_mpi_init(&s);

    ret = mbedtls_ecp_group_load(&verify_ctx.MBEDTLS_PRIVATE(grp),
                                 MBEDTLS_ECP_DP_SM2);
    if (ret != 0) {
        LOG_E("mbedtls_ecp_group_load(sm2) failed: %d", ret);
        goto cleanup;
    }

    ret = mbedtls_mpi_read_binary(&verify_ctx.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(X),
                                  public_key_x, length);
    if (ret != 0) {
        goto cleanup;
    }

    ret = mbedtls_mpi_read_binary(&verify_ctx.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Y),
                                  public_key_y, length);
    if (ret != 0) {
        goto cleanup;
    }

    ret = mbedtls_mpi_read_binary(&verify_ctx.MBEDTLS_PRIVATE(Q).MBEDTLS_PRIVATE(Z), &z, 1);
    if (ret != 0) {
        goto cleanup;
    }

    ret = mbedtls_mpi_read_binary(&r, signature_r, length);
    if (ret != 0) {
        goto cleanup;
    }

    ret = mbedtls_mpi_read_binary(&s, signature_s, length);
    if (ret != 0) {
        goto cleanup;
    }

    ret = mbedtls_ecdsa_verify(&verify_ctx.MBEDTLS_PRIVATE(grp), digest, length,
                               &verify_ctx.MBEDTLS_PRIVATE(Q), &r, &s);
    if (ret != 0) {
        LOG_E("crypt_mbedtls_sm2_verify_middlelayer failed: %d", ret);
    }

cleanup:
    mbedtls_mpi_free(&s);
    mbedtls_mpi_free(&r);
    mbedtls_ecdsa_free(&verify_ctx);
    return ret;
}
