#ifndef RECOMMANDATION_H
#define RECOMMANDATION_H
#include "controleur/carte.h"
#include "reseau.h"
#include <openssl/crypto.h>

typedef struct Recommandations Recommandations;
typedef enum { RECOMMANDER, REPUDIER } RecommandationType;
typedef struct {
    RecommandationType type;
    char auteur[33];
    uint64_t carte_id;
} RecommandationAction;
/* Internal results for the controller. */
typedef enum {
    RECOMMANDATIONS_OK, RECOMMANDATIONS_NON_AUTHENTIFIE,
    RECOMMANDATIONS_CARTE_ABSENTE, RECOMMANDATIONS_STATUT_INTERDIT,
    RECOMMANDATIONS_DEJA_ACTIVE, RECOMMANDATIONS_ACTIVE_ABSENTE,
    RECOMMANDATIONS_ENREGISTREMENT_ECHOUE, RECOMMANDATIONS_MEMOIRE,
    RECOMMANDATIONS_INVALIDES, RECOMMANDATIONS_CARTE_INACTIVE,
    RECOMMANDATIONS_CARTE_ARCHIVEE
} RecommandationsResultat;
/* Same persistence contract as CartesEnregistrer, with a typed action.
 * Use recommandations_serialiser to encode the block payload. Return 1 only
 * after durable commit; failure must leave storage unchanged.
 * Synchronous callback: do not reenter, retain pointers or mutate projection.
 */
typedef int (*RecommandationsEnregistrer)(void *, const RecommandationAction *);
/* Borrow the distinct chain mutex (validation + persistence/mining) and state
 * rwlock (RAM projection writes and concurrent reads), plus authenticated
 * sessions. verrou_chaine and verrou_etat must be distinct non-NULL locks.
 * Public operations lock them in order: verrou_chaine then verrou_etat.
 */
Recommandations *recommandations_creer(Comptes *sessions,
    CRYPTO_RWLOCK *verrou_chaine, CRYPTO_RWLOCK *verrou_etat,
    RecommandationsEnregistrer enregistrer, void *contexte);
void recommandations_detruire(Recommandations *r);
/* Historical wrappers that collapse inactive and archived refusals into
 * RECOMMANDATIONS_STATUT_INTERDIT. For exact RM-31 protocol errors, callers and
 * the parser MUST use recommandations_traiter below. */
RecommandationsResultat recommandations_recommander(Recommandations *r,
    Connexion connexion, const Carte *carte);
RecommandationsResultat recommandations_repudier(Recommandations *r,
    Connexion connexion, const Carte *carte);
/* Detailed command handling with distinct inactive and archived statuses (RM-31). */
RecommandationsResultat recommandations_traiter(Recommandations *, Connexion,
    const Carte *, RecommandationType);
/* Encode RECOMMANDER|author|card or REPUDIER|author|card into a caller buffer.
 * Return its byte length on success, zero on failure. */
size_t recommandations_serialiser(const RecommandationAction *, char *, size_t);
/* Replay a recorded block payload after chain verification, in global order. */
RecommandationsResultat recommandations_rejouer(Recommandations *,
    const char *bloc, const Carte *);
typedef struct {
    char auteur[33];
    uint64_t carte_id;
    int active;
} RecommandationVue;
typedef struct {
    char auteur[33];
    /* 1 if moved to the winning card (push false on loser + true on winner);
     * 0 if deactivated only because the author already recommended the winner. */
    int transferee;
} RecommandationTransfert;
/* Distinct active authors count; the RM-12 formula lives in valeur.c. */
size_t recommandations_actives(Recommandations *r, uint64_t carte_id);
/* Unlocked read for RM-12/13: caller MUST hold verrou_etat (read or write)
 * across cards and recommendations reads. */
size_t recommandations_actives_verrouillees(const Recommandations *r, uint64_t carte_id);
/* Enumerate recommendations under verrou_etat (read) for GET_CONTEXT.
 * Copies up to capacite entries into sortie (when non-NULL) and returns the total count. */
size_t recommandations_lister(Recommandations *r, RecommandationVue *sortie, size_t capacite);
/* Project a battle transfer under verrou_etat (write), merging active duplicates.
 * Copies up to capacite affected authors into transferts (when non-NULL) so the server
 * can push REC|pseudo|idPerdante|false and REC|pseudo|idGagnante|true per docs/socket.md.
 * Returns the total number of active recommendations affected on perdante. */
size_t recommandations_transferer_verrouillees(Recommandations *r,
    uint64_t perdante, uint64_t gagnante,
    RecommandationTransfert *transferts, size_t capacite);
/* State restoration ONLY from validated chain/state, before serving clients.
 * Feed every historical recommendation, with its CURRENT card and active flag.
 * This also permits restoring a recommendation already transferred by RM-17
 * onto the winning card. Does not perform a transfer or write any block.
 * An active duplicate is rejected; inactive history entries are retained.
 */
RecommandationsResultat recommandations_restaurer(Recommandations *r,
    const char *auteur, uint64_t carte_id, int active);
#endif
