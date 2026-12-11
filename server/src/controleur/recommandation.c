#include "controleur/recommandation.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RECOMMANDATION_BLOC_CAPACITE sizeof("RECOMMANDER|" "12345678901234567890123456789012|" "18446744073709551615")

typedef struct Recommandation {
    char auteur[33];
    uint64_t carte_id;
    int active;
    struct Recommandation *suivante;
} Recommandation;

struct Recommandations {
    Comptes *sessions;
    CRYPTO_RWLOCK *verrou_chaine;
    CRYPTO_RWLOCK *verrou_etat;
    RecommandationsEnregistrer enregistrer;
    void *contexte;
    Recommandation *liste;
};

/**
 * Creates the recommendation projection using borrowed sessions, distinct chain/state locks
 * and a persistence callback
 *
 * @param sessions borrowed session registry
 * @param verrou_chaine chain lock for validation and persistence
 * @param verrou_etat distinct shared state lock
 * @param enregistrer durable persistence callback
 * @param contexte context passed to the callback
 * @return new recommendation controller, or NULL on invalid input or allocation failure
 */
Recommandations *recommandations_creer(Comptes *sessions, CRYPTO_RWLOCK *verrou_chaine,
                                       CRYPTO_RWLOCK *verrou_etat,
                                       RecommandationsEnregistrer enregistrer, void *contexte)
{
    Recommandations *r;
    if (!sessions || !verrou_chaine || !verrou_etat || verrou_chaine == verrou_etat)
        return NULL;
    r = calloc(1, sizeof *r);
    if (r) {
        r->sessions = sessions;
        r->verrou_chaine = verrou_chaine;
        r->verrou_etat = verrou_etat;
        r->enregistrer = enregistrer;
        r->contexte = contexte;
    }
    return r;
}

/**
 * Frees recommendation entries after all workers have stopped. Borrowed sessions and the lock
 * remain owned by the caller
 *
 * @param r recommendation controller to free
 */
void recommandations_detruire(Recommandations *r)
{
    if (!r)
        return;
    while (r->liste) {
        Recommandation *ancienne = r->liste;
        r->liste = ancienne->suivante;
        free(ancienne);
    }
    free(r);
}

/**
 * Compares two validated usernames case-insensitively
 *
 * @param a first validated username
 * @param b second validated username
 * @return 1 if the usernames refer to the same account, 0 otherwise
 */
static int meme_pseudo(const char *a, const char *b)
{
    char x[33], y[33];
    comptes_cle_pseudo(a, x);
    comptes_cle_pseudo(b, y);
    return !strcmp(x, y);
}

/**
 * Finds an active recommendation for an author (case-insensitive) and card ID. The caller must
 * hold the chain or state lock
 *
 * @param r recommendation controller
 * @param auteur author's username
 * @param id card ID
 * @return active matching entry, or NULL if absent
 */
static Recommandation *active(Recommandations *r, const char *auteur, uint64_t id)
{
    Recommandation *p;
    for (p = r->liste; p; p = p->suivante)
        if (p->active && p->carte_id == id && meme_pseudo(p->auteur, auteur))
            return p;
    return NULL;
}

/**
 * Encodes a RECOMMANDER|author|card or REPUDIER|author|card block payload
 *
 * @param action typed recommendation action to encode
 * @param bloc output buffer for the NUL-terminated payload
 * @param capacite capacity of the buffer in bytes
 * @return payload byte length excluding the terminator, or 0 on failure
 */
size_t recommandations_serialiser(const RecommandationAction *action, char *bloc, size_t capacite)
{
    int taille;
    if (!bloc || !capacite)
        return 0;
    bloc[0] = '\0';
    if (!action || !action->carte_id ||
        (action->type != RECOMMANDER && action->type != REPUDIER) ||
        !memchr(action->auteur, '\0', sizeof action->auteur) ||
        !comptes_pseudo_valide(action->auteur))
        return 0;
    taille = snprintf(bloc, capacite, "%s|%s|%" PRIu64,
        action->type == RECOMMANDER ? "RECOMMANDER" : "REPUDIER", action->auteur, action->carte_id);
    if (taille <= 0 || (size_t)taille >= capacite) {
        bloc[0] = '\0';
        return 0;
    }
    return (size_t)taille;
}

