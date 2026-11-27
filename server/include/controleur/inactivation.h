#ifndef INACTIVATION_H
#define INACTIVATION_H

#include "controleur/legitimation.h"

typedef struct Inactivations Inactivations;

/* Internal results; the parser maps them to the documented protocol errors. */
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

/* Borrow the same sessions, legitimacy projection and state lock as the other
 * controllers. Public operations acquire this lock; do not hold it on entry.
 * The persistence callback follows CartesEnregistrer: append exactly one block,
 * return 1 only after durable commit, and leave storage unchanged on failure.
 * It runs under the write lock and must not reenter or change the projection.
 * Destroy after workers stop, before destroying the borrowed dependencies. */
Inactivations *inactivations_creer(Comptes *sessions, CRYPTO_RWLOCK *verrou,
                                   Legitimations *legitimations, CartesEnregistrer enregistrer,
                                   void *contexte);
void inactivations_detruire(Inactivations *inactivations);

InactivationsResultat inactivations_desactiver(Inactivations *, Connexion, Carte *);
InactivationsResultat inactivations_reactiver(Inactivations *, Connexion, Carte *);

/* Replay a verified DESACTIVER_CARTE|author|id or REACTIVER_CARTE|author|id
 * block in global chronological order, after preceding cards and legitimations.
 * No session lookup, new persistence or notification is performed.
 * Use before accepting clients and starting the battle timer. */
InactivationsResultat inactivations_rejouer(Inactivations *, const char *action, Carte *);

#endif
