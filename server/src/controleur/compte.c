#include "controleur/compte.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <string.h>

/*
 * Decode one valid UTF-8 scalar for password length checks. Leave the cursor unchanged on
 * malformed input.
 */
static int decoder(const unsigned char **position, uint32_t *point)
{
    const unsigned char *p = *position;
    uint32_t c = *p++, minimum;
    unsigned suite;
    if (c < 0x80) {
        *point = c;
        *position = p;
        return 1;
    }
    if (c >= 0xc2 && c <= 0xdf) {
        suite = 1;
        minimum = 0x80;
        c &= 0x1f;
    } else if (c >= 0xe0 && c <= 0xef) {
        suite = 2;
        minimum = 0x800;
        c &= 0x0f;
    } else if (c >= 0xf0 && c <= 0xf4) {
        suite = 3;
        minimum = 0x10000;
        c &= 7;
    } else
        return 0;
    while (suite--) {
        if (*p < 0x80 || *p > 0xbf)
            return 0;
        c = (c << 6) | (*p++ & 0x3f);
    }
    if (c < minimum || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff))
        return 0;
    *point = c;
    *position = p;
    return 1;
}

/*
 * Build the ASCII lowercase account key. The caller must supply a previously validated
 * username.
 */
void comptes_cle_pseudo(const char *p, char cle[33])
{
    size_t i;
    for (i = 0; p[i]; ++i)
        cle[i] = (p[i] >= 'A' && p[i] <= 'Z') ? (char)(p[i] + 'a' - 'A') : p[i];
    cle[i] = 0;
}

/*
 * Validate the 3..32-character ASCII username and reject the reserved SERVEUR name
 * regardless of case.
 */
int comptes_pseudo_valide(const char *p)
{
    size_t n = 0;
    char cle[33];
    if (!p)
        return 0;
    while (p[n]) {
        unsigned char x = (unsigned char)p[n];
        if (!((x >= 'A' && x <= 'Z') || (x >= 'a' && x <= 'z') || (x >= '0' && x <= '9') ||
              x == '_' || x == '.' || x == '-'))
            return 0;
        if (++n > 32)
            return 0;
    }
    if (n < 3)
        return 0;
    comptes_cle_pseudo(p, cle);
    return strcmp(cle, "serveur") != 0;
}

/*
 * Validate a password of 8..64 Unicode scalars, excluding malformed UTF-8, control
 * characters and the protocol separator.
 */
int comptes_mot_de_passe_valide(const char *p)
{
    size_t n = 0;
    const unsigned char *position = (const unsigned char *)p;
    if (!p)
        return 0;
    while (*position) {
        uint32_t x;
        if (!decoder(&position, &x) || x < 32 || (x >= 127 && x <= 159) || x == '|')
            return 0;
        if (++n > 64)
            return 0;
    }
    return n >= 8;
}

/*
 * Compute SHA-256(salt || password) without a terminator. Return failure if the OpenSSL
 * digest operation cannot complete.
 */
static int calculer(const char *p, const unsigned char sel[16], unsigned char hash[32])
{
    EVP_MD_CTX *ctx = EVP_MD_CTX_new();
    unsigned int n = 0;
    int ok = ctx && EVP_DigestInit_ex(ctx, EVP_sha256(), NULL) == 1 &&
             EVP_DigestUpdate(ctx, sel, 16) == 1 && EVP_DigestUpdate(ctx, p, strlen(p)) == 1 &&
             EVP_DigestFinal_ex(ctx, hash, &n) == 1 && n == 32;
    EVP_MD_CTX_free(ctx);
    return ok;
}

/*
 * Generate a fresh 16-byte salt and hash a valid password. Clear both outputs if the
 * cryptographic operation fails.
 */
ComptesResultat comptes_hacher(const char *p, Compte *u)
{
    if (!u || !comptes_mot_de_passe_valide(p))
        return COMPTES_INVALIDES;
    if (RAND_bytes(u->sel, 16) != 1 || !calculer(p, u->sel, u->hash)) {
        OPENSSL_cleanse(u->sel, 16);
        OPENSSL_cleanse(u->hash, 32);
        return COMPTES_CRYPTO;
    }
    return COMPTES_OK;
}

/*
 * Hash the candidate password with the stored salt, compare hashes in constant time and
 * clear the temporary digest.
 */
int comptes_verifier(const Compte *u, const char *p)
{
    unsigned char hash[32];
    int ok;
    if (!u || !comptes_mot_de_passe_valide(p))
        return 0;
    ok = calculer(p, u->sel, hash) && CRYPTO_memcmp(hash, u->hash, 32) == 0;
    OPENSSL_cleanse(hash, sizeof hash);
    return ok;
}

/*
 * Validate and register an account through the storage adapter using a case-insensitive key.
 * Store only salted credentials, write no blockchain action and clear the temporary account.
 */
ComptesResultat comptes_inscrire(ComptesStockage stockage, const char *p, const char *mdp)
{
    Compte u = {0};
    char cle[33];
    int r;
    ComptesResultat resultat;
    if (!comptes_pseudo_valide(p) || !comptes_mot_de_passe_valide(mdp))
        return COMPTES_INVALIDES;
    comptes_cle_pseudo(p, cle);
    if (!stockage.trouver || !stockage.inserer)
        resultat = COMPTES_STOCKAGE;
    else if ((r = stockage.trouver(stockage.contexte, cle, &u)) != 0)
        resultat = r > 0 ? COMPTES_DOUBLON : COMPTES_STOCKAGE;
    else {
        strcpy(u.pseudo, p);
        resultat = comptes_hacher(mdp, &u);
        if (resultat == COMPTES_OK) {
            r = stockage.inserer(stockage.contexte, cle, &u);
            resultat = r == 1 ? COMPTES_OK : r == 0 ? COMPTES_DOUBLON : COMPTES_STOCKAGE;
        }
    }
    OPENSSL_cleanse(&u, sizeof u);
    return resultat;
}
