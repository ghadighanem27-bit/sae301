#include "blockchain.h"

#include <inttypes.h>
#include <openssl/sha.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define PREFIXE_GENESIS "GENESIS|SERVEUR|"

/** Write the previous hash of the genesis block. */
static void remplir_zeros(char hash[TAILLE_HASH + 1])
{
    memset(hash, '0', TAILLE_HASH);
    hash[TAILLE_HASH] = '\0';
}

/** Check the exact lowercase hexadecimal representation of a stored hash. */
static int format_hash_valide(const char hash[TAILLE_HASH + 1])
{
    for (size_t i = 0; i < TAILLE_HASH; i++) {
        char c = hash[i];
        if ((c < '0' || c > '9') && (c < 'a' || c > 'f'))
            return 0;
    }
    return hash[TAILLE_HASH] == '\0';
}

/** Check the requested number of leading hexadecimal zeroes. */
static int preuve_valide(const char *hash, int difficulte)
{
    for (int i = 0; i < difficulte; i++) {
        if (hash[i] != '0')
            return 0;
    }
    return 1;
}

/** Read the canonical decimal difficulty from genesis, or return -1. */
static int difficulte_genesis(const Bloc *bloc)
{
    const size_t debut = sizeof PREFIXE_GENESIS - 1;
    const char *nombre = bloc->data + debut;
    int difficulte = 0;

    if (!memchr(bloc->data, '\0', sizeof bloc->data)
        || strncmp(bloc->data, PREFIXE_GENESIS, debut) != 0
        || *nombre == '\0' || (*nombre == '0' && nombre[1] != '\0'))
        return -1;

    while (*nombre != '\0') {
        if (*nombre < '0' || *nombre > '9')
            return -1;
        difficulte = difficulte * 10 + (*nombre - '0');
        if (difficulte > TAILLE_HASH)
            return -1;
        nombre++;
    }
    return difficulte;
}

/** Hash the block fields in the order defined by the specification. */
int calculer_hash(const Bloc *bloc, char *resultat)
{
    char texte[TAILLE_DATA + TAILLE_HASH + 64];
    unsigned char empreinte[SHA256_DIGEST_LENGTH];
    const char hex[] = "0123456789abcdef";
    int longueur;

    if (!bloc || !resultat || bloc->id_bloc < 0 || bloc->horodatage < 0
        || bloc->nonce < 0 || !memchr(bloc->data, '\0', sizeof bloc->data)
        || !format_hash_valide(bloc->prev_hash))
        return -1;

    longueur = snprintf(texte, sizeof texte, "%" PRId64 "|%" PRId64 "|%s|%s|%" PRId64,
                        bloc->id_bloc, bloc->horodatage, bloc->data, bloc->prev_hash, bloc->nonce);
    if (longueur < 0 || (size_t)longueur >= sizeof texte
        || !SHA256((const unsigned char *)texte, (size_t)longueur, empreinte))
        return -1;

    for (size_t i = 0; i < sizeof empreinte; i++) {
        resultat[2 * i] = hex[empreinte[i] >> 4];
        resultat[2 * i + 1] = hex[empreinte[i] & 15];
    }
    resultat[TAILLE_HASH] = '\0';
    return 0;
}

/** Try successive nonces until the hash starts with enough zeroes. */
static int miner(Bloc *bloc, int difficulte)
{
    while (1) {
        if (calculer_hash(bloc, bloc->hash) != 0)
            return -1;
        if (preuve_valide(bloc->hash, difficulte))
            return 0;
        if (bloc->nonce == INT64_MAX)
            return -1;
        bloc->nonce++;
    }
}

/** Build and mine the next detached block without changing the chain. */
Bloc *bc_creer_bloc(const Blockchain *bc, const char *data, int64_t horodatage)
{
    Bloc *bloc;
    size_t taille;

    if (!bc || !data || horodatage < 0 || bc->taille < 0 || bc->taille == INT64_MAX
        || bc->difficulte < 0 || bc->difficulte > TAILLE_HASH)
        return NULL;

    taille = strlen(data);
    if (taille == 0 || taille >= TAILLE_DATA)
        return NULL;

    bloc = calloc(1, sizeof *bloc);
    if (!bloc)
        return NULL;

    bloc->id_bloc = bc->taille;
    bloc->horodatage = horodatage;
    memcpy(bloc->data, data, taille + 1);
    if (bc->dernier)
        memcpy(bloc->prev_hash, bc->dernier->hash, sizeof bloc->prev_hash);
    else
        remplir_zeros(bloc->prev_hash);

    if (miner(bloc, bc->difficulte) != 0) {
        free(bloc);
        return NULL;
    }
    return bloc;
}

