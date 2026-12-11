#include "controleur/controleur.h"
#include <stdlib.h>
#include <string.h>

typedef enum {
    CONTROLEUR_REJEU, CONTROLEUR_REJEU_ECHOUE, CONTROLEUR_PRET, CONTROLEUR_ACTIF
} ControleurEtat;

struct Controleur {
    Comptes *sessions;
    ControleurServices services;
    ControleurModules modules;
    CRYPTO_RWLOCK *verrou_chaine;
    CRYPTO_RWLOCK *verrou_etat;
    ControleurEtat etat;
    CartesCompteur compteur;
    Carte **cartes;
    size_t nombre_cartes;
    size_t capacite_cartes;
};

/**
 * Commits a block payload through the configured persistence callback
 *
 * @param contexte controller passed to the adapter
 * @param bloc exact block payload
 * @param taille payload length in bytes, excluding the terminator
 * @return 1 after durable commit, 0 on failure
 */
static int enregistrer(void *contexte, const char *bloc, size_t taille)
{
    Controleur *c = contexte;
    char hash[65];
    return c->services.enregistrer(c->services.contexte, bloc, taille, hash) == 1;
}

/**
 * Serializes a recommendation action and commits the resulting payload
 *
 * @param contexte controller passed to the adapter
 * @param action typed recommendation or repudiation to commit
 * @return 1 after durable commit, 0 on serialization or storage failure
 */
static int enregistrer_recommandation(void *contexte, const RecommandationAction *action)
{
    char bloc[CARTES_ACTION_MAX + 1];
    size_t taille = recommandations_serialiser(action, bloc, sizeof bloc);
    return taille != 0 && enregistrer(contexte, bloc, taille);
}

/**
 * Reads the time from the configured battle clock
 *
 * @param contexte controller passed to the clock adapter
 * @return current UTC time in seconds
 */
static int64_t maintenant(void *contexte)
{
    Controleur *c = contexte;
    return c->services.maintenant(c->services.contexte);
}

/**
 * Forwards a battle-opening notification to the configured callback
 *
 * @param contexte controller passed to the notification adapter
 * @param proprietaire username of the owner to notify
 * @param id_battle identifier of the newly opened battle
 */
static void informer(void *contexte, const char *proprietaire, uint64_t id_battle)
{
    Controleur *c = contexte;
    c->services.informer(c->services.contexte, proprietaire, id_battle);
}

/**
 * Forwards a battle result and its recommendation changes to the configured callback
 *
 * @param contexte controller passed to the notification adapter
 * @param battle view of the closed battle
 * @param transferts affected recommendations, or NULL if there are none
 * @param nb_transferts number of entries in transferts
 */
static void informer_fin(void *contexte, const BattleVue *battle,
    const RecommandationTransfert *transferts, size_t nb_transferts)
{
    Controleur *c = contexte;
    c->services.informer_fin(c->services.contexte, battle, transferts, nb_transferts);
}

/**
 * Creates the business modules with shared sessions and separate chain and state locks
 *
 * @param sessions session registry shared with the TCP server
 * @param services required persistence callback and optional battle services
 * @return new controller, or NULL on invalid input or allocation failure
 */
Controleur *controleur_creer(Comptes *sessions, ControleurServices services)
{
    Controleur *c;
    if (!sessions || !services.enregistrer)
        return NULL;
    c = calloc(1, sizeof *c);
    if (!c)
        return NULL;
    c->sessions = sessions;
    c->services = services;
    /* Hold the chain lock through commit and card publication */
    c->compteur.prochain_id = 1;
    c->verrou_chaine = CRYPTO_THREAD_lock_new();
    c->verrou_etat = CRYPTO_THREAD_lock_new();
    if (c->verrou_chaine && c->verrou_etat) {
        BattlesServices battles = {
            .contexte = c,
            .maintenant = services.maintenant ? maintenant : NULL,
            .enregistrer = enregistrer,
            .informer = services.informer ? informer : NULL,
            .informer_fin = services.informer_fin ? informer_fin : NULL,
            .entretien_periodique = services.entretien_periodique
        };
        c->modules.recommandations = recommandations_creer(sessions, c->verrou_chaine,
            c->verrou_etat, enregistrer_recommandation, c);
        c->modules.legitimations = legitimations_creer(sessions, c->verrou_chaine,
            c->verrou_etat, services.enregistrer, services.contexte);
        c->modules.inactivations = inactivations_creer(sessions, c->verrou_chaine,
            c->verrou_etat, c->modules.legitimations, enregistrer, c);
        c->modules.battles = battles_creer(sessions, c->verrou_chaine, c->verrou_etat,
            c->modules.recommandations, battles);
        if (c->modules.recommandations && c->modules.legitimations &&
            c->modules.inactivations && c->modules.battles)
            return c;
    }
    controleur_detruire(c);
    return NULL;
}

