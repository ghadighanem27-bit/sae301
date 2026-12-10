#include "blockchain.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** Check which block failed and why. */
static void verifier_anomalie(const Blockchain *bc, int64_t position, const char *raison)
{
    ResultatVerif resultat = bc_verifier(bc);

    assert(!resultat.valide);
    assert(resultat.id_invalide == position);
    assert(strcmp(resultat.raison, raison) == 0);
}

/** Compare the block hash with a known SHA-256 value. */
static void tester_hash(void)
{
    Bloc bloc = {0};
    char hash[TAILLE_HASH + 1];

    bloc.id_bloc = 1;
    bloc.horodatage = INT64_C(1700000000);
    bloc.nonce = 42;
    strcpy(bloc.data, "RECOMMANDER|alice|7");
    memset(bloc.prev_hash, '0', TAILLE_HASH);
    assert(calculer_hash(&bloc, hash) == 0);
    assert(strcmp(hash, "788ea3fc9b4a1a324d1b9814d8f486225d8e07047aadff8a57698b189f58142a") == 0);

    memset(bloc.data, 'x', sizeof bloc.data);
    assert(calculer_hash(&bloc, hash) == -1);
}

/** Mine two blocks and reload copies as if they came from the database. */
static void tester_creation_et_chargement(void)
{
    Blockchain bc = {0};
    Blockchain chargee = {0};
    Bloc *bloc;

    verifier_anomalie(&bc, 0, "genesis absent");
    assert(bc_initialiser(&bc, -1) == -1);
    assert(bc_initialiser(&bc, BC_DIFFICULTE_DEFAUT) == 0);
    assert(bc_initialiser(&bc, 1) == -1);
    assert(strcmp(bc.premier->data, "GENESIS|SERVEUR|4") == 0);
    assert(strncmp(bc.premier->hash, "0000", 4) == 0);

    bloc = bc_creer_bloc(&bc, "RECOMMANDER|alice|7", INT64_C(1700000000));
    assert(bloc);
    assert(bc.taille == 1);
    assert(strcmp(bloc->prev_hash, bc.premier->hash) == 0);
    assert(strncmp(bloc->hash, "0000", 4) == 0);
    assert(bc_ajouter_bloc(&bc, bloc) == 0);
    assert(bc_ajouter_bloc(&bc, bloc) == -1);
    assert(bc_verifier(&bc).valide);

    for (const Bloc *source = bc.premier; source; source = source->suivant) {
        Bloc *copie = malloc(sizeof *copie);
        assert(copie);
        *copie = *source;
        copie->suivant = NULL;
        assert(bc_ajouter_bloc(&chargee, copie) == 0);
    }
    assert(bc_verifier(&chargee).valide);
    assert(chargee.difficulte == BC_DIFFICULTE_DEFAUT);
    assert(chargee.dernier->nonce == bloc->nonce);
    assert(strcmp(chargee.dernier->hash, bloc->hash) == 0);
    bc_liberer(&bc);
    bc_liberer(&chargee);
    assert(bc.premier == NULL && bc.dernier == NULL && bc.taille == 0);
    assert(bc_initialiser(&bc, 0) == 0);
    bc_liberer(&bc);
}

/** Change one field at a time and check that verification catches it. */
static void tester_alterations(void)
{
    Blockchain bc = {0};
    Bloc *bloc;
    char ancien;

    assert(bc_initialiser(&bc, 1) == 0);
    bloc = bc_creer_bloc(&bc, "RECOMMANDER|alice|7", INT64_C(1700000000));
    assert(bloc && bc_ajouter_bloc(&bc, bloc) == 0);
    assert(bc_verifier(&bc).valide);

    strcpy(bloc->data, "RECOMMANDER|alice|8");
    verifier_anomalie(&bc, 1, "hash different du hash stocke");
    strcpy(bloc->data, "RECOMMANDER|alice|7");

    ancien = bloc->prev_hash[0];
    bloc->prev_hash[0] = 'f';
    verifier_anomalie(&bc, 1, "chainage rompu");
    bloc->prev_hash[0] = ancien;

    bloc->id_bloc = 7;
    verifier_anomalie(&bc, 1, "identifiant non continu");
    bloc->id_bloc = 1;

    strcpy(bc.premier->data, "GENESIS|SERVEUR|1suffixe");
    verifier_anomalie(&bc, 0, "format du genesis invalide");
    strcpy(bc.premier->data, "GENESIS|SERVEUR|01");
    verifier_anomalie(&bc, 0, "format du genesis invalide");
    strcpy(bc.premier->data, "GENESIS|SERVEUR|1");
    assert(bc_verifier(&bc).valide);
    bc_liberer(&bc);
}

/** Reject a correctly hashed block whose nonce does not satisfy proof of work. */
static void tester_preuve_insuffisante(void)
{
    Blockchain bc = {0};
    Bloc *bloc;

    assert(bc_initialiser(&bc, 1) == 0);
    bloc = bc_creer_bloc(&bc, "RECOMMANDER|alice|7", INT64_C(1700000000));
    assert(bloc && bc_ajouter_bloc(&bc, bloc) == 0);

    do {
        bloc->nonce++;
        assert(calculer_hash(bloc, bloc->hash) == 0);
    } while (bloc->hash[0] == '0');

    verifier_anomalie(&bc, 1, "preuve de travail invalide");
    bc_liberer(&bc);
}

/** Run the blockchain checks with real OpenSSL and no database dependencies. */
int main(void)
{
    tester_hash();
    tester_creation_et_chargement();
    tester_alterations();
    tester_preuve_insuffisante();
    puts("Tests blockchain reussis.");
    return 0;
}