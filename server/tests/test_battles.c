#include "controleur/battle.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int tirages;
/* Provide demonstration randomness; production uses OpenSSL instead. */
int RAND_bytes(unsigned char *buf, int num)
{ ++tirages; memset(buf, 1, (size_t)num); return 1; }
typedef struct {
    int64_t date;
    int echec, echec_relance;
    unsigned nombre, notifications;
    char blocs[100][256];
} Stockage;
static int64_t horloge(void *ctx) { return ((Stockage *)ctx)->date; }
/* Record an action unless the unit fixture simulates a storage failure. */
static int enregistrer(void *ctx, const char *bloc, size_t n)
{
    Stockage *s = ctx;
    if (s->echec || (s->echec_relance && !strncmp(bloc, "RELANCER_BATTLE", 14))) return 0;
    assert(n < 256 && s->nombre < 100);
    strcpy(s->blocs[s->nombre++], bloc); return 1;
}
/* Display a battle notification unless automated scenarios mute output. */
static void informer(void *ctx, const char *pseudo, uint64_t id)
{ Stockage *s = ctx; assert(pseudo && id); ++s->notifications; }
/* Accept fixture card creation without writing a journal entry. */
static int enregistrer_carte(void *ctx, const char *s, size_t n)
{ (void)ctx; return s && n; }
/* Record a recommendation, or suppress writes during chronological replay. */
static int enregistrer_recommandation(void *ctx, const RecommandationAction *a)
{ (void)ctx; return a != NULL; }
typedef struct {
    int sessions;
    Stockage stockage;
    CRYPTO_RWLOCK *verrou;
    Recommandations *r;
    Battles *b;
    Carte *a, *c, *autre, *meme;
} Test;
/* Create the independent battle fixture and its in-memory services. */
static void ouvrir_test(Test *t)
{
    CartesCompteur compteur = {1};
    CarteChamps champs = {"Titre", "Nice", "  FRANCE  ", "Description", "", ""};
    BattlesServices services;
    memset(t, 0, sizeof *t); t->stockage.date = 100;
    t->verrou = CRYPTO_THREAD_lock_new();
    t->r = recommandations_creer((Comptes *)&t->sessions, t->verrou, enregistrer_recommandation, NULL);
    services.contexte = &t->stockage; services.maintenant = horloge;
    services.enregistrer = enregistrer; services.informer = informer;
    t->b = battles_creer((Comptes *)&t->sessions, t->verrou, t->r, services);
    assert(t->b && t->r);
    assert(!cartes_creer(&compteur, "alice", &champs, enregistrer_carte, NULL, &t->a));
    champs.pays = "france"; champs.ville = "Paris";
    assert(!cartes_creer(&compteur, "bruno", &champs, enregistrer_carte, NULL, &t->c));
    champs.pays = "Italie";
    assert(!cartes_creer(&compteur, "bruno", &champs, enregistrer_carte, NULL, &t->autre));
    champs.pays = "France";
    assert(!cartes_creer(&compteur, "ALICE", &champs, enregistrer_carte, NULL, &t->meme));
}
/* Destroy battle controllers before their borrowed cards and lock. */
static void fermer_test(Test *t)
{
    battles_detruire(t->b); recommandations_detruire(t->r);
    carte_detruire(t->a); carte_detruire(t->c); carte_detruire(t->autre); carte_detruire(t->meme);
    CRYPTO_THREAD_lock_free(t->verrou);
}
static uint64_t lancer(Test *t)
{
    uint64_t id;
    assert(battles_lancer(t->b, 1, t->a, t->c, &id) == BATTLES_OK);
    return id;
}
/* Cast one vote for each card and advance the clock to the deadline. */
static void egalite(Test *t, uint64_t id)
{
    assert(battles_voter(t->b, 3, id, 1) == BATTLES_OK);
    assert(battles_voter(t->b, 4, id, 2) == BATTLES_OK);
    t->stockage.date += 60;
}
/* Replay recorded battle blocks without writing new ones. */
static void rejouer_journal(const Test *source, Test *destination)
{
    unsigned i;
    for (i = 0; i < source->stockage.nombre; ++i)
        assert(battles_rejouer(destination->b, source->stockage.blocs[i],
            destination->a, destination->c) == BATTLES_OK);
}