/**
 * Stops the battle timer and frees the business modules before releasing their cards
 *
 * @param c controller to destroy after client workers stop
 */
void controleur_detruire(Controleur *c)
{
    size_t i;
    if (!c)
        return;
    battles_detruire(c->modules.battles);
    inactivations_detruire(c->modules.inactivations);
    legitimations_detruire(c->modules.legitimations);
    recommandations_detruire(c->modules.recommandations);
    for (i = 0; i < c->nombre_cartes; ++i)
        carte_detruire(c->cartes[i]);
    free(c->cartes);
    if (c->verrou_etat)
        CRYPTO_THREAD_lock_free(c->verrou_etat);
    if (c->verrou_chaine)
        CRYPTO_THREAD_lock_free(c->verrou_chaine);
    free(c);
}

/**
 * Finds a card's index in the sorted registry under the state lock or during replay
 *
 * @param c controller that owns the card registry
 * @param id card identifier
 * @return matching index, or the number of registered cards if absent
 */
static size_t indice_carte(const Controleur *c, uint64_t id)
{
    size_t debut = 0, fin = c->nombre_cartes;
    while (debut < fin) {
        size_t milieu = debut + (fin - debut) / 2;
        uint64_t courant = carte_lire(c->cartes[milieu]).id;
        if (courant == id)
            return milieu;
        if (courant < id)
            debut = milieu + 1;
        else
            fin = milieu;
    }
    return c->nombre_cartes;
}

/**
 * Looks up a registered card under the state lock or during replay
 *
 * @param c controller that owns the card registry
 * @param id card identifier
 * @return borrowed card, or NULL if absent
 */
static Carte *chercher_carte(const Controleur *c, uint64_t id)
{
    size_t i = indice_carte(c, id);
    return i < c->nombre_cartes ? c->cartes[i] : NULL;
}

/**
 * Reserves registry space before commit. Call under the chain lock or during replay.
 *
 * @param c controller that owns the card registry
 * @return 1 if space is available, 0 on allocation failure or capacity overflow
 */
static int reserver_carte(Controleur *c)
{
    size_t capacite;
    Carte **cartes;
    if (c->nombre_cartes < c->capacite_cartes)
        return 1;
    if (c->capacite_cartes > SIZE_MAX / sizeof *cartes / 2)
        return 0;
    capacite = c->capacite_cartes ? 2 * c->capacite_cartes : 16;
    CRYPTO_THREAD_write_lock(c->verrou_etat);
    cartes = realloc(c->cartes, capacite * sizeof *cartes);
    if (cartes) {
        c->cartes = cartes;
        c->capacite_cartes = capacite;
    }
    CRYPTO_THREAD_unlock(c->verrou_etat);
    return cartes != NULL;
}

/**
 * Checks whether a block starts with the expected action and field separator
 *
 * @param bloc NUL-terminated block payload
 * @param action expected action name
 * @return 1 if the action matches, 0 otherwise
 */
static int action_est(const char *bloc, const char *action)
{
    size_t taille = strlen(action);
    return strncmp(bloc, action, taille) == 0 && bloc[taille] == '|';
}

/**
 * Extracts a decimal ID used to locate a card during replay
 *
 * @param bloc NUL-terminated block payload
 * @param champ zero-based field index
 * @return extracted ID, or 0 if the field is missing or invalid
 */
static uint64_t id_du_bloc(const char *bloc, size_t champ)
{
    const char *p = bloc;
    uint64_t id = 0;
    for (; champ > 0; --champ) {
        p = strchr(p, '|');
        if (!p)
            return 0;
        ++p;
    }
    for (; *p >= '0' && *p <= '9'; ++p) {
        unsigned chiffre = (unsigned)(*p - '0');
        if (id > (UINT64_MAX - chiffre) / 10)
            return 0;
        id = id * 10 + chiffre;
    }
    return (*p == '|' || *p == '\0') ? id : 0;
}

/**
 * Routes one verified payload to the business module that validates and applies it
 *
 * @param c controller being restored
 * @param bloc NUL-terminated business payload
 * @param hash verified block hash for legitimation, claim and authentication
 * @return 1 if replay succeeds, 0 otherwise
 */
