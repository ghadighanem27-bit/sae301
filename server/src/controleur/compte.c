#include "controleur/compte.h"
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <string.h>

/**
 * Decodes one valid UTF-8 scalar for password length checks. Leave the cursor unchanged on
 * malformed input
 *
 * @param position input cursor advanced on success
 * @param point output Unicode scalar
 * @return 1 on success, 0 for invalid UTF-8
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

/**
 * Builds the ASCII lowercase account key. The caller must supply a previously validated
 * username
 *
 * @param p validated username
 * @param cle output buffer for the canonical key (33 chars)
 */
void comptes_cle_pseudo(const char *p, char cle[33])
{
    size_t i;
    for (i = 0; p[i]; ++i)
        cle[i] = (p[i] >= 'A' && p[i] <= 'Z') ? (char)(p[i] + 'a' - 'A') : p[i];
    cle[i] = 0;
}

/**
 * Validates the 3..32-character ASCII username and rejects the reserved SERVEUR name
 * regardless of case
 *
 * @param p username to check
 * @return 1 for a valid username, 0 otherwise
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

/**
 * Validates a password of 8..64 Unicode scalars, excluding malformed UTF-8, control characters
 * and the protocol separator
 *
 * @param p password to check
 * @return 1 for a valid password, 0 otherwise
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

/**
 * Computes SHA-256 over the salt followed by the password bytes, excluding the terminator
 *
 * @param p NUL-terminated password
 * @param sel salt bytes
 * @param hash output buffer for the binary digest (32 bytes)
 * @return 1 on success, 0 on a digest failure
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

/**
 * Generates a fresh 16-byte salt and hashes a valid password. Clear both outputs if the
 * cryptographic operation fails
 *
 * @param p password to hash
 * @param u account receiving the salt and hash
 * @return COMPTES_OK on success, or a validation or cryptography error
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

/**
 * Hashes the candidate password with the stored salt, compares hashes in constant time and
 * clears the temporary digest
 *
 * @param u account containing the stored salt and hash
 * @param p candidate password
 * @return 1 if the password matches, 0 otherwise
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

/**
 * Validates and registers an account through the storage adapter using a case-insensitive key.
 * It stores salted credentials directly in the users table and clears the temporary account
 *
 * @param stockage persistent account storage adapter
 * @param p requested username
 * @param mdp password for the new account
 * @return COMPTES_OK on success, or an account registration error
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