/* Check victory, failed writes, recommendation transfers and replay with an isolated fixture. */
static void test_victoire(void)
{
    Test t;
    Test restauration;
    BattleVue v;
    uint64_t id;
    unsigned n;
    ouvrir_test(&t);
    assert(battles_lancer(t.b, 0, t.a, t.c, &id) == BATTLES_NON_AUTHENTIFIE);
    assert(battles_lancer(t.b, 3, t.a, t.c, &id) == BATTLES_INTERDIT);
    assert(battles_lancer(t.b, 1, t.a, t.a, &id) == BATTLES_CONFLIT);
    assert(battles_lancer(t.b, 1, t.a, t.meme, &id) == BATTLES_CONFLIT);
    assert(battles_lancer(t.b, 1, t.a, t.autre, &id) == BATTLES_CONFLIT);
    assert(carte_appliquer_statut(t.c, INACTIVE));
    assert(battles_lancer(t.b, 1, t.a, t.c, &id) == BATTLES_CONFLIT);
    assert(carte_appliquer_statut(t.c, ACTIVE));
    t.stockage.echec = 1;
    assert(battles_lancer(t.b, 1, t.a, t.c, &id) == BATTLES_STOCKAGE);
    assert(!carte_en_battle(t.a));
    t.stockage.echec = 0; id = lancer(&t); assert(id == 1);
    assert(t.stockage.notifications == 1);
    assert(!carte_appliquer_proprietaire(t.a, "david"));
    assert(!carte_appliquer_statut(t.a, INACTIVE));
    assert(battles_lancer(t.b, 2, t.c, t.meme, &id) == BATTLES_CONFLIT);
    assert(battles_voter(t.b, 0, 1, 1) == BATTLES_NON_AUTHENTIFIE);
    assert(battles_voter(t.b, 1, 1, 2) == BATTLES_INTERDIT);
    assert(battles_voter(t.b, 2, 1, 1) == BATTLES_INTERDIT);
    assert(battles_voter(t.b, 3, 1, 9) == BATTLES_INVALIDES);
    t.stockage.echec = 1;
    assert(battles_voter(t.b, 3, 1, 1) == BATTLES_STOCKAGE);
    t.stockage.echec = 0;
    assert(battles_voter(t.b, 3, 1, 1) == BATTLES_OK);
    assert(battles_voter(t.b, 3, 1, 2) == BATTLES_CONFLIT);
    assert(recommandations_restaurer(t.r, "chloe", 1, 1) == RECOMMANDATIONS_OK);
    assert(recommandations_restaurer(t.r, "chloe", 2, 1) == RECOMMANDATIONS_OK);
    assert(recommandations_restaurer(t.r, "david", 2, 1) == RECOMMANDATIONS_OK);
    assert(carte_appliquer_verification(t.c, 1));
    t.stockage.date = 160; t.stockage.echec = 1;
    assert(battles_voter(t.b, 4, 1, 2) == BATTLES_TERMINEE);
    assert(battles_expirer(t.b) == BATTLES_STOCKAGE);
    assert(carte_lire(t.c).statut == ACTIVE);
    t.stockage.echec = 0;
    assert(battles_expirer(t.b) == BATTLES_OK);
    assert(battles_lire(t.b, 1, &v) && v.type_fin == BATTLE_VICTOIRE && v.gagnante == 1);
    assert(carte_lire(t.c).statut == ARCHIVEE && !carte_lire(t.c).verifiee);
    assert(recommandations_actives(t.r, 1) == 2 && recommandations_actives(t.r, 2) == 0);
    assert(recommandations_repudier(t.r, 3, t.a) == RECOMMANDATIONS_OK);
    assert(recommandations_actives(t.r, 1) == 1);
    assert(recommandations_repudier(t.r, 4, t.c) == RECOMMANDATIONS_STATUT_INTERDIT);
    ouvrir_test(&restauration);
    assert(recommandations_restaurer(restauration.r, "chloe", 1, 1) == RECOMMANDATIONS_OK);
    assert(recommandations_restaurer(restauration.r, "chloe", 2, 1) == RECOMMANDATIONS_OK);
    assert(recommandations_restaurer(restauration.r, "david", 2, 1) == RECOMMANDATIONS_OK);
    assert(carte_appliquer_verification(restauration.c, 1));
    rejouer_journal(&t, &restauration);
    assert(recommandations_actives(restauration.r, 1) == 2 && recommandations_actives(restauration.r, 2) == 0);
    assert(carte_lire(restauration.c).statut == ARCHIVEE && !carte_lire(restauration.c).verifiee);
    assert(recommandations_repudier(restauration.r, 3, restauration.a) == RECOMMANDATIONS_OK);
    assert(recommandations_actives(restauration.r, 1) == 1);
    fermer_test(&restauration);
    n = t.stockage.nombre;
    assert(battles_expirer(t.b) == BATTLES_OK && t.stockage.nombre == n);
    fermer_test(&t);
    puts("OK lancement, votes, echeance, echec stockage, victoire, transfert, archive");
}

