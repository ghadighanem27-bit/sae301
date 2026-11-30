#ifndef TEST_SIMULATION_H
#define TEST_SIMULATION_H
#include "controleur/battle.h"
#include "controleur/valeur.h"
#include "controleur/legitimation.h"
#include "controleur/inactivation.h"
#include "sha256.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Shared in-memory fixture. No network, database or production mining. */
#define NB_CARTES 6
#define MAX_BLOCS 512
typedef enum { JOURNAL_BATTLE, JOURNAL_RECOMMANDATION, JOURNAL_CREATION,
    JOURNAL_LEGITIMATION, JOURNAL_STATUT } JournalType;
typedef struct {
    JournalType type;
    char texte[CARTES_ACTION_MAX + 1];
    char hash[65];
    RecommandationAction action;
} Entree;
typedef struct {
    int rejeu, silencieux, echec_stockage;
    Connexion utilisateur;
    int64_t heure;
    size_t nombre;
    Entree journal[MAX_BLOCS];
    CRYPTO_RWLOCK *verrou_chaine;
    CRYPTO_RWLOCK *verrou;
    Recommandations *recommandations;
    Battles *battles;
    Legitimations *legitimations;
    Inactivations *inactivations;
    Carte *cartes[NB_CARTES + MAX_BLOCS];
    size_t nombre_cartes;
    CartesCompteur compteur;
    Compte comptes[64];
    size_t nombre_comptes;
} Simulation;

int trouver_compte(void *ctx, const char *cle, Compte *sortie);
ComptesResultat inscrire(Simulation *s, const char *pseudo, const char *mdp);
Connexion connexion(Simulation *s, const char *pseudo);
Carte *carte(Simulation *s, uint64_t id);
void liberer(Simulation *s);
int initialiser(Simulation *s);
CartesResultat creer(Simulation *s, const char *commande);
void etat_cartes(Simulation *s, char texte[65]);
int redemarrer(Simulation *s);
int preparer_scenario(Simulation *s);
size_t nombre_blocs(Simulation *s, const char *prefixe);
void repeter(char *sortie, const char *caractere, size_t nombre_caracteres);
size_t valeur_utilisateur(Simulation *s, const char *pseudo);
int nombre(const char *texte, uint64_t *v);
/* Return the number of random draws made by the simulation double. */
unsigned simulation_tirages(void);
#endif
