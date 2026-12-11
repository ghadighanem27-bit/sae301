#ifndef LEGITIMATION_H
#define LEGITIMATION_H
#include "controleur/carte.h"
#include "reseau.h"
#include "controleur/verrous.h"

/* Controller for RM-19 legitimation, RM-20 ownership claims and RM-21 authentication */
typedef struct Legitimations Legitimations;
typedef enum { LEGITIMATION, REVENDICATION, AUTHENTIFICATION } LegitimationType;
typedef enum {
    LEGITIMATIONS_OK, LEGITIMATIONS_INVALIDES, LEGITIMATIONS_NON_AUTHENTIFIE,
    LEGITIMATIONS_CARTE_ABSENTE, LEGITIMATIONS_NON_LEGITIME,
    LEGITIMATIONS_CARTE_INACTIVE, LEGITIMATIONS_CARTE_ARCHIVEE,
    LEGITIMATIONS_DEJA_LEGITIME, LEGITIMATIONS_AUTRE_VILLE,
    LEGITIMATIONS_DEJA_PROPRIETAIRE, LEGITIMATIONS_BATTLE_EN_COURS,
    LEGITIMATIONS_DEJA_AUTHENTIFIEE, LEGITIMATIONS_STOCKAGE,
    LEGITIMATIONS_MEMOIRE
} LegitimationsResultat;

/**
 * Commits one block with the exact action payload and records its actual hash. Runs
 * synchronously under lock. Avoid reentry and card mutations.
 *
 * @param contexte context supplied by the caller
 * @param action block payload to commit
 * @param octets payload byte length excluding the terminator
 * @param hash output buffer for the 64 hexadecimal digits and NUL terminator
 * @return 1 after committing the block, 0 if no block was added
 */
typedef int (*LegitimationsEnregistrer)(void *contexte, const char *action,
    size_t octets, char hash[65]);

typedef struct {
    LegitimationType type;
    char auteur[33];
    uint64_t carte_id;
    char hash[65];
} LegitimationVue;

/**
 * Creates one legitimation controller per chain. Keep borrowed cards alive through
 * destruction. Operations acquire the chain lock for validation and persistence, then briefly
 * take the state write lock to publish the change. Sessions supply the authenticated identity
 *
 * @param sessions borrowed session registry
 * @param verrou_chaine chain lock for validation and persistence
 * @param verrou_etat distinct shared state lock
 * @param enregistrer callback that commits the block and returns its hash
 * @param contexte context passed to the callback
 * @return new legitimation controller, or NULL on invalid input or allocation failure
 */
Legitimations *legitimations_creer(Comptes *sessions, VerrouChaine *verrou_chaine,
    VerrouEtat *verrou_etat, LegitimationsEnregistrer enregistrer, void *contexte);
/**
 * Frees the action history after all workers have stopped. The caller owns the borrowed cards,
 * sessions and locks
 *
 * @param l legitimation controller to free
 */
void legitimations_detruire(Legitimations *);
/**
 * Records a legitimation for the connected user on an eligible card, subject to the
 * single-city restriction
 *
 * @param l legitimation controller
 * @param c requester's connection
 * @param carte card to legitimize
 * @return LEGITIMATIONS_OK on success, or a legitimation error
 */
LegitimationsResultat legitimations_legitimer(Legitimations *, Connexion, Carte *);
/**
 * Transfers ownership to a legitimate connected claimant when the card is ACTIVE and outside a
 * battle
 *
 * @param l legitimation controller
 * @param c claimant's connection
 * @param carte card to claim
 * @return LEGITIMATIONS_OK on success, or a claim error
 */
LegitimationsResultat legitimations_revendiquer(Legitimations *, Connexion, Carte *);
/**
 * Authenticates an eligible card for a legitimate connected user and returns the committed
 * block hash as its seal
 *
 * @param l legitimation controller
 * @param c requester's connection
 * @param carte card to authenticate
 * @param sceau required output buffer for the seal (65 chars), empty on refusal
 * @return LEGITIMATIONS_OK on success, or an authentication error
 */
LegitimationsResultat legitimations_authentifier(Legitimations *, Connexion,
    Carte *, char sceau[65]);
/**
 * Checks the user's recorded legitimation for a card under the shared read lock
 *
 * @param l legitimation controller
 * @param pseudo username to look up
 * @param carte card ID
 * @return 1 if the user has legitimized the card, 0 otherwise
 */
int legitimations_est_legitime(Legitimations *, const char *pseudo, uint64_t carte);
/**
 * Checks whether the user has legitimized this card, including after archival. The caller
 * holds the shared state lock
 *
 * @param l legitimation controller
 * @param pseudo username to look up
 * @param carte card ID
 * @return 1 if the user has legitimized the card, 0 otherwise
 */
int legitimations_est_legitime_verrouillees(const Legitimations *,
    const char *pseudo, uint64_t carte);
/**
 * Copies a zero-based chronological history entry under the shared read lock without exposing
 * internal pointers
 *
 * @param l legitimation controller
 * @param index zero-based history index
 * @param sortie output copy of the history entry
 * @return 1 if the entry was copied, 0 otherwise
 */
int legitimations_lire(Legitimations *, size_t index, LegitimationVue *);
/** Visits chronological action history while the caller holds the state lock. */
int legitimations_visiter_verrouillees(const Legitimations *l,
                                     int (*visiter)(void *, const LegitimationVue *),
                                     void *contexte);
/**
 * Replays a verified action using the recorded block hash in global chain order, after
 * preceding card and battle actions. Replay performs no persistence, session lookup or random
 * draw
 *
 * @param l legitimation controller
 * @param action verified block payload
 * @param hash NUL-terminated hash of the verified block
 * @param carte card identified by the action
 * @return LEGITIMATIONS_OK on success, or a replay error
 */
LegitimationsResultat legitimations_rejouer(Legitimations *, const char *action,
    const char *hash, Carte *);
#endif
