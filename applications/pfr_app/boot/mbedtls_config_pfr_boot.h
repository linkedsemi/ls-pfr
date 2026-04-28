#ifndef MBEDTLS_CONFIG_PFR_BOOT_H
#define MBEDTLS_CONFIG_PFR_BOOT_H

/* Keep config minimal for ECDSA P-384 verify use-case in boot. */
#define MBEDTLS_BIGNUM_C
#define MBEDTLS_OID_C
#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_ASN1_WRITE_C
#define MBEDTLS_ECP_C
#define MBEDTLS_ECDSA_C
#define MBEDTLS_ECDSA_VERIFY_ALT
#define MBEDTLS_PLATFORM_UTIL_C
#define MBEDTLS_ECP_DP_SECP384R1_ENABLED
#define MBEDTLS_ECP_DP_SM2_ENABLED
/*
 * This LinkedSemi fork gates SM2 curve tables in ecp_curves.c with this config
 * macro, not only with MBEDTLS_ECP_DP_SM2_ENABLED.
 */
#define CONFIG_MBEDTLS_ECDSA_SECP256R1_SECP384R1_SM2_LINKEDSEMI_OTBN_ALT
/* Keep memory footprint small. */
#define MBEDTLS_MPI_MAX_SIZE 48
#define MBEDTLS_ECP_WINDOW_SIZE 2
#define MBEDTLS_ECP_FIXED_POINT_OPTIM 0

#endif /* MBEDTLS_CONFIG_PFR_BOOT_H */