static int rejouer_action(Controleur *c, const char *bloc, const char *hash)
{
    Carte *carte;
    if (action_est(bloc, "CREATE_CARTE")) {
        if (!reserver_carte(c) ||
            cartes_rejouer_creation(&c->compteur, bloc, &carte) != CARTES_OK)
            return 0;
        c->cartes[c->nombre_cartes++] = carte;
        return 1;
    }
    if (action_est(bloc, "LANCER_BATTLE")) {
        Carte *a = chercher_carte(c, id_du_bloc(bloc, 3));
        Carte *b = chercher_carte(c, id_du_bloc(bloc, 4));
        return battles_rejouer(c->modules.battles, bloc, a, b) == BATTLES_OK;
    }
    if (action_est(bloc, "VOTER_BATTLE") || action_est(bloc, "RESULTAT_BATTLE") ||
        action_est(bloc, "RELANCER_BATTLE"))
        return battles_rejouer(c->modules.battles, bloc, NULL, NULL) == BATTLES_OK;
    carte = chercher_carte(c, id_du_bloc(bloc, 2));
    if (action_est(bloc, "RECOMMANDER") || action_est(bloc, "REPUDIER"))
        return recommandations_rejouer(c->modules.recommandations, bloc, carte) ==
            RECOMMANDATIONS_OK;
    if (action_est(bloc, "LEGITIMATION") || action_est(bloc, "REVENDICATION") ||
        action_est(bloc, "AUTHENTIFICATION"))
        return legitimations_rejouer(c->modules.legitimations, bloc, hash, carte) ==
            LEGITIMATIONS_OK;
    if (action_est(bloc, "DESACTIVER_CARTE") || action_est(bloc, "REACTIVER_CARTE"))
        return inactivations_rejouer(c->modules.inactivations, bloc, carte) == INACTIVATIONS_OK;
    return 0;
}

/**
 * Applies a verified business block and prevents startup if replay fails
 *
 * @param c controller being restored
 * @param bloc NUL-terminated business payload in chain order
 * @param hash verified block hash for legitimation, claim and authentication
 * @return 1 if the block was applied, 0 otherwise
 */
int controleur_rejouer(Controleur *c, const char *bloc, const char *hash)
{
    if (!c || c->etat != CONTROLEUR_REJEU)
        return 0;
    if (bloc && strlen(bloc) <= CARTES_ACTION_MAX && rejouer_action(c, bloc, hash))
        return 1;
    c->etat = CONTROLEUR_REJEU_ECHOUE;
    return 0;
}

/**
 * Makes the restored modules available and starts the battle timer
 *
 * @param c controller to start before accepting client requests
 * @return 1 when ready, 0 if replay failed or the timer could not start
 */
int controleur_demarrer(Controleur *c)
{
    if (!c || c->etat == CONTROLEUR_REJEU_ECHOUE)
        return 0;
    if (c->etat == CONTROLEUR_ACTIF)
        return 1;
    /* Expose the modules before the initial expiration pass can send notifications */
    c->etat = CONTROLEUR_ACTIF;
    if (battles_demarrer_timer(c->modules.battles))
        return 1;
    c->etat = CONTROLEUR_PRET;
    return 0;
}

/**
 * Provides the business modules for request dispatch and context enumeration
 *
 * @param c controller whose modules are requested
 * @return borrowed module handles when running, or NULL otherwise
 */
const ControleurModules *controleur_modules(const Controleur *c)
{
    return c && c->etat == CONTROLEUR_ACTIF ? &c->modules : NULL;
}

/**
 * Resolves a card identifier under the shared state lock
 *
 * @param c running controller
 * @param id card identifier
 * @return borrowed card valid through shutdown, or NULL if absent
 */
Carte *controleur_carte(Controleur *c, uint64_t id)
{
    Carte *carte;
    if (!controleur_modules(c))
        return NULL;
    CRYPTO_THREAD_read_lock(c->verrou_etat);
    carte = chercher_carte(c, id);
    CRYPTO_THREAD_unlock(c->verrou_etat);
    return carte;
}

/**
 * Creates a card for an authenticated session and publishes it after durable commit
 *
 * @param c running controller
 * @param connexion requester's connection
 * @param commande exact CREATE_CARD line without TCP framing
 * @param taille command length in bytes
 * @param id required output for the new card ID, zero on failure
 * @return CARTES_OK on success, or a card creation error
 */
