#include <stdio.h>
#include <string.h>
#include <openssl/sha.h>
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
    unsigned char hash_binaire[SHA256_DIGEST_LENGTH];
    int longueur;
    int i;

    /* Build the text: id|timestamp|data|prev_hash|nonce */
    longueur = snprintf(texte, sizeof(texte), "%ld|%ld|%s|%s|%ld", bloc->id_bloc, bloc->horodatage, bloc->data, bloc->prev_hash, bloc->nonce);

    /* The text does not fit in the buffer */
    if (longueur < 0 || longueur >= (int)sizeof(texte)) {
        return -1;
    }

    /* Compute the hash: 32 bytes */
    SHA256((unsigned char *)texte, longueur, hash_binaire);

    /* Write each byte as 2 hexadecimal characters */
    for (i = 0; i < SHA256_DIGEST_LENGTH; i++) {
        sprintf(resultat + i * 2, "%02x", hash_binaire[i]);
    }
    resultat[TAILLE_HASH] = '\0';

    return 0;
}