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
/* Borrow the shared chain/state mutex and authenticated sessions. All instances
 * must use ONE projection for the chain. Other modules must hold this same
 * mutex when changing/destroying cards or replaying state. Public operations
 * lock it themselves: caller must not already hold it. Lifecycle is quiescent.
 */
Recommandations *recommandations_creer(Comptes *sessions,
    CRYPTO_RWLOCK *verrou_etat, RecommandationsEnregistrer enregistrer, void *contexte);
void recommandations_detruire(Recommandations *r);
RecommandationsResultat recommandations_recommander(Recommandations *r,
    Connexion connexion, const Carte *carte);
RecommandationsResultat recommandations_repudier(Recommandations *r,
    Connexion connexion, const Carte *carte);
/* Command handling with distinct inactive and archived statuses. */
RecommandationsResultat recommandations_traiter(Recommandations *, Connexion,
    const Carte *, RecommandationType);
/* Encode RECOMMANDER|author|card or REPUDIER|author|card into a caller buffer.
 * Return its byte length on success, zero on failure. */
size_t recommandations_serialiser(const RecommandationAction *, char *, size_t);
/* Replay a recorded block payload after chain verification, in global order. */
RecommandationsResultat recommandations_rejouer(Recommandations *,
    const char *bloc, const Carte *);
/* Nombre d'auteurs distincts actifs ; la formule RM-12 est dans valeur.c. */
size_t recommandations_actives(Recommandations *r, uint64_t carte_id);
/* Lecture sans prise de verrou pour RM-12/13 : l'appelant DOIT detenir
 * le verrou d'etat partage pendant toute la lecture cartes + recommandations. */
size_t recommandations_actives_verrouillees(const Recommandations *r, uint64_t carte_id);
/* Projection RM-17 sans allocation ni persistance, sous verrou d'ecriture.
 * Les anciens blocs restent intacts ; les doublons actifs sont fusionnes. */
void recommandations_transferer_verrouillees(Recommandations *r,
    uint64_t perdante, uint64_t gagnante);
/* State restoration ONLY from validated chain/state, before serving clients.
 * Feed every historical recommendation, with its CURRENT card and active flag.
 * This also permits restoring a recommendation already transferred by RM-17
 * onto the winning card. Does not perform a transfer or write any block.
 * An active duplicate is rejected; inactive history entries are retained.
 */
RecommandationsResultat recommandations_restaurer(Recommandations *r,
    const char *auteur, uint64_t carte_id, int active);
#endif