/* Check cancellation without votes with an isolated fixture. */
static void test_annulation(void)
{
    Test t;
    BattleVue v;
    uint64_t id;
    ouvrir_test(&t); id = lancer(&t);
    t.stockage.date = 1000;
    assert(battles_expirer(t.b) == BATTLES_OK);
    assert(battles_lire(t.b, id, &v) && v.type_fin == BATTLE_ANNULATION);
    assert(carte_lire(t.a).statut == ACTIVE && carte_lire(t.c).statut == ACTIVE);
    assert(!carte_en_battle(t.a)); fermer_test(&t);
    puts("OK annulation sans vote");
}

/* Check tie relaunches, the random result and replay without a new draw with an isolated fixture. */
static void test_egalites(void)
{
    Test t;
    Test restauration;
    BattleVue v;
    uint64_t id;
    unsigned i;
    ouvrir_test(&t); id = lancer(&t);
    for (i = 0; i < 6; ++i) {
        assert(battles_lire(t.b, id, &v) && v.egalites == i);
        egalite(&t, id);
        if (i == 0) {
            t.stockage.echec_relance = 1;
            assert(battles_expirer(t.b) == BATTLES_STOCKAGE);
            assert(battles_lire(t.b, id, &v) && v.type_fin == BATTLE_EGALITE);
            assert(carte_en_battle(t.a));
            t.stockage.echec_relance = 0;
        }
        assert(battles_expirer(t.b) == BATTLES_OK);
        if (i < 5) {
            assert(battles_lire(t.b, ++id, &v));
            assert(v.type_fin == BATTLE_EN_COURS && !v.votes_a && !v.votes_b);
            assert(v.fin_prevue == t.stockage.date + 60 && v.id_battle_precedente == id - 1);
        }
    }
    assert(tirages == 1 && battles_lire(t.b, id, &v) && v.type_fin == BATTLE_TIRAGE_AU_SORT);
    ouvrir_test(&restauration);
    rejouer_journal(&t, &restauration);
    assert(tirages == 1 && restauration.stockage.nombre == 0);
    assert(battles_lire(restauration.b, id, &v) && v.type_fin == BATTLE_TIRAGE_AU_SORT && v.egalites == 5);
    assert(carte_lire(restauration.c).statut == ARCHIVEE);
    assert(battles_rejouer(restauration.b, "VOTER_BATTLE|chloe|1|1", NULL, NULL) == BATTLES_INVALIDES);
    fermer_test(&restauration); fermer_test(&t);
    puts("OK cinq relances, sixieme egalite tiree au sort, rejeu sans nouveau hasard");
}

