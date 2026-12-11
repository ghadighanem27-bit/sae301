#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "controleur/battle.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <time.h>
#endif

static int tirages;
/* Provide demonstration randomness; production uses OpenSSL instead. */
int RAND_bytes(unsigned char *buf, int num)
{ ++tirages; memset(buf, 1, (size_t)num); return 1; }
typedef struct {
    int64_t date;
    int echec, echec_relance;
    unsigned nombre, notifications, fins;
    char blocs[100][256];
    Battles *battles;
    CRYPTO_RWLOCK *verrou_chaine;
    BattleVue derniere_fin;
    RecommandationTransfert derniers_transferts[16];
    size_t nb_derniers_transferts;
} Stockage;
static int64_t horloge(void *ctx) { return ((Stockage *)ctx)->date; }
/* Record an action unless the unit fixture simulates a storage failure.
 * Also verify that state reads remain unblocked during persistence/mining. */
static int enregistrer(void *ctx, const char *bloc, size_t n)
{
    Stockage *s = ctx;
    BattleVue v;
    if (s->battles)
        (void)battles_lire(s->battles, 1, &v);
    if (s->echec || (s->echec_relance && !strncmp(bloc, "RELANCER_BATTLE", 14))) return 0;
    assert(n < 256 && s->nombre < 100);
    strcpy(s->blocs[s->nombre++], bloc); return 1;
}
/* Verify that notifications are invoked outside both chain and state locks. */
static void informer(void *ctx, const char *pseudo, uint64_t id)
{
    Stockage *s = ctx;
    BattleVue v;
    assert(pseudo && id);
    if (s->verrou_chaine) {
        CRYPTO_THREAD_write_lock(s->verrou_chaine);
        CRYPTO_THREAD_unlock(s->verrou_chaine);
    }
    if (s->battles)
        assert(battles_lire(s->battles, id, &v));
    ++s->notifications;
}
/* Verify that battle-end notifications run outside all locks with transfer details. */
static void informer_fin(void *ctx, const BattleVue *battle,
                         const RecommandationTransfert *transferts, size_t nb_transferts)
{
    Stockage *s = ctx;
    assert(battle);
    if (s->verrou_chaine) {
        CRYPTO_THREAD_write_lock(s->verrou_chaine);
        CRYPTO_THREAD_unlock(s->verrou_chaine);
    }
    s->derniere_fin = *battle;
    s->nb_derniers_transferts = nb_transferts;
    if (transferts && nb_transferts <= 16)
        memcpy(s->derniers_transferts, transferts, nb_transferts * sizeof *transferts);
    ++s->fins;
}
/* Accept fixture card creation without writing a journal entry. */
static int enregistrer_carte(void *ctx, const char *s, size_t n)
{ (void)ctx; return s && n; }
/* Record a recommendation, or suppress writes during chronological replay. */
static int enregistrer_recommandation(void *ctx, const RecommandationAction *a)
{ (void)ctx; return a != NULL; }
typedef struct {
    int sessions;
    Stockage stockage;
    CRYPTO_RWLOCK *verrou_chaine;
    CRYPTO_RWLOCK *verrou;
    Recommandations *r;
    Battles *b;
    Carte *a, *c, *autre, *meme;
} Test;
/* Create the independent battle fixture and its in-memory services. */
static void ouvrir_test(Test *t)
{
    CartesCompteur compteur = {1, NULL, NULL};
    CarteChamps champs = {"Titre", "Nice", "  FRANCE  ", "Description", "", ""};
    BattlesServices services = {0};
    memset(t, 0, sizeof *t); t->stockage.date = 100;
    t->verrou_chaine = CRYPTO_THREAD_lock_new();
    t->verrou = CRYPTO_THREAD_lock_new();
    t->stockage.verrou_chaine = t->verrou_chaine;
    t->r = recommandations_creer((Comptes *)&t->sessions, t->verrou_chaine, t->verrou,
        enregistrer_recommandation, NULL);
    services.contexte = &t->stockage; services.maintenant = horloge;
    services.enregistrer = enregistrer; services.informer = informer;
    services.informer_fin = informer_fin;
    t->b = battles_creer((Comptes *)&t->sessions, t->verrou_chaine, t->verrou, t->r, services);
    t->stockage.battles = t->b;
    assert(t->verrou_chaine && t->verrou && t->b && t->r);
    assert(!cartes_creer(&compteur, "alice", &champs, enregistrer_carte, NULL, &t->a));
    champs.pays = "france"; champs.ville = "Paris";
    assert(!cartes_creer(&compteur, "bruno", &champs, enregistrer_carte, NULL, &t->c));
    champs.pays = "Italie";
    assert(!cartes_creer(&compteur, "bruno", &champs, enregistrer_carte, NULL, &t->autre));
    champs.pays = "France";
    assert(!cartes_creer(&compteur, "ALICE", &champs, enregistrer_carte, NULL, &t->meme));
}
/* Destroy battle controllers before their borrowed cards and locks. */
static void fermer_test(Test *t)
{
    battles_detruire(t->b); recommandations_detruire(t->r);
    carte_detruire(t->a); carte_detruire(t->c); carte_detruire(t->autre); carte_detruire(t->meme);
    CRYPTO_THREAD_lock_free(t->verrou);
    CRYPTO_THREAD_lock_free(t->verrou_chaine);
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
    /* RM-26: default 5s retry backoff before attempting storage again. */
    t.stockage.echec = 0;
    t.stockage.date = 164;
    assert(battles_expirer(t.b) == BATTLES_STOCKAGE);
    t.stockage.date = 165;
    assert(battles_expirer(t.b) == BATTLES_OK);
    assert(battles_lire(t.b, 1, &v) && v.type_fin == BATTLE_VICTOIRE && v.gagnante == 1 &&
           !strcmp(v.createur, "alice"));
    /* Verify post-battle push details: chloe merged (transferee=0), david moved (transferee=1). */
    assert(t.stockage.fins == 1 && t.stockage.nb_derniers_transferts == 2);
    assert(!strcmp(t.stockage.derniere_fin.createur, "alice"));
    {
        int vu_chloe = 0, vu_david = 0;
        size_t idx;
        for (idx = 0; idx < t.stockage.nb_derniers_transferts; ++idx) {
            if (!strcmp(t.stockage.derniers_transferts[idx].auteur, "chloe")) {
                assert(t.stockage.derniers_transferts[idx].transferee == 0);
                vu_chloe = 1;
            } else if (!strcmp(t.stockage.derniers_transferts[idx].auteur, "david")) {
                assert(t.stockage.derniers_transferts[idx].transferee == 1);
                vu_david = 1;
            }
        }
        assert(vu_chloe && vu_david);
    }
    /* Verify GET_CONTEXT enumeration APIs for battles, votes and recommendations. */
    {
        BattleVue liste_b[4];
        BattleVoteVue liste_v[4];
        RecommandationVue liste_r[8];
        assert(battles_lister(t.b, liste_b, 4) == 1 && liste_b[0].id == 1 &&
               !strcmp(liste_b[0].createur, "alice"));
        assert(battles_lister_votes(t.b, "CHLOE", liste_v, 4) == 1 &&
               liste_v[0].id_battle == 1 && liste_v[0].id_carte == 1);
        assert(battles_lister_votes(t.b, "david", liste_v, 4) == 0);
        /* After transfer: chloe->1 active, chloe->2 inactive, david->2 inactive, david->1 active. */
        size_t nb_r = recommandations_lister(t.r, liste_r, 8), k;
        int c1_a = 0, c2_i = 0, d2_i = 0, d1_a = 0;
        assert(nb_r == 4);
        for (k = 0; k < nb_r; ++k) {
            if (!strcmp(liste_r[k].auteur, "chloe") && liste_r[k].carte_id == 1 && liste_r[k].active)
                ++c1_a;
            if (!strcmp(liste_r[k].auteur, "chloe") && liste_r[k].carte_id == 2 && !liste_r[k].active)
                ++c2_i;
            if (!strcmp(liste_r[k].auteur, "david") && liste_r[k].carte_id == 2 && !liste_r[k].active)
                ++d2_i;
            if (!strcmp(liste_r[k].auteur, "david") && liste_r[k].carte_id == 1 && liste_r[k].active)
                ++d1_a;
        }
        assert(c1_a == 1 && c2_i == 1 && d2_i == 1 && d1_a == 1);
    }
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
            assert(battles_parametrer_retry(t.b, 2));
            t.stockage.echec_relance = 1;
            assert(battles_expirer(t.b) == BATTLES_STOCKAGE);
            assert(battles_lire(t.b, id, &v) && v.type_fin == BATTLE_EGALITE);
            assert(carte_en_battle(t.a));
            t.stockage.echec_relance = 0;
            t.stockage.date += 1;
            assert(battles_expirer(t.b) == BATTLES_STOCKAGE);
            t.stockage.date += 1;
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
    /* Leading zeros in decimal integer fields must be rejected per docs/architecture.md §4.2. */
    assert(battles_rejouer(restauration.b, "LANCER_BATTLE|alice|02|1|2|200|5",
        restauration.a, restauration.c) == BATTLES_INVALIDES);
    assert(battles_rejouer(restauration.b, "VOTER_BATTLE|chloe|01|1", NULL, NULL) == BATTLES_INVALIDES);
    assert(battles_rejouer(restauration.b, "VOTER_BATTLE|chloe|1|01", NULL, NULL) == BATTLES_INVALIDES);
    assert(battles_rejouer(restauration.b, "RESULTAT_BATTLE|SERVEUR|01|ANNULATION||", NULL, NULL) == BATTLES_INVALIDES);
    fermer_test(&restauration); fermer_test(&t);
    puts("OK reprise avec temps restant et rejet des blocs malformes");
}

