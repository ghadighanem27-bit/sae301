#ifndef TEST_EVP_H
#define TEST_EVP_H
/* Simulation adapter for the calls made by compte.c.
 * Uses src/sha256.c without requiring an OpenSSL installation. */
#include <stddef.h>
#include "sha256.h"
typedef struct { SHA256_CTX sha; } EVP_MD_CTX;
typedef struct { int sha256; } EVP_MD;
EVP_MD_CTX *EVP_MD_CTX_new(void);
void EVP_MD_CTX_free(EVP_MD_CTX *);
const EVP_MD *EVP_sha256(void);
int EVP_DigestInit_ex(EVP_MD_CTX *, const EVP_MD *, void *);
int EVP_DigestUpdate(EVP_MD_CTX *, const void *, size_t);
int EVP_DigestFinal_ex(EVP_MD_CTX *, unsigned char *, unsigned int *);
#endif
