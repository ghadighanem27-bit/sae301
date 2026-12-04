#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "sha256.h"
#include "blockchain.h"

/**
 * Computes the SHA-256 hash of a block
 *
 * @param bloc the block to hash
 * @param resultat output buffer for the hash (at least 65 chars)
 * @return 0 on success, -1 if the text to hash is too long
 */
int calculer_hash(const Bloc *bloc, char *resultat) {
    char texte[TAILLE_DATA + 256];
    BYTE hash_binaire[SHA256_BLOCK_SIZE];
    SHA256_CTX ctx;
    int longueur;
    int i;

    /* Build the text: id|timestamp|data|prev_hash|nonce */
    longueur = snprintf(texte, sizeof(texte), "%ld|%ld|%s|%s|%ld", bloc->id_bloc, bloc->horodatage, bloc->data, bloc->prev_hash, bloc->nonce);

    /* The text does not fit in the buffer */
    if (longueur < 0 || longueur >= (int)sizeof(texte)) {
        return -1;
    }

    /* Compute the hash: 32 bytes */
    sha256_init(&ctx);
    sha256_update(&ctx, (BYTE *)texte, longueur);
    sha256_final(&ctx, hash_binaire);

    /* Write each byte as 2 hexadecimal characters */
    for (i = 0; i < SHA256_BLOCK_SIZE; i++) {
        sprintf(resultat + i * 2, "%02x", hash_binaire[i]);
    }
    resultat[TAILLE_HASH] = '\0';

    return 0;
}

/**
 * Checks the proof of work of a hash
 *
 * @param hash the hash to check (64 hexadecimal characters)
 * @param difficulte number of leading zeros required
 * @return 1 if the hash starts with enough zeros, 0 otherwise
 */
static int hash_valide(const char *hash, int difficulte) {
    int i;

    for (i = 0; i < difficulte; i++) {
        if (hash[i] != '0') {
            return 0;
        }
    }
    return 1;
}

/**
 * Fills a string with 64 zeros (previous hash of the genesis)
 *
 * @param chaine output buffer (at least 65 chars)
 */
static void remplir_zeros(char *chaine) {
    int i;

    for (i = 0; i < TAILLE_HASH; i++) {
        chaine[i] = '0';
    }
    chaine[TAILLE_HASH] = '\0';
}

/**
 * Creates the chain with its genesis block
 *
 * @param bc the chain to initialize
 * @param difficulte number of leading zeros required in a hash
 * @return 0 on success, -1 on error
 */
int bc_initialiser(Blockchain *bc, int difficulte) {
    char data[TAILLE_DATA];
    Bloc *genesis;

    if (bc == NULL || difficulte < 0 || difficulte > TAILLE_HASH) {
        return -1;
    }

    bc->premier = NULL;
    bc->dernier = NULL;
    bc->taille = 0;
    bc->difficulte = difficulte;

    /* The difficulty is written in the data of the genesis */
    snprintf(data, sizeof(data), "GENESIS|SERVEUR|%d", difficulte);

    genesis = bc_creer_bloc(bc, data, (long)time(NULL));
    if (genesis == NULL) {
        return -1;
    }
    bc_ajouter_bloc(bc, genesis);

    return 0;
}

/**
 * Creates and mines a block, without adding it to the chain
 *
 * @param bc the chain the block will follow
 * @param data the action stored in the block
 * @param horodatage creation time of the block
 * @return the mined block, or NULL on error
 */
Bloc *bc_creer_bloc(const Blockchain *bc, const char *data, long horodatage) {
    Bloc *bloc;

    if (bc == NULL || data == NULL || strlen(data) >= TAILLE_DATA) {
        return NULL;
    }

    bloc = malloc(sizeof(Bloc));
    if (bloc == NULL) {
        return NULL;
    }

    bloc->id_bloc = bc->taille;
    bloc->horodatage = horodatage;
    strcpy(bloc->data, data);
    bloc->suivant = NULL;

    /* The genesis has no previous block: 64 zeros */
    if (bc->dernier == NULL) {
        remplir_zeros(bloc->prev_hash);
    } else {
        strcpy(bloc->prev_hash, bc->dernier->hash);
    }

    /* Mining: increase the nonce until the hash starts with enough zeros */
    bloc->nonce = 0;
    while (1) {
        if (calculer_hash(bloc, bloc->hash) != 0) {
            free(bloc);
            return NULL;
        }
        if (hash_valide(bloc->hash, bc->difficulte)) {
            break;
        }
        bloc->nonce++;
    }

    return bloc;
}