#ifdef TEST_THREADS
/* Sleep for the requested duration in milliseconds on Windows or POSIX. */
static void attendre_ms(unsigned ms)
{
#ifdef _WIN32
    Sleep(ms);
#else
    struct timespec pause;
    pause.tv_sec = (time_t)(ms / 1000);
    pause.tv_nsec = (long)((ms % 1000) * 1000000L);
    nanosleep(&pause, NULL);
#endif
}

/* Check the real timer thread with a real lock and recoverable startup storage failure. */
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
    attendre_ms(1500);
    assert(battles_lire(t.b, 1, &v) && v.type_fin == BATTLE_VICTOIRE);
    battles_arreter_timer(t.b);
    assert(t.stockage.nombre == 3);
    fermer_test(&t);

    /* Overdue battle at startup with temporary storage failure: timer must still start and retry. */
    ouvrir_test(&t); lancer(&t);
    assert(battles_parametrer_retry(t.b, 1));
    t.stockage.date = 160;
    t.stockage.echec = 1;
    assert(battles_demarrer_timer(t.b));
    assert(battles_lire(t.b, 1, &v) && v.type_fin == BATTLE_EN_COURS);
    CRYPTO_THREAD_write_lock(t.verrou_chaine);
    t.stockage.echec = 0;
    t.stockage.date = 161;
    CRYPTO_THREAD_unlock(t.verrou_chaine);
    attendre_ms(1500);
    assert(battles_lire(t.b, 1, &v) && v.type_fin == BATTLE_ANNULATION);
    battles_arreter_timer(t.b);
    fermer_test(&t);
    puts("OK thread timer, votes et reprise apres panne stockage avec verrou reel");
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
