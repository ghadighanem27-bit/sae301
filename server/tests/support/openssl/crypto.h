#ifndef TEST_CRYPTO_H
#define TEST_CRYPTO_H
#include <stddef.h>
void OPENSSL_cleanse(void *, size_t);
int CRYPTO_memcmp(const void *, const void *, size_t);
/* Test double only. Never add tests/support to production include paths. */
#endif