/**
 * Adds an already mined block at the end of the chain
 *
 * @param bc the chain
 * @param bloc the mined block to add
 */
void bc_ajouter_bloc(Blockchain *bc, Bloc *bloc) {
    bloc->suivant = NULL;

    if (bc->premier == NULL) {
        bc->premier = bloc;
    } else {
        bc->dernier->suivant = bloc;
    }
    bc->dernier = bloc;
    bc->taille++;
}

/**
 * Marks a verification result as invalid
 *
 * @param res the result to fill
 * @param id the id of the invalid block
 * @param raison the reason of the anomaly
 */
static void signaler(ResultatVerif *res, long id, const char *raison) {
    res->valide = 0;
    res->id_invalide = id;
    strncpy(res->raison, raison, TAILLE_RAISON - 1);
    res->raison[TAILLE_RAISON - 1] = '\0';
}

/**
 * Verifies the whole chain and reports the first invalid block
 *
 * @param bc the chain to verify
 * @return a result with the validity, the invalid block id and the reason
 */
ResultatVerif bc_verifier(const Blockchain *bc) {
    ResultatVerif res;
    const Bloc *courant;
    const Bloc *precedent = NULL;
    char hash_recalcule[TAILLE_HASH + 1];
    char zeros[TAILLE_HASH + 1];
    int difficulte = 0;
    long n = 0;

    res.valide = 1;
    res.id_invalide = -1;
    res.raison[0] = '\0';

    remplir_zeros(zeros);

    /* Empty chain: there is no genesis */
    if (bc == NULL || bc->premier == NULL) {
        signaler(&res, 0, "genesis absent");
        return res;
    }

    courant = bc->premier;
    while (courant != NULL) {

        /* 1. Genesis: block 0, null previous hash, readable difficulty */
        if (n == 0) {
            if (courant->id_bloc != 0
                || strcmp(courant->prev_hash, zeros) != 0
                || sscanf(courant->data, "GENESIS|SERVEUR|%d", &difficulte) != 1
                || difficulte < 0 || difficulte > TAILLE_HASH) {
                signaler(&res, courant->id_bloc, "genesis invalide");
                return res;
            }
        }

        /* 2. Continuity: the n-th block has the id n */
        if (courant->id_bloc != n) {
            signaler(&res, courant->id_bloc, "identifiant non continu");
            return res;
        }

        /* 3. The recomputed hash must be equal to the stored hash */
        if (calculer_hash(courant, hash_recalcule) != 0
            || strcmp(hash_recalcule, courant->hash) != 0) {
            signaler(&res, courant->id_bloc, "hash different du hash stocke");
            return res;
        }

        /* 4. Link: prev_hash must be the hash of the previous block */
        if (precedent != NULL && strcmp(courant->prev_hash, precedent->hash) != 0) {
            signaler(&res, courant->id_bloc, "chainage rompu");
            return res;
        }

        /* 5. Proof of work, with the difficulty written in the genesis */
        if (!hash_valide(courant->hash, difficulte)) {
            signaler(&res, courant->id_bloc, "preuve de travail invalide");
            return res;
        }

        precedent = courant;
        courant = courant->suivant;
        n++;
    }

    return res;
}

/**
 * Frees all the blocks of the chain
 *
 * @param bc the chain to free
 */
void bc_liberer(Blockchain *bc) {
    Bloc *courant = bc->premier;
    Bloc *suivant;

    while (courant != NULL) {
        suivant = courant->suivant;
        free(courant);
        courant = suivant;
    }

    bc->premier = NULL;
    bc->dernier = NULL;
    bc->taille = 0;
}