#include "controleur/legitimation.h"
#include "controleur/valeur.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static unsigned verifications;
#define VERIFIER(condition) do { assert(condition); ++verifications; } while (0)
typedef struct {
    unsigned nombre;
    int echec;
    char actions[64][96];
    char hash[65];
    Legitimations *legitimations;
} Stockage;
typedef struct {
    int sessions;
    CRYPTO_RWLOCK *verrou_chaine;
    CRYPTO_RWLOCK *verrou;
    Stockage stockage;
    Legitimations *legitimations;
    Recommandations *recommandations;
    Carte *cartes[6];
} Test;
/* Record an action unless the unit fixture simulates a storage failure.
 * Also verify that state reads remain unblocked during persistence/mining. */
static int enregistrer(void *ctx, const char *action, size_t taille, char hash[65])
{
    Stockage *s = ctx;
    if (s->legitimations)
        (void)legitimations_est_legitime(s->legitimations, "alice", 1);
    if (s->echec) return 0;
    assert(taille == strlen(action) && taille < 96 && s->nombre < 64);
    strcpy(s->actions[s->nombre++], action);
    /* Fake hash used only by this storage double. */
    snprintf(s->hash, sizeof s->hash, "%064x", s->nombre);
    memcpy(hash, s->hash, 65);
    return 1;
}
/* Accept fixture card creation without writing a journal entry. */
static int enregistrer_carte(void *ctx, const char *action, size_t taille)
{ (void)ctx; return action && taille; }
/* Accept recommendation persistence in the unit fixture. */
static int enregistrer_rec(void *ctx, const RecommandationAction *action)
{ (void)ctx; return action != NULL; }
/* Build the cards, controllers and distinct chain/state locks for the unit fixture. */
static void ouvrir(Test *t)
{
    CartesCompteur compteur = {1, NULL, NULL};
    CarteChamps champs = {"Titre", "  NEW   York  ", " Etats   Unis ", "Description", "", ""};
    static const char *const villes[] = {
        "  NEW   York  ", "new york", "Nice", "new york", "Ni\303\247e", "nice"
    };
    static const char *const pays[] = {
        " Etats   Unis ", "etats unis", "etats unis", "France", "etats unis", "etats unis"
    };
    unsigned i;
    memset(t, 0, sizeof *t);
    t->verrou_chaine = CRYPTO_THREAD_lock_new();
    t->verrou = CRYPTO_THREAD_lock_new();
    t->legitimations = legitimations_creer((Comptes *)&t->sessions, t->verrou_chaine, t->verrou,
        enregistrer, &t->stockage);
    t->stockage.legitimations = t->legitimations;
    t->recommandations = recommandations_creer((Comptes *)&t->sessions, t->verrou_chaine,
        t->verrou, enregistrer_rec, NULL);
    assert(t->verrou_chaine && t->verrou && t->legitimations && t->recommandations);
    for (i = 0; i < 6; ++i) {
        champs.ville = villes[i]; champs.pays = pays[i];
        assert(cartes_creer(&compteur, "alice", &champs, enregistrer_carte, NULL,
            &t->cartes[i]) == CARTES_OK);
    }
}
/* Release controllers, borrowed cards and fixture locks. */
static void fermer(Test *t)
{
    unsigned i;
    legitimations_detruire(t->legitimations); recommandations_detruire(t->recommandations);
    for (i = 0; i < 6; ++i) carte_detruire(t->cartes[i]);
    CRYPTO_THREAD_lock_free(t->verrou);
    CRYPTO_THREAD_lock_free(t->verrou_chaine);
}
/* Apply a card-status fixture under the shared lock. */
static void statut(Test *t, unsigned i, CarteStatut s)
{
    CRYPTO_THREAD_write_lock(t->verrou);
    assert(carte_appliquer_statut(t->cartes[i], s));
    CRYPTO_THREAD_unlock(t->verrou);
}
/* Set a battle-reservation fixture under the shared lock. */
static void battle(Test *t, int reservee)
{
    CRYPTO_THREAD_write_lock(t->verrou);
    carte_reserver_battle(t->cartes[0], reservee);
    CRYPTO_THREAD_unlock(t->verrou);
}
/* Check authorization, city normalization, duplicate cards and archived limits. */
static void test_legitimation(void)
{
    Test t;
    LegitimationVue v;
    ouvrir(&t);
    VERIFIER(legitimations_legitimer(t.legitimations, 0, t.cartes[0]) == LEGITIMATIONS_NON_AUTHENTIFIE);
    VERIFIER(legitimations_legitimer(t.legitimations, 1, NULL) == LEGITIMATIONS_CARTE_ABSENTE);
    statut(&t, 0, INACTIVE);
    VERIFIER(legitimations_legitimer(t.legitimations, 1, t.cartes[0]) == LEGITIMATIONS_CARTE_INACTIVE);
    statut(&t, 0, ACTIVE);
    t.stockage.echec = 1;
    VERIFIER(legitimations_legitimer(t.legitimations, 2, t.cartes[0]) == LEGITIMATIONS_STOCKAGE);
    VERIFIER(!legitimations_est_legitime(t.legitimations, "bruno", 1));
    VERIFIER(!legitimations_lire(t.legitimations, 0, &v) && !t.stockage.nombre);
    t.stockage.echec = 0;
    battle(&t, 1); /* RM-19 remains allowed during a battle. */
    VERIFIER(legitimations_legitimer(t.legitimations, 2, t.cartes[0]) == LEGITIMATIONS_OK);
    battle(&t, 0);
    VERIFIER(!strcmp(t.stockage.actions[0], "LEGITIMATION|bruno|1"));
    VERIFIER(legitimations_est_legitime(t.legitimations, "BRUNO", 1));
    VERIFIER(!legitimations_est_legitime(t.legitimations, "alice", 1));
    VERIFIER(!legitimations_est_legitime(t.legitimations, "bruno", 2));
    VERIFIER(legitimations_legitimer(t.legitimations, 2, t.cartes[0]) == LEGITIMATIONS_DEJA_LEGITIME);
    VERIFIER(legitimations_legitimer(t.legitimations, 2, t.cartes[1]) == LEGITIMATIONS_OK);
    VERIFIER(legitimations_legitimer(t.legitimations, 2, t.cartes[2]) == LEGITIMATIONS_AUTRE_VILLE);
    VERIFIER(legitimations_legitimer(t.legitimations, 2, t.cartes[3]) == LEGITIMATIONS_AUTRE_VILLE);
    VERIFIER(legitimations_legitimer(t.legitimations, 3, t.cartes[2]) == LEGITIMATIONS_OK);
    VERIFIER(legitimations_legitimer(t.legitimations, 3, t.cartes[4]) == LEGITIMATIONS_AUTRE_VILLE);
    VERIFIER(legitimations_legitimer(t.legitimations, 3, t.cartes[5]) == LEGITIMATIONS_OK);
    statut(&t, 0, ARCHIVEE);
    VERIFIER(legitimations_legitimer(t.legitimations, 2, t.cartes[2]) == LEGITIMATIONS_AUTRE_VILLE);
    statut(&t, 1, INACTIVE); /* INACTIVE cards still count towards the city limit. */
    VERIFIER(legitimations_legitimer(t.legitimations, 2, t.cartes[2]) == LEGITIMATIONS_AUTRE_VILLE);
    statut(&t, 1, ARCHIVEE);
    VERIFIER(legitimations_legitimer(t.legitimations, 2, t.cartes[2]) == LEGITIMATIONS_OK);
    VERIFIER(legitimations_est_legitime(t.legitimations, "bruno", 1));
    VERIFIER(legitimations_legitimer(t.legitimations, 4, t.cartes[0]) == LEGITIMATIONS_CARTE_ARCHIVEE);
    fermer(&t);
}
/* Check claims, badges, storage failures and preserved ownership values. */
static void test_transfert_badge(void)
{
    Test t;
    char sceau[65];
    const Carte *cartes[6];
    size_t valeur, ancien, nouveau, i;
    unsigned nombre;
    ouvrir(&t);
    for (i = 0; i < 6; ++i) cartes[i] = t.cartes[i];
    VERIFIER(legitimations_revendiquer(t.legitimations, 0, t.cartes[0]) == LEGITIMATIONS_NON_AUTHENTIFIE);
    VERIFIER(legitimations_authentifier(t.legitimations, 0, t.cartes[0], sceau) == LEGITIMATIONS_NON_AUTHENTIFIE);
    VERIFIER(!*sceau);
    VERIFIER(legitimations_revendiquer(t.legitimations, 2, t.cartes[0]) == LEGITIMATIONS_NON_LEGITIME);
    VERIFIER(legitimations_authentifier(t.legitimations, 2, t.cartes[0], sceau) == LEGITIMATIONS_NON_LEGITIME);
    VERIFIER(legitimations_legitimer(t.legitimations, 2, t.cartes[0]) == LEGITIMATIONS_OK);
    VERIFIER(legitimations_legitimer(t.legitimations, 1, t.cartes[0]) == LEGITIMATIONS_OK);
    VERIFIER(legitimations_revendiquer(t.legitimations, 1, t.cartes[0]) == LEGITIMATIONS_DEJA_PROPRIETAIRE);
    VERIFIER(recommandations_recommander(t.recommandations, 3, t.cartes[0]) == RECOMMANDATIONS_OK);
    statut(&t, 0, INACTIVE);
    VERIFIER(legitimations_revendiquer(t.legitimations, 2, t.cartes[0]) == LEGITIMATIONS_CARTE_INACTIVE);
    VERIFIER(legitimations_authentifier(t.legitimations, 2, t.cartes[0], sceau) == LEGITIMATIONS_CARTE_INACTIVE);
    statut(&t, 0, ACTIVE);
    battle(&t, 1);
    VERIFIER(legitimations_revendiquer(t.legitimations, 2, t.cartes[0]) == LEGITIMATIONS_BATTLE_EN_COURS);
    /* RM-21 allows authentication during a battle. */
    t.stockage.echec = 1; nombre = t.stockage.nombre;
    VERIFIER(legitimations_authentifier(t.legitimations, 2, t.cartes[0], sceau) == LEGITIMATIONS_STOCKAGE);
    VERIFIER(!carte_lire(t.cartes[0]).verifiee && !*sceau && t.stockage.nombre == nombre);
    t.stockage.echec = 0;
    VERIFIER(legitimations_authentifier(t.legitimations, 2, t.cartes[0], sceau) == LEGITIMATIONS_OK);
    VERIFIER(carte_lire(t.cartes[0]).verifiee && !strcmp(sceau, t.stockage.hash));
    VERIFIER(!strcmp(t.stockage.actions[t.stockage.nombre - 1], "AUTHENTIFICATION|bruno|1"));
    VERIFIER(legitimations_authentifier(t.legitimations, 1, t.cartes[0], sceau) == LEGITIMATIONS_DEJA_AUTHENTIFIEE);
    VERIFIER(!*sceau);
    battle(&t, 0);
    t.stockage.echec = 1;
    VERIFIER(legitimations_revendiquer(t.legitimations, 2, t.cartes[0]) == LEGITIMATIONS_STOCKAGE);
    VERIFIER(!strcmp(carte_lire(t.cartes[0]).proprietaire, "alice"));
    t.stockage.echec = 0;
    VERIFIER(legitimations_revendiquer(t.legitimations, 2, t.cartes[0]) == LEGITIMATIONS_OK);
    VERIFIER(!strcmp(carte_lire(t.cartes[0]).proprietaire, "bruno"));
    VERIFIER(!strcmp(carte_lire(t.cartes[0]).createur, "alice"));
    VERIFIER(!strcmp(t.stockage.actions[t.stockage.nombre - 1], "REVENDICATION|bruno|1"));
    VERIFIER(carte_lire(t.cartes[0]).verifiee && recommandations_actives(t.recommandations, 1) == 1);
    CRYPTO_THREAD_read_lock(t.verrou);
    VERIFIER(valeurs_calculer_carte(t.recommandations, t.cartes[0], &valeur) && valeur == 1);
    VERIFIER(valeurs_apres_changement_proprietaire(t.recommandations, cartes,
        6, "alice", "bruno", &ancien, &nouveau) && ancien == 0 && nouveau == 1);
    CRYPTO_THREAD_unlock(t.verrou);
    VERIFIER(legitimations_est_legitime(t.legitimations, "alice", 1));
    VERIFIER(legitimations_est_legitime(t.legitimations, "bruno", 1));
    VERIFIER(legitimations_revendiquer(t.legitimations, 1, t.cartes[0]) == LEGITIMATIONS_OK);
    VERIFIER(!strcmp(carte_lire(t.cartes[0]).proprietaire, "alice"));
    statut(&t, 0, ARCHIVEE);
    VERIFIER(!carte_lire(t.cartes[0]).verifiee);
    VERIFIER(legitimations_authentifier(t.legitimations, 2, t.cartes[0], sceau) == LEGITIMATIONS_CARTE_ARCHIVEE);
    VERIFIER(legitimations_revendiquer(t.legitimations, 2, t.cartes[0]) == LEGITIMATIONS_CARTE_ARCHIVEE);
    fermer(&t);
}
/* Check chronological replay, stable hashes and rejection of malformed actions. */
static void test_rejeu(void)
{
    Test t, restaure;
    char sceau[65], hash[65];
    LegitimationVue v, w;
    unsigned i, nombre;
    static const char *const invalides[] = {
        "", "LEGITIMATION", "CLAIM|bruno|1", "LEGITIMATION|bruno|0",
        "LEGITIMATION|bruno|01", "LEGITIMATION|bruno|-1",
        "LEGITIMATION|bruno|18446744073709551616", "LEGITIMATION|bruno|1|extra",
        "LEGITIMATION|bruno|1\n", "LEGITIMATION||1", "LEGITIMATION|a|1"
    };
    ouvrir(&t); ouvrir(&restaure);
    VERIFIER(legitimations_legitimer(t.legitimations, 2, t.cartes[0]) == LEGITIMATIONS_OK);
    VERIFIER(legitimations_authentifier(t.legitimations, 2, t.cartes[0], sceau) == LEGITIMATIONS_OK);
    VERIFIER(legitimations_revendiquer(t.legitimations, 2, t.cartes[0]) == LEGITIMATIONS_OK);
    for (i = 0; i < t.stockage.nombre; ++i) {
        VERIFIER(legitimations_lire(t.legitimations, i, &v));
        VERIFIER(legitimations_rejouer(restaure.legitimations, t.stockage.actions[i], v.hash,
            restaure.cartes[0]) == LEGITIMATIONS_OK);
        VERIFIER(legitimations_lire(restaure.legitimations, i, &w));
        VERIFIER(v.type == w.type && v.carte_id == w.carte_id &&
            !strcmp(v.auteur, w.auteur) && !strcmp(v.hash, w.hash));
    }
    VERIFIER(!restaure.stockage.nombre); /* Replay must not append new actions. */
    VERIFIER(carte_lire(restaure.cartes[0]).verifiee);
    VERIFIER(!strcmp(carte_lire(restaure.cartes[0]).proprietaire, "bruno"));
    VERIFIER(legitimations_legitimer(restaure.legitimations, 2, restaure.cartes[2]) == LEGITIMATIONS_AUTRE_VILLE);
    VERIFIER(legitimations_rejouer(restaure.legitimations, t.stockage.actions[0], sceau,
        restaure.cartes[0]) == LEGITIMATIONS_DEJA_LEGITIME);
    statut(&t, 0, ARCHIVEE); statut(&restaure, 0, ARCHIVEE);
    VERIFIER(!carte_lire(restaure.cartes[0]).verifiee);
    VERIFIER(legitimations_est_legitime(restaure.legitimations, "bruno", 1));
    VERIFIER(legitimations_legitimer(t.legitimations, 2, t.cartes[2]) == LEGITIMATIONS_OK);
    VERIFIER(legitimations_rejouer(restaure.legitimations, t.stockage.actions[t.stockage.nombre - 1],
        t.stockage.hash, restaure.cartes[2]) == LEGITIMATIONS_OK);
    VERIFIER(!restaure.stockage.nombre && legitimations_est_legitime(restaure.legitimations, "bruno", 3));
    nombre = t.stockage.nombre;
    for (i = 0; i < sizeof invalides / sizeof *invalides; ++i)
        VERIFIER(legitimations_rejouer(t.legitimations, invalides[i], sceau, t.cartes[0]) == LEGITIMATIONS_INVALIDES);
    VERIFIER(legitimations_rejouer(t.legitimations, "LEGITIMATION|chloe|2", sceau, t.cartes[0]) == LEGITIMATIONS_CARTE_ABSENTE);
    VERIFIER(legitimations_rejouer(t.legitimations, "LEGITIMATION|chloe|1", "abc", t.cartes[0]) == LEGITIMATIONS_INVALIDES);
    memset(hash, 'g', 64); hash[64] = 0;
    VERIFIER(legitimations_rejouer(t.legitimations, "LEGITIMATION|chloe|1", hash, t.cartes[0]) == LEGITIMATIONS_INVALIDES);
    /* Uppercase hex hashes must be rejected per docs/architecture.md section 4.1. */
    memset(hash, 'A', 64); hash[64] = 0;
    VERIFIER(legitimations_rejouer(t.legitimations, "LEGITIMATION|chloe|1", hash, t.cartes[0]) == LEGITIMATIONS_INVALIDES);
    /* Verify Unicode NBSP normalization in carte_normaliser_texte. */
    {
        char norm[241];
        carte_normaliser_texte("\xc2\xa0NEW\xc2\xa0\xc2\xa0York\xc2\xa0", norm);
        VERIFIER(!strcmp(norm, "new york"));
    }
    VERIFIER(t.stockage.nombre == nombre && !legitimations_lire(t.legitimations, nombre, &v));
    fermer(&restaure); fermer(&t);
}
/* Run the unit-test groups and report the result. */
int main(void)
{
    test_legitimation(); test_transfert_badge(); test_rejeu();
    printf("RM-19 a RM-21 : %u verifications reussies.\n", verifications);
    return 0;
}
