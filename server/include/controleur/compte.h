#ifndef COMPTE_H
#define COMPTE_H
#include <stddef.h>
#include <stdint.h>

/* Stored account credentials for RM-07 and RM-09 */
typedef struct {
    char pseudo[33];
    unsigned char sel[16], hash[32];
} Compte;
typedef enum {
    COMPTES_OK, COMPTES_INVALIDES, COMPTES_DOUBLON, COMPTES_STOCKAGE,
    COMPTES_CRYPTO, COMPTES_IDENTIFIANTS, COMPTES_COMPLET,
    COMPTES_EXPIRE, COMPTES_DEJA_CONNECTE, COMPTES_CONNEXION_INCONNUE
} ComptesResultat;

/* Access the persistent users table directly, including after restart.
 * Keys are ASCII lowercase usernames and the table enforces uniqueness.
 * Keep both callbacks thread-safe and perform the uniqueness check and
 * commit atomically. A failed insert leaves the table unchanged.
 * Authentication calls these callbacks under the session lock. Avoid
 * reentering network functions or retaining borrowed pointers.
 */
typedef struct {
    void *contexte;
    /**
     * Looks up a stored account by its canonical key
     *
     * @param cle canonical ASCII lowercase username
     * @param sortie output account record
     * @return 1 if found, 0 if absent, -1 on storage failure
     */
    int (*trouver)(void *, const char *cle, Compte *sortie);
    /**
     * Inserts salted account credentials into persistent storage
     *
     * @param cle canonical ASCII lowercase username
     * @param compte account record to store
     * @return 1 after durable commit, 0 for a duplicate key, -1 on storage failure
     */
    int (*inserer)(void *, const char *cle, const Compte *compte);
} ComptesStockage;
/**
 * Validates the 3..32-character ASCII username and rejects the reserved SERVEUR name
 * regardless of case
 *
 * @param pseudo username to check
 * @return 1 for a valid username, 0 otherwise
 */
int comptes_pseudo_valide(const char *pseudo);
/**
 * Validates a password of 8..64 Unicode scalars, excluding malformed UTF-8, control characters
 * and the protocol separator
 *
 * @param mot_de_passe password to check
 * @return 1 for a valid password, 0 otherwise
 */
int comptes_mot_de_passe_valide(const char *mot_de_passe);
/**
 * Generates a fresh 16-byte salt and hashes a valid password. Clear both outputs if the
 * cryptographic operation fails
 *
 * @param mot_de_passe password to hash
 * @param compte account receiving the salt and hash
 * @return COMPTES_OK on success, or a validation or cryptography error
 */
ComptesResultat comptes_hacher(const char *mot_de_passe, Compte *compte);
/**
 * Hashes the candidate password with the stored salt, compares hashes in constant time and
 * clears the temporary digest
 *
 * @param compte account containing the stored salt and hash
 * @param mot_de_passe candidate password
 * @return 1 if the password matches, 0 otherwise
 */
int comptes_verifier(const Compte *compte, const char *mot_de_passe);
/**
 * Validates and registers an account through the storage adapter using a case-insensitive key.
 * It stores salted credentials directly in the users table and clears the temporary account
 *
 * @param stockage persistent account storage adapter
 * @param pseudo requested username
 * @param mot_de_passe password for the new account
 * @return COMPTES_OK on success, or an account registration error
 */
ComptesResultat comptes_inscrire(ComptesStockage stockage, const char *pseudo, const char *mot_de_passe);
/**
 * Builds the ASCII lowercase account key. The caller must supply a previously validated
 * username
 *
 * @param pseudo validated username
 * @param cle output buffer for the canonical key (33 chars)
 */
void comptes_cle_pseudo(const char *pseudo, char cle[33]);
#endif
