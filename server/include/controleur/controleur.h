#ifndef CONTROLEUR_H
#define CONTROLEUR_H

#include "controleur/inactivation.h"
#include "controleur/valeur.h"
#include "controleur/battle.h"

typedef struct Controleur Controleur;

typedef struct {
    void *contexte;
    LegitimationsEnregistrer enregistrer;
    int64_t (*maintenant)(void *contexte);
    void (*informer)(void *contexte, const char *proprietaire, uint64_t id_battle);
    void (*informer_fin)(void *contexte, const BattleVue *battle,
        const RecommandationTransfert *transferts, size_t nb_transferts);
    void (*entretien_periodique)(void);
} ControleurServices;

typedef struct {
    Recommandations *recommandations;
    Legitimations *legitimations;
    Inactivations *inactivations;
    Battles *battles;
} ControleurModules;

/**
 * Assembles the business state for one chain. Startup and shutdown run with client
 * workers stopped. Keep sessions and service dependencies alive through destruction.
 *
 * @param sessions the session registry shared with the TCP server
 * @param services persistence and optional battle services. enregistrer is required
 * and commits one exact payload with its actual block hash, under the chain lock
 * @return new controller, or NULL on invalid input or allocation failure
 */
Controleur *controleur_creer(Comptes *sessions, ControleurServices services);

/**
 * Stops the battle timer and releases owned cards, projections and locks
 *
 * @param c controller to destroy after the client workers stop
 */
void controleur_detruire(Controleur *c);

/**
 * Applies one business block from a verified chain before clients start. The chain
 * layer handles the genesis block. A replay error requires a fresh controller.
 *
 * @param c controller being restored
 * @param bloc NUL-terminated business payload, supplied in global chain order
 * @param hash verified block hash, required for legitimation, claim and authentication
 * @return 1 if applied, 0 on failure
 */
int controleur_rejouer(Controleur *c, const char *bloc, const char *hash);

/**
 * Opens the controller after successful verification and replay, and starts the
 * battle timer. Call before accepting requests and with notification services ready.
 *
 * @param c controller to start
 * @return 1 when ready, 0 if replay failed or the timer could not start
 */
int controleur_demarrer(Controleur *c);

/**
 * Provides the business modules for dispatch and context enumeration. Borrow them
 * through shutdown. Use the detailed recommendation and battle results for RM-31.
 *
 * @param c running controller
 * @return borrowed module handles, or NULL before startup
 */
const ControleurModules *controleur_modules(const Controleur *c);

/** Runs an administration operation while block commits are excluded. */
int controleur_administrer(Controleur *c, int (*operation)(void *), void *contexte);

/**
 * Resolves an identifier to a stable card for a business action. Read mutable card
 * fields through controleur_lire_cartes.
 *
 * @param c running controller
 * @param id card identifier
 * @return borrowed card valid through shutdown, or NULL if absent
 */
Carte *controleur_carte(Controleur *c, uint64_t id);

/**
 * Resolves the session, creates the card and publishes it after durable commit
 *
 * @param c running controller
 * @param connexion requester's connection
 * @param commande exact CREATE_CARD line without TCP framing
 * @param taille length in bytes
 * @param id required output for the new card ID, zero on failure
 * @return CARTES_OK on success, or a card creation error
 */
CartesResultat controleur_creer_carte(Controleur *c, Connexion connexion,
    const char *commande, size_t taille, uint64_t *id);

/**
 * Receives one card and its current value while the caller holds the state read lock
 *
 * @param contexte context supplied by the caller
 * @param vue borrowed card view valid during the callback
 * @param valeur current card value
 * @return 1 to continue, 0 to stop with an error
 */
typedef int (*ControleurLireCarte)(void *contexte, const CarteVue *vue, size_t valeur);

/**
 * Visits cards and their current values under one shared read lock. The callback
 * may copy or format output. Keep network I/O and calls back into controllers outside it.
 * The view and its strings are borrowed for the callback.
 *
 * @param c running controller
 * @param id card identifier, or zero to visit all cards
 * @param lire callback returning 1 to continue or 0 to fail
 * @param contexte context supplied to the callback
 * @return 1 on success, 0 if a specific card is absent or the read fails
 */
int controleur_lire_cartes(Controleur *c, uint64_t id, ControleurLireCarte lire, void *contexte);

/** Runs a read-only snapshot operation under the state lock, without network I/O. */
int controleur_lire_etat(Controleur *c, int (*operation)(void *), void *contexte);

/** Visits cards while the caller holds the state lock. */
int controleur_lire_cartes_verrouillees(Controleur *c, uint64_t id,
                                       ControleurLireCarte lire, void *contexte);
/** Looks up a borrowed card view while the caller holds the state lock. */
int controleur_carte_vue_verrouillee(const Controleur *c, uint64_t id, CarteVue *vue);

/**
 * Calculates the current total value of a user's cards in a coherent snapshot
 *
 * @param c running controller
 * @param pseudo username to look up
 * @param valeur output for the total, unchanged on failure
 * @return 1 on success, 0 on failure
 */
int controleur_valeur_utilisateur(Controleur *c, const char *pseudo, size_t *valeur);

#endif