CartesResultat controleur_creer_carte(Controleur *c, Connexion connexion,
    const char *commande, size_t taille, uint64_t *id)
{
    CartesResultat resultat;
    Carte *carte;
    char pseudo[33];
    if (!id)
        return CARTES_INVALIDES;
    *id = 0;
    if (!controleur_modules(c))
        return CARTES_INVALIDES;
    CRYPTO_THREAD_write_lock(c->verrou_chaine);
    if (!comptes_session(c->sessions, connexion, pseudo))
        resultat = cartes_traiter_creation(&c->compteur, NULL, commande, taille,
            NULL, NULL, &carte);
    else if (!reserver_carte(c))
        resultat = CARTES_MEMOIRE;
    else {
        resultat = cartes_traiter_creation(&c->compteur, pseudo, commande, taille,
            enregistrer, c, &carte);
        if (resultat == CARTES_OK) {
            *id = carte_lire(carte).id;
            CRYPTO_THREAD_write_lock(c->verrou_etat);
            c->cartes[c->nombre_cartes++] = carte;
            CRYPTO_THREAD_unlock(c->verrou_etat);
        }
    }
    CRYPTO_THREAD_unlock(c->verrou_chaine);
    return resultat;
}

/**
 * Visits cards and their current values under one shared read lock
 *
 * @param c running controller
 * @param id card identifier, or zero to visit all cards
 * @param lire callback receiving each borrowed view and its value
 * @param contexte context supplied to the callback
 * @return 1 on success, 0 if the requested card is absent or the read fails
 */
int controleur_lire_cartes(Controleur *c, uint64_t id, ControleurLireCarte lire, void *contexte)
{
    if (!controleur_modules(c) || !lire)
        return 0;
    CRYPTO_THREAD_read_lock(c->verrou_etat);
    int ok = controleur_lire_cartes_verrouillees(c, id, lire, contexte);
    CRYPTO_THREAD_unlock(c->verrou_etat);
    return ok;
}

/** Visits cards and their values under the caller's state lock. */
int controleur_lire_cartes_verrouillees(Controleur *c, uint64_t id,
                                       ControleurLireCarte lire, void *contexte)
{
    size_t i = 0, fin;
    int ok = 1;
    fin = c->nombre_cartes;
    if (id) {
        i = indice_carte(c, id);
        if (i == fin)
            ok = 0;
        else
            fin = i + 1;
    }
    for (; ok && i < fin; ++i) {
        CarteVue vue = carte_lire(c->cartes[i]);
        size_t valeur;
        ok = valeurs_calculer_carte(c->modules.recommandations, c->cartes[i], &valeur) &&
            lire(contexte, &vue, valeur);
    }
    return ok;
}

/** Reads a related set of projections without holding the chain or storage lock. */
int controleur_lire_etat(Controleur *c, int (*operation)(void *), void *contexte)
{
    CRYPTO_THREAD_read_lock(c->verrou_etat);
    int resultat = operation(contexte);
    CRYPTO_THREAD_unlock(c->verrou_etat);
    return resultat;
}

/** Returns the card attributes without recomputing its recommendation count. */
int controleur_carte_vue_verrouillee(const Controleur *c, uint64_t id, CarteVue *vue)
{
    const Carte *carte = chercher_carte(c, id);
    if (!carte)
        return 0;
    *vue = carte_lire(carte);
    return 1;
}

/** Serializes a console operation with the writers and battle timer. */
int controleur_administrer(Controleur *c, int (*operation)(void *), void *contexte)
{
    CRYPTO_THREAD_write_lock(c->verrou_chaine);
    int resultat = operation(contexte);
    CRYPTO_THREAD_unlock(c->verrou_chaine);
    return resultat;
}

/**
 * Calculates the user's total card value under the shared read lock
 *
 * @param c running controller
 * @param pseudo username to look up
 * @param valeur output for the total, unchanged on failure
 * @return 1 on success, 0 on failure
 */
int controleur_valeur_utilisateur(Controleur *c, const char *pseudo, size_t *valeur)
{
    int ok;
    if (!controleur_modules(c))
        return 0;
    CRYPTO_THREAD_read_lock(c->verrou_etat);
    ok = valeurs_calculer_utilisateur(c->modules.recommandations,
        (const Carte *const *)c->cartes, c->nombre_cartes, pseudo, valeur);
    CRYPTO_THREAD_unlock(c->verrou_etat);
    return ok;
}
