#ifndef INACTIVATION_H
#define INACTIVATION_H

#include "controleur/legitimation.h"

typedef struct Inactivations Inactivations;

/* Results the parser maps to the documented protocol errors */
typedef enum {
    INACTIVATIONS_OK,
    INACTIVATIONS_INVALIDES,
    INACTIVATIONS_NON_AUTHENTIFIE,
    INACTIVATIONS_CARTE_ABSENTE,
    INACTIVATIONS_NON_PROPRIETAIRE,
    INACTIVATIONS_NON_LEGITIME,
    INACTIVATIONS_CARTE_ARCHIVEE,
    INACTIVATIONS_CARTE_INACTIVE,
    INACTIVATIONS_DEJA_ACTIVE,
    INACTIVATIONS_BATTLE_EN_COURS,
    INACTIVATIONS_STOCKAGE
} InactivationsResultat;

/**
 * Creates a status controller using the shared sessions, legitimacy state and distinct chain
 * and state locks. Operations acquire the chain lock for validation and persistence, then
 * briefly take the state write lock to publish the change
 *
 * @param sessions borrowed session registry
 * @param verrou_chaine chain lock for validation and persistence
 * @param verrou_etat distinct shared state lock
 * @param legitimations borrowed legitimacy controller
 * @param enregistrer durable persistence callback
 * @param contexte context passed to the callback
 * @return new status controller, or NULL on invalid input or allocation failure
 */
Inactivations *inactivations_creer(Comptes *sessions, CRYPTO_RWLOCK *verrou_chaine,
                                   CRYPTO_RWLOCK *verrou_etat, Legitimations *legitimations,
                                   CartesEnregistrer enregistrer, void *contexte);
/**
 * Frees the status controller after workers stop and before freeing its borrowed dependencies
 *
 * @param inactivations status controller to free
 */
void inactivations_detruire(Inactivations *inactivations);

/**
 * Deactivates an ACTIVE card owned by the connected, legitimate user outside a battle
 *
 * @param i status controller
 * @param c owner's connection
 * @param carte card to deactivate
 * @return INACTIVATIONS_OK on success, or a deactivation error
 */
InactivationsResultat inactivations_desactiver(Inactivations *, Connexion, Carte *);
/**
 * Reactivates an INACTIVE card for its connected owner without requiring legitimacy
 *
 * @param i status controller
 * @param c owner's connection
 * @param carte card to reactivate
 * @return INACTIVATIONS_OK on success, or a reactivation error
 */
InactivationsResultat inactivations_reactiver(Inactivations *, Connexion, Carte *);

/**
 * Replays a verified DESACTIVER_CARTE|author|id or REACTIVER_CARTE|author|id action after
 * preceding card and legitimation actions in global chain order. Replay performs no session
 * lookup, persistence or notification. Call before accepting clients or starting the battle
 * timer
 *
 * @param i status controller
 * @param action verified block payload
 * @param carte card identified by the action
 * @return INACTIVATIONS_OK on success, or a replay error
 */
InactivationsResultat inactivations_rejouer(Inactivations *, const char *action, Carte *);

#endif
