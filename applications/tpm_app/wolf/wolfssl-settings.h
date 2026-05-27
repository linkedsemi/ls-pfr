/* Microsoft Reference Implementation for TPM 2.0
 *
 *  The copyright in this software is being made available under the BSD License,
 *  included below. This software may be subject to other third party and
 *  contributor rights, including patent rights, and no such rights are granted
 *  under this license.
 *
 *  Copyright (c) Microsoft Corporation
 *
 *  All rights reserved.
 *
 *  BSD License
 *
 *  Redistribution and use in source and binary forms, with or without modification,
 *  are permitted provided that the following conditions are met:
 *
 *  Redistributions of source code must retain the above copyright notice, this list
 *  of conditions and the following disclaimer.
 *
 *  Redistributions in binary form must reproduce the above copyright notice, this
 *  list of conditions and the following disclaimer in the documentation and/or other
 *  materials provided with the distribution.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS ""AS IS""
 *  AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 *  IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 *  DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
 *  ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 *  (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
 *  LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
 *  ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 *  (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
 *  SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */


/* TPM specific preprocessor flags for wolfcrypt */


#ifndef WOLF_CRYPT_USER_SETTINGS_H
#define WOLF_CRYPT_USER_SETTINGS_H

#ifndef WOLFSSL_ZEPHYR
#define WOLFSSL_ZEPHYR
#endif

/* Non-test builds rely on Zephyr's inet_addr declaration. */
#define WOLFSSL_NO_TEST_INET_ADDR_STUB

#define NO_FILESYSTEM

/* Remove the automatic setting of the default I/O functions EmbedSend()
    and EmbedReceive(). */
#define WOLFSSL_USER_IO

/* Avoid naming conflicts */
#define NO_OLD_WC_NAMES
#define NO_OLD_RNGNAME
#define NO_OLD_SSL_NAMES
#define NO_OLD_SHA_NAMES

/* Use stack based fast math for all big integer math */
#define USE_FAST_MATH
#define TFM_TIMING_RESISTANT

/* Expose direct encryption functions */
#define HAVE_AES_ECB
#define HAVE_AESGCM
#define WOLFSSL_AES_SMALL_TABLES
#define WOLFSSL_AES_COUNTER
#define WOLFSSL_AES_DIRECT

/*
 * Enable all algorithms regardless of TPM settings, some algorithms are
 * required by TwPM. Also, we can't include implementation header from
 * this file because it would result in mixing of Zephyr and MS TPM headers in
 * TwPM application.
 *
 * Ideally, Kconfig could be used to configure TPM and select needed options in
 * WolfSSL.
 */
#define WOLFSSL_SHA224
// #define WOLFSSL_SHA256
#define WOLFSSL_SHA384
#define WOLFSSL_SHA512
#define WOLFSSL_KEY_GEN

#define HAVE_ECC

/* Expose additional ECC primitives */
#define WOLFSSL_PUBLIC_ECC_ADD_DBL
#define ECC_TIMING_RESISTANT

/* Enables Shamir calc method */
#define ECC_SHAMIR

/* The TPM only needs low level ECC crypto */
/* ECC OFF */
// #define NO_ECC_SIGN
// #define NO_ECC_VERIFY
// #define NO_ECC_SECP
/* ECC OFF  */
/* TPM RSA math uses ms-tpm TFM by default; enable wolf RSA only for OTBN modexp. */
#if defined(CONFIG_WOLFSSL_LINKEDSEMI_OTBN_RSA_ALT)
#undef NO_RSA
#define WC_RSA_DIRECT
#include <stddef.h>
void *aligned_alloc(size_t alignment, size_t size);
#else
#define NO_RSA
#endif
#define NO_RC4
#define NO_ASN

/*
 * These options are neither required by ms-tpm-20-ref or by TwPM application
 * and some of them generate additional warnings.
 */
#define NO_DSA
#define NO_PSK
#define NO_MD4
#define NO_PWDBASED
#define WOLFCRYPT_ONLY

// #if defined(CONFIG_WOLFSSL_LINKEDSEMI_OTBN_ENABLE)
// /* wc_port.c calls this when OTBN is enabled; declaration lives in ls-otbn.h
//  * which wc_port.c does not include. */
// void wc_LS_Otbn_Module_Init(void);
// #endif

/* Enable debug wolf library check */
//#define LIBRARY_COMPATIBILITY_CHECK

#endif // WOLF_CRYPT_USER_SETTINGS_H

