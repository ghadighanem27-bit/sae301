/* Simulation-only EVP adapter using the real local SHA-256 implementation. */
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <stdlib.h>
/* Allocate a minimal EVP context for simulation account hashing. */
EVP_MD_CTX *EVP_MD_CTX_new(void) { return calloc(1, sizeof(EVP_MD_CTX)); }
/* Release the simulation EVP context. */
void EVP_MD_CTX_free(EVP_MD_CTX *c) { free(c); }
/* Return the simulation descriptor for SHA-256. */
const EVP_MD *EVP_sha256(void) { static const EVP_MD md = {1}; return &md; }
/* Initialize the local SHA-256 context for the supported digest. */
int EVP_DigestInit_ex(EVP_MD_CTX *c, const EVP_MD *md, void *implementation)
{
    (void)implementation;
    if (!c || !md || !md->sha256) return 0;
    sha256_init(&c->sha); return 1;
}
/* Feed bytes to the local SHA-256 implementation. */
int EVP_DigestUpdate(EVP_MD_CTX *c, const void *data, size_t n)
{ if (!c || (!data && n)) return 0; sha256_update(&c->sha, data, n); return 1; }
/* Finalize the digest and return its byte length. */
int EVP_DigestFinal_ex(EVP_MD_CTX *c, unsigned char *hash, unsigned int *n)
{ if (!c || !hash || !n) return 0; sha256_final(&c->sha, hash); *n = 32; return 1; }
/* Overwrite sensitive fixture bytes through a volatile pointer. */
void OPENSSL_cleanse(void *data, size_t n)
{ volatile unsigned char *p = data; while (n--) *p++ = 0; }
/* Compare byte sequences without returning early on a difference. */
int CRYPTO_memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = a, *y = b;
    unsigned difference = 0;
    while (n--) difference |= *x++ ^ *y++;
    return (int)difference;
}
