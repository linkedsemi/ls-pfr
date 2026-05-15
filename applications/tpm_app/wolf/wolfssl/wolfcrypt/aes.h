#ifndef TPM_APP_WOLFSSL_WOLFCRYPT_AES_WRAPPER_H
#define TPM_APP_WOLFSSL_WOLFCRYPT_AES_WRAPPER_H

#ifdef SET
  #pragma push_macro("SET")
  #define TPM_APP_RESTORE_SET_MACRO
  #undef SET
#endif

/* Search for the next matching aes.h in the search path (wolfSSL original file) */
#include_next <wolfssl/wolfcrypt/aes.h>

#ifdef TPM_APP_RESTORE_SET_MACRO
  #pragma pop_macro("SET")
  #undef TPM_APP_RESTORE_SET_MACRO
#endif

#endif /* TPM_APP_WOLFSSL_WOLFCRYPT_AES_WRAPPER_H */
