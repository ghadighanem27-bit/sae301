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

/*
 * Create the recommendation projection using borrowed sessions, distinct chain/state locks
 * and a persistence callback.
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

/*
 * Free recommendation entries after all workers have stopped. Borrowed sessions and the lock
 * remain owned by the caller.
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

/* Compare two validated usernames case-insensitively. */
static int meme_pseudo(const char *a, const char *b)
{
    char x[33], y[33];
    comptes_cle_pseudo(a, x);
    comptes_cle_pseudo(b, y);
    return !strcmp(x, y);
}

/*
 * Find an active recommendation for an author (case-insensitive) and card ID.
 * The caller must hold the chain or state lock.
 */
static Recommandation *active(Recommandations *r, const char *auteur, uint64_t id)
{
    Recommandation *p;
    for (p = r->liste; p; p = p->suivante)
        if (p->active && p->carte_id == id && meme_pseudo(p->auteur, auteur))
            return p;
    return NULL;
}

/* Encode the block payload independently of storage. */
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

/* Validate and apply under the write lock. Live actions commit before projection. */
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

/* Resolve the authenticated author before validating a live action. */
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

/* Keep the existing status result for callers that only need a broad refusal. */
static RecommandationsResultat statut_commun(RecommandationsResultat r)
{
    if (r == RECOMMANDATIONS_CARTE_INACTIVE || r == RECOMMANDATIONS_CARTE_ARCHIVEE)
        return RECOMMANDATIONS_STATUT_INTERDIT;
    return r;
}

/*
 * Record a recommendation on an ACTIVE card if the connected author has no active
 * recommendation on it.
 */
RecommandationsResultat recommandations_recommander(Recommandations *r, Connexion connexion,
                                                    const Carte *carte)
{
    return statut_commun(recommandations_traiter(r, connexion, carte, RECOMMANDER));
}

/*
 * End the connected author's active recommendation. Inactive cards allow repudiation;
 * archived cards do not.
 */
RecommandationsResultat recommandations_repudier(Recommandations *r, Connexion connexion,
                                                 const Carte *carte)
{
    return statut_commun(recommandations_traiter(r, connexion, carte, REPUDIER));
}

/* Apply the same projection as live actions, with the recorded author and card ID. */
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

/*
 * Count distinct active authors for a card without acquiring a lock. The caller must hold
 * the shared state lock.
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

/* Count distinct active authors while holding the shared state lock for reading. */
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

/* Enumerate recommendations under the state read lock for GET_CONTEXT. */
size_t recommandations_lister(Recommandations *r, RecommandationVue *sortie, size_t capacite)
{
    const Recommandation *p;
    size_t n = 0;
    if (!r)
        return 0;
    CRYPTO_THREAD_read_lock(r->verrou_etat);
    for (p = r->liste; p; p = p->suivante) {
        if (sortie && n < capacite) {
            strcpy(sortie[n].auteur, p->auteur);
            sortie[n].carte_id = p->carte_id;
            sortie[n].active = p->active;
        }
        ++n;
    }
    CRYPTO_THREAD_unlock(r->verrou_etat);
    return n;
}

/*
 * Project a battle transfer under the state write lock per docs/architecture.md section 4.2.
 * Each active recommendation on the loser is marked inactive; if the author did not already
 * recommend the winner, a new active entry is inserted for the winner. Record every affected
 * author for the post-battle push sequence.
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
                /* OOM fallback: move in place to preserve committed RM-17 values. */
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

/*
 * Restore a historical recommendation from validated state while preserving author case.
 * Reject active duplicates without writing a new block.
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
