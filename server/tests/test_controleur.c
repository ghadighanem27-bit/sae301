#include "controleur/controleur.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static const char hash_test[] =
    "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

typedef struct {
    int sessions;
    Controleur *controleur;
    int panne;
    size_t ecritures, ouvertures, fermetures;
    char dernier[CARTES_ACTION_MAX + 1];
} TestControleur;

/**
 * Supplies the random-byte symbol required by the battle module. The fixture
 * exercises a tie and a cancellation, which should never draw a winner.
 *
 * @param buf output buffer
 * @param num number of requested bytes
 * @return 0 to reject unexpected random draws
 */
int RAND_bytes(unsigned char *buf, int num)
{
    (void)buf;
    (void)num;
    return 0;
}

/**
 * Records a payload and returns its fixture hash when storage is available
 *
 * @param contexte test fixture
 * @param bloc exact block payload
 * @param taille payload length in bytes
 * @param hash output hash buffer
 * @return 1 on simulated commit, 0 during a simulated failure
 */
static int enregistrer(void *contexte, const char *bloc, size_t taille, char hash[65])
{
    TestControleur *t = contexte;
    assert(taille == strlen(bloc) && taille < sizeof t->dernier);
    if (t->panne)
        return 0;
    ++t->ecritures;
    memcpy(t->dernier, bloc, taille + 1);
    memcpy(hash, hash_test, sizeof hash_test);
    return 1;
}

/**
 * Returns a fixed UTC time for deterministic expiration
 *
 * @param contexte unused fixture context
 * @return time in UTC seconds
 */
static int64_t horloge(void *contexte)
{
    (void)contexte;
    return 100;
}

/**
 * Checks that an opening notification can read back the published battle
 *
 * @param contexte test fixture
 * @param proprietaire opponent's username
 * @param id opened battle ID
 */
static void ouverture(void *contexte, const char *proprietaire, uint64_t id)
{
    TestControleur *t = contexte;
    const ControleurModules *m = controleur_modules(t->controleur);
    BattleVue bataille;
    assert(m && battles_lire(m->battles, id, &bataille));
    assert(!strcmp(proprietaire, "bruno"));
    ++t->ouvertures;
}

/**
 * Checks that the initial expiration pass publishes the cancellation
 *
 * @param contexte test fixture
 * @param bataille view of the closed battle
 * @param transferts affected recommendations
 * @param nombre number of affected recommendations
 */
static void fermeture(void *contexte, const BattleVue *bataille,
    const RecommandationTransfert *transferts, size_t nombre)
{
    TestControleur *t = contexte;
    assert(bataille->type_fin == BATTLE_ANNULATION && !transferts && !nombre);
    assert(controleur_carte(t->controleur, bataille->carte_a));
    ++t->fermetures;
}

/**
 * Counts each card exposed by the registry
 *
 * @param contexte counter to increment
 * @param carte borrowed card view
 * @param valeur current card value
 * @return 1 to continue enumeration
 */
static int compter(void *contexte, const CarteVue *carte, size_t valeur)
{
    size_t *n = contexte;
    (void)valeur;
    assert(carte->id != 0);
    ++*n;
    return 1;
}

/**
 * Verifies the card's owner, badge, status and value after replay
 *
 * @param contexte expected card value
 * @param carte borrowed card view
 * @param valeur current card value
 * @return 1 after successful verification
 */
static int verifier_vue(void *contexte, const CarteVue *carte, size_t valeur)
{
    const size_t *attendue = contexte;
    assert(carte->id == 1 && carte->statut == ACTIVE && carte->verifiee &&
        !strcmp(carte->proprietaire, "alice") && valeur == *attendue);
    return 1;
}

/**
 * Verifies that a failed replay prevents startup and further replay
 *
 * @param t test fixture
 * @param services controller service doubles
 */
static void tester_rejeu_refuse(TestControleur *t, ControleurServices services)
{
    Controleur *c = controleur_creer((Comptes *)&t->sessions, services);
    assert(c && !controleur_modules(c));
    assert(!controleur_rejouer(c, "RECOMMANDER|alice|999", NULL));
    assert(!controleur_rejouer(c, "CREATE_CARTE|alice|1|Nice|Nice|France|Description||", NULL));
    assert(!controleur_demarrer(c) && t->ecritures == 0);
    controleur_detruire(c);
}

/**
 * Restores interleaved actions, checks the seal and closes an overdue battle
 *
 * @param t test fixture with a fresh controller
 */
