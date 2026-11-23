#include <stdint.h>
#include <stdbool.h>

#define HASH_LENGTH 64 // Longueur d'un hash SHA-256 en hexadécimal (64 caractères)
#define MAX_DATA_SIZE 1024 // Taille maximale du champ data

typedef struct Block {
    uint64_t id_bloc;
    int64_t timestamp;
    char data[MAX_DATA_SIZE];
    char prev_hash[HASH_LENGTH];
    uint64_t nonce;
    char hash[HASH_LENGTH];
    struct Block *next;
} Block;

