#include <stdint.h>
#include <stdbool.h>
#include "blockchain.h"
#include "sha256.h"
#include <stdio.h>
#include <inttypes.h>

#define HASH_LENGTH 64 // Longueur d'un hash SHA-256 en hexadécimal (64 caractères)
#define MAX_DATA_SIZE 1024 // Taille maximale du champ data

typedef struct Block {
    uint64_t id_bloc;
    int64_t timestamp;
    char data[MAX_DATA_SIZE];
    char prev_hash[HASH_LENGTH + 1];
    uint64_t nonce;
    char hash[HASH_LENGTH + 1];
    struct Block *next;
} Block;

void compute_block_hash(Block *block, char output_hash[HASH_LENGTH + 1]) {
    char texte_a_hacher[MAX_DATA_SIZE + 256];
    int taille = sprintf(texte_a_hacher, "%lu|%ld|%s|%s|%lu", block->id_bloc, block->timestamp, block->data, block->prev_hash, block->nonce);

    SHA256_CTX ctx;
    unsigned char hash_binaire[32];

    sha256_init(&ctx);
    sha256_update(&ctx, (unsigned char *)texte_a_hacher, taille);
    sha256_final(&ctx, hash_binaire);

    for (int i = 0; i < 32; i++) {
        sprintf(&output_hash[i * 2], "%02x", hash_binaire[i]);
    }
    output_hash[64] = '\0';
}

// fonction qui vérifie si le hash commence par 'difficulte' zéros
bool has_valid_pow(char hash[HASH_LENGTH + 1], int difficulte) {
    for (int i = 0; i < difficulte; i++) {
        if (hash[i] != '0') {
            return false;
        }
    }
    return true;
}

// fait tourner le nonce jusqu'à trouver un hash valide
void mine_block(Block *block, int difficulte) {
    block->nonce = 0;
    compute_block_hash(block, block->hash);

    while (!has_valid_pow(block->hash, difficulte)) {
        block->nonce++;
        compute_block_hash(block, block->hash);
    }
}