/**
 * Validates and applies the action under the write lock. Live actions commit before projection
 *
 * @param r recommendation controller
 * @param action action to validate and apply
 * @param carte target card
 * @param enregistrer nonzero to persist a live action, zero during replay
 * @return RECOMMANDATIONS_OK on success, or a validation, memory or storage error
 */
static RecommandationsResultat appliquer(Recommandations *r, RecommandationAction *action,
                                         const Carte *carte, int enregistrer)
{
    Recommandation *existante, *nouvelle = NULL;
    CarteVue vue;
    if (!carte)
        return RECOMMANDATIONS_CARTE_ABSENTE;
    vue = carte_lire(carte);
    if (!carte_action_autorisee(vue.statut,
                                action->type == RECOMMANDER ? CARTE_RECOMMANDER : CARTE_REPUDIER))
        return vue.statut == ARCHIVEE ? RECOMMANDATIONS_CARTE_ARCHIVEE : RECOMMANDATIONS_CARTE_INACTIVE;
    existante = active(r, action->auteur, vue.id);
    if (action->type == RECOMMANDER) {
        if (existante)
            return RECOMMANDATIONS_DEJA_ACTIVE;
        nouvelle = calloc(1, sizeof *nouvelle);
        if (!nouvelle)
            return RECOMMANDATIONS_MEMOIRE;
        strcpy(nouvelle->auteur, action->auteur);
        nouvelle->carte_id = vue.id;
        nouvelle->active = 1;
    } else if (!existante)
        return RECOMMANDATIONS_ACTIVE_ABSENTE;

    action->carte_id = vue.id;
    if (enregistrer && (!r->enregistrer || r->enregistrer(r->contexte, action) != 1)) {
        free(nouvelle);
        return RECOMMANDATIONS_ENREGISTREMENT_ECHOUE;
    }
    CRYPTO_THREAD_write_lock(r->verrou_etat);
    if (nouvelle) {
        nouvelle->suivante = r->liste;
        r->liste = nouvelle;
    } else
        existante->active = 0;
    CRYPTO_THREAD_unlock(r->verrou_etat);
    return RECOMMANDATIONS_OK;
}

/**
 * Resolves the authenticated author before validating a live action
 *
 * @param r recommendation controller
 * @param connexion author's connection
 * @param carte target card, or NULL if missing
 * @param type requested action type
 * @return RECOMMANDATIONS_OK on success, or a detailed recommendation error
 */
RecommandationsResultat recommandations_traiter(Recommandations *r, Connexion connexion,
                                                 const Carte *carte, RecommandationType type)
{
    RecommandationAction action = {0};
    RecommandationsResultat resultat;
    if (!r)
        return RECOMMANDATIONS_INVALIDES;
    CRYPTO_THREAD_write_lock(r->verrou_chaine);
    if (!comptes_session(r->sessions, connexion, action.auteur))
        resultat = RECOMMANDATIONS_NON_AUTHENTIFIE;
    else if (type != RECOMMANDER && type != REPUDIER)
        resultat = RECOMMANDATIONS_INVALIDES;
    else {
        action.type = type;
        resultat = appliquer(r, &action, carte, 1);
    }
    CRYPTO_THREAD_unlock(r->verrou_chaine);
    return resultat;
}

/**
 * Keeps the existing status result for callers that only need a broad refusal
 *
 * @param r detailed recommendation result
 * @return RECOMMANDATIONS_STATUT_INTERDIT for inactive or archived refusals, or the original
 *     result
 */
static RecommandationsResultat statut_commun(RecommandationsResultat r)
{
    if (r == RECOMMANDATIONS_CARTE_INACTIVE || r == RECOMMANDATIONS_CARTE_ARCHIVEE)
        return RECOMMANDATIONS_STATUT_INTERDIT;
    return r;
}

/**
 * Records a recommendation on an ACTIVE card if the connected author has no active
 * recommendation on it
 *
 * @param r recommendation controller
 * @param connexion author's connection
 * @param carte card to recommend
 * @return RECOMMANDATIONS_OK on success, or a recommendation error
 */
RecommandationsResultat recommandations_recommander(Recommandations *r, Connexion connexion,
                                                    const Carte *carte)
{
    return statut_commun(recommandations_traiter(r, connexion, carte, RECOMMANDER));
}

