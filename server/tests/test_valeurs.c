#include "controleur/valeur.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    int session;
    CRYPTO_RWLOCK *verrou_chaine;
    CRYPTO_RWLOCK *verrou;
    Recommandations *recommandations;
    Carte *a, *b, *c;
    const Carte *cartes[4];
    unsigned passes;
} Test;

/* Accept card persistence in this in-memory unit fixture. */
static int enregistrer_carte(void *ctx, const char *action, size_t taille)
{ (void)ctx; return action && taille; }

/* Accept recommendation persistence and verify reads stay unblocked during mining. */
static int enregistrer_recommandation(void *ctx, const RecommandationAction *action)
{
    Test *t = ctx;
    if (t && t->recommandations)
        (void)recommandations_actives(t->recommandations, action->carte_id);
    return action != NULL;
}

/* Build three cards; deliberately repeat a in the collection. */
static void ouvrir(Test *t)
{
    CartesCompteur compteur = {1, NULL, NULL};
    CarteChamps champs = {"Titre", "Nice", "France", "Description", "", ""};
    memset(t, 0, sizeof *t);
    t->verrou_chaine = CRYPTO_THREAD_lock_new();
    t->verrou = CRYPTO_THREAD_lock_new();
    t->recommandations = recommandations_creer((Comptes *)&t->session, t->verrou_chaine,
        t->verrou, enregistrer_recommandation, t);
    assert(t->verrou_chaine && t->verrou && t->recommandations);
    assert(cartes_creer(&compteur, "alice", &champs, enregistrer_carte, NULL, &t->a) == CARTES_OK);
    assert(cartes_creer(&compteur, "alice", &champs, enregistrer_carte, NULL, &t->b) == CARTES_OK);
    assert(cartes_creer(&compteur, "bruno", &champs, enregistrer_carte, NULL, &t->c) == CARTES_OK);
    t->cartes[0] = t->a; t->cartes[1] = t->b;
    t->cartes[2] = t->c; t->cartes[3] = t->a;
}

/* Release recommendations before their borrowed cards and locks. */
static void fermer(Test *t)
{
    recommandations_detruire(t->recommandations);
    carte_detruire(t->a); carte_detruire(t->b); carte_detruire(t->c);
    CRYPTO_THREAD_lock_free(t->verrou);
    CRYPTO_THREAD_lock_free(t->verrou_chaine);
}

/* Report one completed behavior check. */
static void valider(Test *t, const char *nom)
{ ++t->passes; printf("OK %s\n", nom); }

/* Read a card value under the shared lock and check the expected result. */
static void verifier_carte(Test *t, const Carte *carte, size_t attendu)
{
    size_t valeur;
    CRYPTO_THREAD_read_lock(t->verrou);
    assert(valeurs_recalculer_carte(t->recommandations, carte, &valeur) && valeur == attendu);
    CRYPTO_THREAD_unlock(t->verrou);
}

/* Read an owner value, including the deliberately duplicated card. */
static void verifier_utilisateur(Test *t, const char *pseudo, size_t attendu)
{
    size_t valeur;
    CRYPTO_THREAD_read_lock(t->verrou);
    assert(valeurs_calculer_utilisateur(t->recommandations, t->cartes, 4, pseudo, &valeur));
    assert(valeur == attendu);
    CRYPTO_THREAD_unlock(t->verrou);
}

/* Check distinct authors, inactive history and repudiation without double counting. */
static void test_recommandations(Test *t)
{
    Recommandations *r = t->recommandations;
    verifier_carte(t, t->a, 0); valider(t, "carte sans recommandation");
    assert(recommandations_recommander(r, 1, t->a) == RECOMMANDATIONS_OK);
    assert(recommandations_recommander(r, 2, t->a) == RECOMMANDATIONS_OK);
    assert(recommandations_recommander(r, 3, t->a) == RECOMMANDATIONS_OK);
    verifier_carte(t, t->a, 3); valider(t, "trois utilisateurs distincts");
    assert(recommandations_restaurer(r, "ALICE", 1, 0) == RECOMMANDATIONS_OK);
    assert(recommandations_restaurer(r, "alice", 1, 0) == RECOMMANDATIONS_OK);
    assert(recommandations_restaurer(r, "ALICE", 1, 1) == RECOMMANDATIONS_DEJA_ACTIVE);
    verifier_carte(t, t->a, 3); valider(t, "historique et casse sans double comptage");
    assert(recommandations_repudier(r, 1, t->a) == RECOMMANDATIONS_OK);
    verifier_carte(t, t->a, 2); valider(t, "repudiation");
    assert(recommandations_recommander(r, 1, t->a) == RECOMMANDATIONS_OK);
    verifier_carte(t, t->a, 3); valider(t, "nouvelle recommandation apres repudiation");
    CRYPTO_THREAD_write_lock(t->verrou);
    assert(carte_appliquer_statut(t->a, INACTIVE));
    CRYPTO_THREAD_unlock(t->verrou);
    verifier_carte(t, t->a, 3); valider(t, "carte inactive");
}

