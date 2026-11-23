#ifndef BLOCKCHAIN_H
#define BLOCKCHAIN_H

#define TAILLE_HASH 64
#define TAILLE_DATA 1024
#define TAILLE_RAISON 64

/* One block of the chain */
typedef struct Bloc {
    long id_bloc;
    long horodatage;
    char data[TAILLE_DATA];
    char prev_hash[TAILLE_HASH + 1];
    long nonce;
    char hash[TAILLE_HASH + 1];
    struct Bloc *suivant;
} Bloc;

/* The chain: a linked list of blocks */
typedef struct {
    Bloc *premier;
    Bloc *dernier;
    long taille;
    int difficulte;
} Blockchain;

/* Result of the chain verification */
typedef struct {
    int valide;
    long id_invalide;
    char raison[TAILLE_RAISON];
} ResultatVerif;

/**
 * Computes the SHA-256 hash of a block
 *
 * @param bloc the block to hash
 * @param resultat output buffer for the hash (at least 65 chars)
 * @return 0 on success, -1 if the text to hash is too long
 */
int calculer_hash(const Bloc *bloc, char *resultat);

/**
 * Creates the chain with its genesis block
 *
 * @param bc the chain to initialize
 * @param difficulte number of leading zeros required in a hash
 * @return 0 on success, -1 on error
 */
int bc_initialiser(Blockchain *bc, int difficulte);

/**
 * Creates and mines a block, without adding it to the chain
 *
 * @param bc the chain the block will follow
 * @param data the action stored in the block
 * @param horodatage creation time of the block
 * @return the mined block, or NULL on error
 */
Bloc *bc_creer_bloc(const Blockchain *bc, const char *data, long horodatage);

/**
 * Adds an already mined block at the end of the chain
 *
 * @param bc the chain
 * @param bloc the mined block to add
 */
void bc_ajouter_bloc(Blockchain *bc, Bloc *bloc);

/**
 * Verifies the whole chain and reports the first invalid block
 *
 * @param bc the chain to verify
 * @return a result with the validity, the invalid block id and the reason
 */
ResultatVerif bc_verifier(const Blockchain *bc);

/**
 * Frees all the blocks of the chain
 *
 * @param bc the chain to free
 */
void bc_liberer(Blockchain *bc);

#endif