/**
 * Ends the connected author's active recommendation on an active or inactive card
 *
 * @param r recommendation controller
 * @param connexion author's connection
 * @param carte card to repudiate
 * @return RECOMMANDATIONS_OK on success, or a repudiation error
 */
RecommandationsResultat recommandations_repudier(Recommandations *r, Connexion connexion,
                                                 const Carte *carte)
{
    return statut_commun(recommandations_traiter(r, connexion, carte, REPUDIER));
}

/**
 * Applies the same projection as live actions, with the recorded author and card ID
 *
 * @param r recommendation controller
 * @param bloc verified block payload
 * @param carte card identified by the action
 * @return RECOMMANDATIONS_OK on success, or a replay error
 */
RecommandationsResultat recommandations_rejouer(Recommandations *r,
    const char *bloc, const Carte *carte)
{
    RecommandationAction action = {0};
    char canonique[RECOMMANDATION_BLOC_CAPACITE];
    const char *auteur, *separateur;
    uintmax_t id;
    RecommandationsResultat resultat;
    if (!r || !bloc || strlen(bloc) >= sizeof canonique)
        return RECOMMANDATIONS_INVALIDES;
    if (!strncmp(bloc, "RECOMMANDER|", sizeof "RECOMMANDER|" - 1)) {
        action.type = RECOMMANDER;
        auteur = bloc + sizeof "RECOMMANDER|" - 1;
    } else if (!strncmp(bloc, "REPUDIER|", sizeof "REPUDIER|" - 1)) {
        action.type = REPUDIER;
        auteur = bloc + sizeof "REPUDIER|" - 1;
    } else
        return RECOMMANDATIONS_INVALIDES;
    separateur = strchr(auteur, '|');
    if (!separateur || (size_t)(separateur - auteur) >= sizeof action.auteur)
        return RECOMMANDATIONS_INVALIDES;
    memcpy(action.auteur, auteur, (size_t)(separateur - auteur));
    id = strtoumax(separateur + 1, NULL, 10);
    if (id > UINT64_MAX)
        return RECOMMANDATIONS_INVALIDES;
    action.carte_id = (uint64_t)id;
    if (!recommandations_serialiser(&action, canonique, sizeof canonique) || strcmp(canonique, bloc))
        return RECOMMANDATIONS_INVALIDES;
    if (!carte)
        return RECOMMANDATIONS_CARTE_ABSENTE;
    CRYPTO_THREAD_write_lock(r->verrou_chaine);
    resultat = carte_lire(carte).id == action.carte_id
        ? appliquer(r, &action, carte, 0) : RECOMMANDATIONS_INVALIDES;
    CRYPTO_THREAD_unlock(r->verrou_chaine);
    return resultat;
}

/**
 * Counts distinct active authors for a card without acquiring a lock. The caller must hold the
 * shared state lock
 *
 * @param r recommendation controller
 * @param id card ID
 * @return number of distinct active authors for the card
 */
size_t recommandations_actives_verrouillees(const Recommandations *r, uint64_t id)
{
    const Recommandation *p, *q;
    size_t n = 0;
    if (!r)
        return 0;
    for (p = r->liste; p; p = p->suivante) {
        if (!p->active || p->carte_id != id)
            continue;
        for (q = r->liste; q != p; q = q->suivante)
            if (q->active && q->carte_id == id && meme_pseudo(q->auteur, p->auteur))
                break;
        if (q == p)
            ++n;
    }
    return n;
}

/**
 * Counts distinct active authors while holding the shared state lock for reading
 *
 * @param r recommendation controller
 * @param id card ID
 * @return number of distinct active authors for the card
 */
size_t recommandations_actives(Recommandations *r, uint64_t id)
{
    size_t n;
    if (!r)
        return 0;
    CRYPTO_THREAD_read_lock(r->verrou_etat);
    n = recommandations_actives_verrouillees(r, id);
    CRYPTO_THREAD_unlock(r->verrou_etat);
    return n;
}

/**
 * Enumerates recommendations under the state read lock for GET_CONTEXT
 *
 * @param r recommendation controller
 * @param sortie optional output array of recommendation views
 * @param capacite capacity of the output array
 * @return total number of recommendation entries
 */