/* Check totals against current ownership rather than card creation. */
static void test_proprietaires(Test *t)
{
    size_t ancien, nouveau;
    Recommandations *r = t->recommandations;
    assert(recommandations_restaurer(r, "bruno", 2, 1) == RECOMMANDATIONS_OK);
    assert(recommandations_restaurer(r, "chloe", 3, 1) == RECOMMANDATIONS_OK);
    verifier_utilisateur(t, "ALICE", 4);
    valider(t, "somme cartes actives et inactives avec carte dupliquee");
    verifier_utilisateur(t, "chloe", 0);
    valider(t, "aucune carte et recommandations donnees sans contribution");
    CRYPTO_THREAD_write_lock(t->verrou);
    assert(carte_appliquer_proprietaire(t->a, "bruno"));
    assert(!strcmp(carte_lire(t->a).createur, "alice"));
    assert(valeurs_apres_changement_proprietaire(r, t->cartes, 4, "alice", "bruno", &ancien, &nouveau));
    assert(ancien == 1 && nouveau == 4);
    CRYPTO_THREAD_unlock(t->verrou);
    valider(t, "proprietaire courant distinct du createur");
}

/* Apply a battle-result fixture, then check archived values and repeated reads. */
static void test_archivage(Test *t)
{
    size_t perdante, gagnante;
    Recommandations *r = t->recommandations;
    assert(recommandations_restaurer(r, "alice", 2, 1) == RECOMMANDATIONS_OK);
    CRYPTO_THREAD_write_lock(t->verrou);
    assert(carte_appliquer_statut(t->a, ARCHIVEE));
    assert(valeurs_apres_battle(r, t->a, t->b, &perdante, &gagnante));
    assert(perdante == 0 && gagnante == 2);
    CRYPTO_THREAD_unlock(t->verrou);
    valider(t, "recalcul apres resultat RM-17 fourni");
    assert(recommandations_actives(r, 1) == 3);
    verifier_carte(t, t->a, 0); valider(t, "carte archivee avec historique actif");
    verifier_utilisateur(t, "bruno", 1); verifier_utilisateur(t, "alice", 2);
    valider(t, "archive contribue zero au proprietaire");
    verifier_carte(t, t->b, 2); verifier_carte(t, t->b, 2);
    verifier_utilisateur(t, "alice", 2); valider(t, "recalculs repetes idempotents");
}

/* Reject invalid inputs without partially overwriting output values. */
static void test_erreurs(Test *t)
{
    size_t x, y;
    CRYPTO_THREAD_read_lock(t->verrou);
    assert(valeurs_calculer_utilisateur(t->recommandations, NULL, 0, "alice", &x) && x == 0);
    x = 99;
    assert(!valeurs_calculer_carte(NULL, t->a, &x) && x == 99);
    assert(!valeurs_calculer_utilisateur(t->recommandations, t->cartes, 4, "?", &x) && x == 99);
    assert(!valeurs_apres_battle(t->recommandations, t->a, NULL, &x, &y) && x == 99);
    CRYPTO_THREAD_unlock(t->verrou);
    valider(t, "collection vide et erreurs sans sortie partielle");
}

/* Follow the recommendation, transfer and archive lifecycle in explicit steps. */
int main(void)
{
    Test t;
    ouvrir(&t);
    test_recommandations(&t);
    test_proprietaires(&t);
    test_archivage(&t);
    test_erreurs(&t);
    fermer(&t);
    printf("%u tests reussis, 0 echec\n", t.passes);
    return 0;
}
