#ifndef BLOCKCHAIN_H
#define BLOCKCHAIN_H

#include <stdint.h>

#define TAILLE_HASH 64
#define TAILLE_DATA 1024
#define TAILLE_RAISON 64
#define BC_DIFFICULTE_DEFAUT 4

/* The block fields saved in PostgreSQL. The link only exists in memory. */
typedef struct Bloc {
    int64_t id_bloc;
    int64_t horodatage;
    char data[TAILLE_DATA];
    char prev_hash[TAILLE_HASH + 1];
    int64_t nonce;
    char hash[TAILLE_HASH + 1];
    struct Bloc *suivant;
} Bloc;

/* Initialize with {0}. The chain owns the blocks it contains. */
typedef struct {
    Bloc *premier;
    Bloc *dernier;
    int64_t taille;
    int difficulte;
} Blockchain;

/* Position of the first invalid block, or -1 on success. */
typedef struct {
    int valide;
    int64_t id_invalide;
    char raison[TAILLE_RAISON];
} ResultatVerif;

/**
 * Hash id|timestamp|data|prev_hash|nonce without the terminating zero byte.
 * Write 64 lowercase hex digits and a terminator. Return 0 on success.
 */
int calculer_hash(const Bloc *bloc, char *resultat);

/**
 * Mine and append the genesis block to an empty chain.
 * Use BC_DIFFICULTE_DEFAUT for a normal run. Return 0 on success or -1 on error.
 */
int bc_initialiser(Blockchain *bc, int difficulte);

/**
 * Mine the next block without changing the chain. Return NULL on failure.
 * The caller owns the block until a successful bc_ajouter_bloc call.
 */
Bloc *bc_creer_bloc(const Blockchain *bc, const char *data, int64_t horodatage);

/**
 * Append a block with suivant set to NULL. On success, the chain owns it.
 * Return 0 on success or -1 on error. To reload, append the saved blocks in
 * order, then call bc_verifier before replaying their actions.
 * Keep the server write lock from mining through SQL commit and append.
 */
int bc_ajouter_bloc(Blockchain *bc, Bloc *bloc);

/**
 * Verify genesis, indices, hashes, links and proof of work. Read the
 * difficulty from genesis and report the first invalid position.
 */
ResultatVerif bc_verifier(const Blockchain *bc);

/** Free all owned blocks and reset the chain to its empty state. */
void bc_liberer(Blockchain *bc);

#endif