size_t recommandations_lister(Recommandations *r, RecommandationVue *sortie, size_t capacite)
{
    if (!r)
        return 0;
    CRYPTO_THREAD_read_lock(r->verrou_etat);
    size_t n = recommandations_lister_verrouillees(r, sortie, capacite);
    CRYPTO_THREAD_unlock(r->verrou_etat);
    return n;
}

/** Copies recommendation views under the caller's state lock. */
size_t recommandations_lister_verrouillees(Recommandations *r, RecommandationVue *sortie,
                                           size_t capacite)
{
    const Recommandation *p;
    size_t n = 0;
    for (p = r->liste; p; p = p->suivante) {
        if (sortie && n < capacite) {
            strcpy(sortie[n].auteur, p->auteur);
            sortie[n].carte_id = p->carte_id;
            sortie[n].active = p->active;
        }
        ++n;
    }
    return n;
}

/**
 * Projects a battle transfer under the state write lock per docs/architecture.md section 4.2.
 * It deactivates each active recommendation on the loser and creates an active entry on the
 * winner for each author who has yet to recommend it. It collects affected authors for
 * post-battle notifications
 *
 * @param r recommendation controller
 * @param perdante losing card ID
 * @param gagnante winning card ID
 * @param transferts optional output array of affected authors
 * @param capacite capacity of the output array
 * @return total number of active recommendations affected on the losing card
 */
size_t recommandations_transferer_verrouillees(Recommandations *r, uint64_t perdante,
                                               uint64_t gagnante,
                                               RecommandationTransfert *transferts,
                                               size_t capacite)
{
    Recommandation *p, *ajouts = NULL, *queue = NULL;
    size_t n = 0;
    if (!r || perdante == gagnante)
        return 0;
    for (p = r->liste; p; p = p->suivante) {
        int transferee;
        if (!p->active || p->carte_id != perdante)
            continue;
        if (active(r, p->auteur, gagnante)) {
            p->active = 0;
            transferee = 0;
        } else {
            Recommandation *nouvelle = calloc(1, sizeof *nouvelle);
            if (nouvelle) {
                strcpy(nouvelle->auteur, p->auteur);
                nouvelle->carte_id = gagnante;
                nouvelle->active = 1;
                if (queue)
                    queue->suivante = nouvelle;
                else
                    ajouts = nouvelle;
                queue = nouvelle;
                p->active = 0;
            } else {
                /* Move in place if allocation fails to preserve committed RM-17 values */
                p->carte_id = gagnante;
            }
            transferee = 1;
        }
        if (transferts && n < capacite) {
            strcpy(transferts[n].auteur, p->auteur);
            transferts[n].transferee = transferee;
        }
        ++n;
    }
    if (queue) {
        queue->suivante = r->liste;
        r->liste = ajouts;
    }
    return n;
}

/**
 * Restores a historical recommendation from validated state while preserving author case.
 * Reject active duplicates without writing a new block
 *
 * @param r recommendation controller
 * @param auteur recorded author's username
 * @param id current card ID
 * @param est_active nonzero if the entry is active
 * @return RECOMMANDATIONS_OK on success, or a validation, duplicate or memory error
 */
RecommandationsResultat recommandations_restaurer(Recommandations *r, const char *auteur,
                                                  uint64_t id, int est_active)
{
    Recommandation *p;
    if (!r || !id || !comptes_pseudo_valide(auteur))
        return RECOMMANDATIONS_INVALIDES;
    CRYPTO_THREAD_write_lock(r->verrou_chaine);
    if (est_active && active(r, auteur, id)) {
        CRYPTO_THREAD_unlock(r->verrou_chaine);
        return RECOMMANDATIONS_DEJA_ACTIVE;
    }
    p = calloc(1, sizeof *p);
    if (!p) {
        CRYPTO_THREAD_unlock(r->verrou_chaine);
        return RECOMMANDATIONS_MEMOIRE;
    }
    strcpy(p->auteur, auteur);
    p->carte_id = id;
    p->active = !!est_active;
    CRYPTO_THREAD_write_lock(r->verrou_etat);
    p->suivante = r->liste;
    r->liste = p;
    CRYPTO_THREAD_unlock(r->verrou_etat);
    CRYPTO_THREAD_unlock(r->verrou_chaine);
    return RECOMMANDATIONS_OK;
}