/* Check restoration after the battle deadline with an isolated fixture. */
static void test_reprise_expiree(void)
{
    Test t;
    Test restauration;
    BattleVue v;
    unsigned n;
    ouvrir_test(&t); lancer(&t); egalite(&t, 1);
    ouvrir_test(&restauration);
    rejouer_journal(&t, &restauration);
    assert(battles_parametrer(restauration.b, 60, 0));
    restauration.stockage.date = 10000;
    assert(battles_expirer(restauration.b) == BATTLES_OK);
    assert(battles_lire(restauration.b, 2, &v) && v.fin_prevue == 10060 && v.limite_egalites == 5);
    assert(v.type_fin == BATTLE_EN_COURS && v.egalites == 1);
    n = restauration.stockage.nombre;
    assert(battles_expirer(restauration.b) == BATTLES_OK && restauration.stockage.nombre == n);
    fermer_test(&restauration); fermer_test(&t);
    puts("OK reprise apres arret, echeance nouvelle, limite initiale conservee");
}

/* Check restoration between a tie result and its relaunch with an isolated fixture. */
static void test_reprise_relance(void)
{
    Test t;
    Test restauration;
    BattleVue v;
    ouvrir_test(&t); lancer(&t); egalite(&t, 1);
    t.stockage.echec_relance = 1;
    assert(battles_expirer(t.b) == BATTLES_STOCKAGE);
    ouvrir_test(&restauration);
    rejouer_journal(&t, &restauration);
    restauration.stockage.date = 500;
    assert(battles_expirer(restauration.b) == BATTLES_OK);
    assert(restauration.stockage.nombre == 1);
    assert(!strncmp(restauration.stockage.blocs[0], "RELANCER_BATTLE|", 15));
    assert(battles_lire(restauration.b, 2, &v) && v.fin_prevue == 560);
    fermer_test(&restauration); fermer_test(&t);
    puts("OK reprise entre resultat EGALITE et RELANCER_BATTLE");
}

/* Check restoration before the battle deadline with an isolated fixture. */
static void test_reprise_en_cours(void)
{
    Test t;
    Test restauration;
    BattleVue v;
    ouvrir_test(&t); lancer(&t);
    ouvrir_test(&restauration);
    assert(battles_rejouer(restauration.b, t.stockage.blocs[0], restauration.a, restauration.c) == BATTLES_OK);
    restauration.stockage.date = 130;
    assert(battles_parametrer(restauration.b, 10, 0));
    assert(battles_expirer(restauration.b) == BATTLES_OK);
    assert(battles_lire(restauration.b, 1, &v) && v.fin_prevue == 160 && v.limite_egalites == 5);
    assert(v.type_fin == BATTLE_EN_COURS && restauration.stockage.nombre == 0);
    assert(battles_rejouer(restauration.b, "VOTER_BATTLE|chloe|1|1|extra", NULL, NULL) == BATTLES_INVALIDES);
    fermer_test(&restauration); fermer_test(&t);
    puts("OK reprise avec temps restant et rejet des blocs malformes");
}

#ifdef TEST_THREADS
/* Check the real Windows timer thread with a shared lock with an isolated fixture. */
static void test_timer(void)
{
    Test t;
    BattleVue v;
    ouvrir_test(&t); lancer(&t);
    assert(battles_demarrer_timer(t.b));
    assert(battles_voter(t.b, 3, 1, 1) == BATTLES_OK);
    CRYPTO_THREAD_write_lock(t.verrou);
    t.stockage.date = 160;
    CRYPTO_THREAD_unlock(t.verrou);
    Sleep(1500);
    assert(battles_lire(t.b, 1, &v) && v.type_fin == BATTLE_VICTOIRE);
    battles_arreter_timer(t.b);
    assert(t.stockage.nombre == 3);
    fermer_test(&t);
    puts("OK thread timer et votes avec verrou Windows reel");
}
#endif

/* Run each independent battle test. */
int main(void)
{
    test_victoire();
    test_annulation();
    test_egalites();
    test_reprise_expiree();
    test_reprise_relance();
    test_reprise_en_cours();
#ifdef TEST_THREADS
    test_timer();
#endif
    puts("Tous les tests RM-14 a RM-18 reussis");
    return 0;
}
