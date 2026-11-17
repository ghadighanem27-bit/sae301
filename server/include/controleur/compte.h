#ifndef COMPTE_H
#define COMPTE_H
#include <stddef.h>
#include <stdint.h>

/* RM-07 / RM-09 */
typedef struct {
    char pseudo[33];
    unsigned char sel[16], hash[32];
} Compte;
typedef enum {
    COMPTES_OK, COMPTES_INVALIDES, COMPTES_DOUBLON, COMPTES_STOCKAGE,
    COMPTES_CRYPTO, COMPTES_IDENTIFIANTS, COMPTES_COMPLET,
    COMPTES_EXPIRE, COMPTES_DEJA_CONNECTE, COMPTES_CONNEXION_INCONNUE
} ComptesResultat;

/* Persistent users table adapter. Keys are ASCII lowercase pseudos.
 * trouver: 1 found, 0 absent, -1 failure. inserer: 1 durably committed,
 * 0 duplicate, -1 failure. Enforce key uniqueness in the table itself.
 * Read existing persistent records directly (including after restart).
 * No callback receives a plaintext password. No blockchain callback exists.
 * Callbacks must be thread-safe: insertion is atomic, including uniqueness
 * checking and commit. A failed insert must leave no partially saved account.
 * Authentication calls them under the session lock: do not reenter network
 * functions or retain pointers. No local account cache or parallel storage.
 */
typedef struct {
    void *contexte;
    int (*trouver)(void *, const char *cle, Compte *sortie);
    int (*inserer)(void *, const char *cle, const Compte *compte);
} ComptesStockage;
int comptes_pseudo_valide(const char *pseudo);
int comptes_mot_de_passe_valide(const char *mot_de_passe);
ComptesResultat comptes_hacher(const char *mot_de_passe, Compte *compte);
int comptes_verifier(const Compte *compte, const char *mot_de_passe);
ComptesResultat comptes_inscrire(ComptesStockage stockage, const char *pseudo, const char *mot_de_passe);
/* Precondition: comptes_pseudo_valide(pseudo). */
void comptes_cle_pseudo(const char *pseudo, char cle[33]);
#endif
