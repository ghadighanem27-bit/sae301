#ifndef RECOMMANDATION_H
#define RECOMMANDATION_H
#include "controleur/carte.h"
#include "reseau.h"
#include "controleur/verrous.h"

typedef struct Recommandations Recommandations;
typedef enum { RECOMMANDER, REPUDIER } RecommandationType;
typedef struct {
    RecommandationType type;
    char auteur[33];
    uint64_t carte_id;
} RecommandationAction;
/* Results returned by the recommendation controller */
typedef enum {
    RECOMMANDATIONS_OK, RECOMMANDATIONS_NON_AUTHENTIFIE,
    RECOMMANDATIONS_CARTE_ABSENTE, RECOMMANDATIONS_STATUT_INTERDIT,
    RECOMMANDATIONS_DEJA_ACTIVE, RECOMMANDATIONS_ACTIVE_ABSENTE,
    RECOMMANDATIONS_ENREGISTREMENT_ECHOUE, RECOMMANDATIONS_MEMOIRE,
    RECOMMANDATIONS_INVALIDES, RECOMMANDATIONS_CARTE_INACTIVE,
    RECOMMANDATIONS_CARTE_ARCHIVEE
} RecommandationsResultat;
/**
 * Commits a typed action synchronously. The callback receives the caller context and the
 * action, which recommandations_serialiser encodes for the block. Avoid reentry, retaining
 * pointers and modifying projected state.
 *
 * @return 1 after durable commit, 0 on failure with storage unchanged
 */
typedef int (*RecommandationsEnregistrer)(void *, const RecommandationAction *);
/**
 * Creates the recommendation controller with distinct non-NULL chain and state locks. Public
 * operations acquire the chain lock before the state lock
 *
 * @param sessions borrowed session registry
 * @param verrou_chaine chain lock for validation and persistence
 * @param verrou_etat distinct shared state lock
 * @param enregistrer durable persistence callback
 * @param contexte context passed to the callback
 * @return new recommendation controller, or NULL on invalid input or allocation failure
 */
Recommandations *recommandations_creer(Comptes *sessions,
    VerrouChaine *verrou_chaine, VerrouEtat *verrou_etat,
    RecommandationsEnregistrer enregistrer, void *contexte);
/**
 * Frees recommendation entries after all workers have stopped. Borrowed sessions and the lock
 * remain owned by the caller
 *
 * @param r recommendation controller to free
 */
void recommandations_detruire(Recommandations *r);
/**
 * Recommends an active card using the legacy refusal groups. Use recommandations_traiter for
 * exact RM-31 errors
 *
 * @param r recommendation controller
 * @param connexion author's connection
 * @param carte card to recommend
 * @return RECOMMANDATIONS_OK on success, or a recommendation error
 */
RecommandationsResultat recommandations_recommander(Recommandations *r,
    Connexion connexion, const Carte *carte);
/**
 * Ends an active recommendation using the legacy refusal groups. Use recommandations_traiter
 * for exact RM-31 errors
 *
 * @param r recommendation controller
 * @param connexion author's connection
 * @param carte card to repudiate
 * @return RECOMMANDATIONS_OK on success, or a repudiation error
 */
RecommandationsResultat recommandations_repudier(Recommandations *r,
    Connexion connexion, const Carte *carte);
/**
 * Processes a recommendation action with distinct inactive and archived refusals for RM-31
 *
 * @param r recommendation controller
 * @param connexion author's connection
 * @param carte target card, or NULL if missing
 * @param type requested action type
 * @return RECOMMANDATIONS_OK on success, or a detailed recommendation error
 */
RecommandationsResultat recommandations_traiter(Recommandations *, Connexion,
    const Carte *, RecommandationType);
/**
 * Encodes a RECOMMANDER|author|card or REPUDIER|author|card block payload
 *
 * @param action typed recommendation action to encode
 * @param bloc output buffer for the NUL-terminated payload
 * @param capacite capacity of the buffer in bytes
 * @return payload byte length excluding the terminator, or 0 on failure
 */
size_t recommandations_serialiser(const RecommandationAction *, char *, size_t);
/**
 * Applies a recommendation payload in global chain order after chain verification
 *
 * @param r recommendation controller
 * @param bloc verified block payload
 * @param carte card identified by the action
 * @return RECOMMANDATIONS_OK on success, or a replay error
 */
RecommandationsResultat recommandations_rejouer(Recommandations *,
    const char *bloc, const Carte *);
typedef struct {
    char auteur[33];
    uint64_t carte_id;
    int active;
} RecommandationVue;
typedef struct {
    char auteur[33];
    /* 1 if moved to the winner. In that case notify removal from the loser and
     * addition to the winner. 0 if removed only because the author already
     * recommended the winner. */
    int transferee;
} RecommandationTransfert;
/**
 * Counts distinct active authors under the state read lock. See valeur.c for the RM-12 value
 * calculation
 *
 * @param r recommendation controller
 * @param carte_id card ID
 * @return number of distinct active authors for the card
 */
size_t recommandations_actives(Recommandations *r, uint64_t carte_id);
/**
 * Counts distinct active authors for RM-12 and RM-13. Hold the shared state lock for both card
 * and recommendation reads
 *
 * @param r recommendation controller
 * @param carte_id card ID
 * @return number of distinct active authors for the card
 */
size_t recommandations_actives_verrouillees(const Recommandations *r, uint64_t carte_id);
/**
 * Enumerates recommendations under the state read lock for GET_CONTEXT
 *
 * @param r recommendation controller
 * @param sortie optional output array of recommendation views
 * @param capacite capacity of the output array
 * @return total number of recommendation entries
 */
size_t recommandations_lister(Recommandations *r, RecommandationVue *sortie, size_t capacite);
/** Lists recommendations while the caller holds the state lock. */
size_t recommandations_lister_verrouillees(Recommandations *r, RecommandationVue *sortie,
                                           size_t capacite);
/**
 * Transfers recommendations under the shared state write lock, merging active duplicates. The
 * copied results support REC|pseudo|idPerdante|false and, when transferred,
 * REC|pseudo|idGagnante|true notifications
 *
 * @param r recommendation controller
 * @param perdante losing card ID
 * @param gagnante winning card ID
 * @param transferts optional output array of affected authors
 * @param capacite capacity of the output array
 * @return total number of active recommendations affected on the losing card
 */
size_t recommandations_transferer_verrouillees(Recommandations *r,
    uint64_t perdante, uint64_t gagnante,
    RecommandationTransfert *transferts, size_t capacite);
/**
 * Restores each historical recommendation from validated chain or state data before accepting
 * clients. Use its current card and active flag, including after an RM-17 transfer. Active
 * duplicates are rejected and inactive entries are retained
 *
 * @param r recommendation controller
 * @param auteur recorded author's username
 * @param carte_id current card ID
 * @param active nonzero if the entry is active
 * @return RECOMMANDATIONS_OK on success, or a validation, duplicate or memory error
 */
RecommandationsResultat recommandations_restaurer(Recommandations *r,
    const char *auteur, uint64_t carte_id, int active);
#endif