static void tester_rejeu(TestControleur *t)
{
    static const char *const blocs[] = {
        "CREATE_CARTE|david|1|Nice|Nice|France|Description||",
        "CREATE_CARTE|bruno|3|Nice|Nice|France|Description||",
        "LEGITIMATION|alice|1", "REVENDICATION|alice|1", "AUTHENTIFICATION|alice|1",
        "RECOMMANDER|chloe|1", "REPUDIER|chloe|1", "RECOMMANDER|chloe|1",
        "DESACTIVER_CARTE|alice|1", "REACTIVER_CARTE|alice|1",
        "LANCER_BATTLE|alice|1|1|3|50|5", "VOTER_BATTLE|chloe|1|1", "VOTER_BATTLE|david|1|3",
        "RESULTAT_BATTLE|SERVEUR|1|EGALITE||", "RELANCER_BATTLE|SERVEUR|2|1|60"
    };
    const ControleurModules *m;
    size_t i, valeur;
    LegitimationVue action;
    BattleVue bataille;

    for (i = 0; i < sizeof blocs / sizeof *blocs; ++i)
        assert(controleur_rejouer(t->controleur, blocs[i], hash_test));
    assert(t->ecritures == 0 && t->ouvertures == 0 && t->fermetures == 0);
    assert(controleur_demarrer(t->controleur));
    assert(t->ecritures == 1 && t->fermetures == 1 &&
        !strcmp(t->dernier, "RESULTAT_BATTLE|SERVEUR|2|ANNULATION||"));
    assert(!controleur_rejouer(t->controleur, blocs[0], hash_test));
    m = controleur_modules(t->controleur);
    assert(m && battles_lire(m->battles, 2, &bataille) &&
        bataille.id_battle_precedente == 1 && bataille.type_fin == BATTLE_ANNULATION);
    assert(legitimations_lire(m->legitimations, 2, &action) && !strcmp(action.hash, hash_test));
    assert(controleur_valeur_utilisateur(t->controleur, "ALICE", &valeur) && valeur == 1);
    assert(controleur_lire_cartes(t->controleur, 1, verifier_vue, &valeur));
    assert(!controleur_lire_cartes(t->controleur, 2, verifier_vue, &valeur));
}

/**
 * Verifies authorization, write failure, ID continuity, registry growth and notifications
 *
 * @param t test fixture after replay and startup
 */
static void tester_actions(TestControleur *t)
{
    static const char commande[] = "CREATE_CARD|Nice|Nice|France|Description||";
    const ControleurModules *m = controleur_modules(t->controleur);
    uint64_t id, i;
    size_t nombre = 0, valeur;
    Carte *carte;

    assert(controleur_creer_carte(t->controleur, 0, commande, sizeof commande - 1, &id) ==
        CARTES_NON_AUTHENTIFIE && id == 0);
    assert(controleur_creer_carte(t->controleur, 0, "CREATE_CARD|", 12, &id) ==
        CARTES_ARGUMENTS_INCORRECTS);
    t->panne = 1;
    assert(controleur_creer_carte(t->controleur, 1, commande, sizeof commande - 1, &id) ==
        CARTES_ENREGISTREMENT_ECHOUE && id == 0 && !controleur_carte(t->controleur, 4));
    assert(t->ecritures == 1);
    t->panne = 0;
    for (i = 4; i <= 25; ++i)
        assert(controleur_creer_carte(t->controleur, 1, commande, sizeof commande - 1, &id) ==
            CARTES_OK && id == i);
    assert(controleur_lire_cartes(t->controleur, 0, compter, &nombre) && nombre == 24);
    carte = controleur_carte(t->controleur, 25);
    assert(carte && recommandations_traiter(m->recommandations, 1, carte, RECOMMANDER) ==
        RECOMMANDATIONS_OK && !strcmp(t->dernier, "RECOMMANDER|alice|25"));
    assert(controleur_valeur_utilisateur(t->controleur, "alice", &valeur) && valeur == 2);
    assert(battles_lancer_detail(m->battles, 1, carte, controleur_carte(t->controleur, 3),
        &id) == BATTLES_OK && id == 3 && t->ouvertures == 1);
}

/**
 * Runs the controller integration scenarios with session and storage doubles
 *
 * @return 0 after all checks pass
 */
int main(void)
{
    TestControleur t = {0};
    ControleurServices services = {&t, enregistrer, horloge, ouverture, fermeture, NULL};
    tester_rejeu_refuse(&t, services);
    t.controleur = controleur_creer((Comptes *)&t.sessions, services);
    assert(t.controleur);
    tester_rejeu(&t);
    tester_actions(&t);
    controleur_detruire(t.controleur);
    puts("OK controleur : rejeu ordonne, demarrage, ecritures, valeurs et notifications");
    return 0;
}