/** Add a block at the end of the chain without mining it again. */
int bc_ajouter_bloc(Blockchain *bc, Bloc *bloc)
{
    if (!bc || !bloc || bloc == bc->dernier || bloc->suivant
        || bc->taille == INT64_MAX || bloc->id_bloc != bc->taille)
        return -1;

    if (bc->dernier) {
        bc->dernier->suivant = bloc;
    } else {
        bc->premier = bloc;
        bc->difficulte = difficulte_genesis(bloc);
    }
    bc->dernier = bloc;
    bc->taille++;
    return 0;
}

/** Create a new chain only when there are no existing blocks. */
int bc_initialiser(Blockchain *bc, int difficulte)
{
    Blockchain vide = {0};
    char data[sizeof PREFIXE_GENESIS + 2];
    Bloc *genesis;
    time_t maintenant;

    if (!bc || bc->premier || bc->dernier || bc->taille != 0
        || difficulte < 0 || difficulte > TAILLE_HASH)
        return -1;

    maintenant = time(NULL);
    if (maintenant == (time_t)-1)
        return -1;

    vide.difficulte = difficulte;
    snprintf(data, sizeof data, PREFIXE_GENESIS "%d", difficulte);
    genesis = bc_creer_bloc(&vide, data, (int64_t)maintenant);
    if (!genesis)
        return -1;

    bc->premier = genesis;
    bc->dernier = genesis;
    bc->taille = 1;
    bc->difficulte = difficulte;
    return 0;
}

/** Record where verification stopped and what went wrong. */
static ResultatVerif anomalie(int64_t position, const char *raison)
{
    ResultatVerif resultat = {0, position, ""};

    snprintf(resultat.raison, sizeof resultat.raison, "%s", raison);
    return resultat;
}

/** Verify stored blocks in order and stop at the first anomaly. */
ResultatVerif bc_verifier(const Blockchain *bc)
{
    char zeros[TAILLE_HASH + 1];
    char calcule[TAILLE_HASH + 1];
    const Bloc *precedent = NULL;
    int64_t position = 0;
    int difficulte;

    if (!bc || !bc->premier)
        return anomalie(0, "genesis absent");

    difficulte = difficulte_genesis(bc->premier);
    if (difficulte < 0)
        return anomalie(0, "format du genesis invalide");

    remplir_zeros(zeros);
    for (const Bloc *bloc = bc->premier; bloc; bloc = bloc->suivant) {
        const char *lien_attendu = precedent ? precedent->hash : zeros;

        if (position == INT64_MAX || bloc->id_bloc != position)
            return anomalie(position, "identifiant non continu");
        if (calculer_hash(bloc, calcule) != 0)
            return anomalie(position, "champs du bloc invalides");
        if (strcmp(bloc->prev_hash, lien_attendu) != 0)
            return anomalie(position, "chainage rompu");
        if (memcmp(bloc->hash, calcule, sizeof calcule) != 0)
            return anomalie(position, "hash different du hash stocke");
        if (!preuve_valide(calcule, difficulte))
            return anomalie(position, "preuve de travail invalide");

        precedent = bloc;
        position++;
    }
    if (bc->taille != position || bc->dernier != precedent)
        return anomalie(position, "taille ou fin de chaine incoherente");

    return (ResultatVerif){1, -1, ""};
}

/** Release every linked block and reset the chain so it can be reused. */
void bc_liberer(Blockchain *bc)
{
    if (!bc)
        return;

    while (bc->premier) {
        Bloc *suivant = bc->premier->suivant;
        free(bc->premier);
        bc->premier = suivant;
    }
    *bc = (Blockchain){0};
}