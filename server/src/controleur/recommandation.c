#include "controleur/recommandation.h"
#include <stdlib.h>
#include <string.h>

typedef struct Recommandation {
    char auteur[33];
    uint64_t carte_id;
    int active;
    struct Recommandation *suivante;
} Recommandation;

struct Recommandations {
    Comptes *sessions;
    CRYPTO_RWLOCK *verrou;
    RecommandationsEnregistrer enregistrer;
    void *contexte;
    Recommandation *liste;
};

/*
 * Create the recommendation projection using borrowed sessions, the shared state lock and a
 * persistence callback.
 */
Recommandations *recommandations_creer(Comptes *sessions, CRYPTO_RWLOCK *verrou,
                                       RecommandationsEnregistrer enregistrer, void *contexte)
{
    Recommandations *r;
    if (!sessions || !verrou)
        return NULL;
    r = calloc(1, sizeof *r);
    if (r) {
        r->sessions = sessions;
        r->verrou = verrou;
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

/*
 * Find an active recommendation for a canonical author and card ID. The caller must hold the
 * shared state lock.
 */
static Recommandation *active(Recommandations *r, const char *auteur, uint64_t id)
{
    Recommandation *p;
    for (p = r->liste; p; p = p->suivante)
        if (p->active && p->carte_id == id && !strcmp(p->auteur, auteur))
            return p;
    return NULL;
}

/*
 * Validate a recommendation or repudiation using the authenticated session under the shared
 * write lock. Allocate before persistence and update the projection only after a successful
 * commit.
 */
static RecommandationsResultat traiter(Recommandations *r, Connexion connexion, const Carte *carte,
                                       RecommandationType type)
{
    RecommandationAction action = {0};
    Recommandation *existante, *nouvelle = NULL;
    RecommandationsResultat resultat;
    CarteVue vue;
    if (!r)
        return RECOMMANDATIONS_INVALIDES;
    CRYPTO_THREAD_write_lock(r->verrou);

    if (!comptes_session(r->sessions, connexion, action.auteur)) {
        resultat = RECOMMANDATIONS_NON_AUTHENTIFIE;
        goto fin;
    }
    if (!carte) {
        resultat = RECOMMANDATIONS_CARTE_ABSENTE;
        goto fin;
    }
    vue = carte_lire(carte);
    if (!carte_action_autorisee(vue.statut,
                                type == RECOMMANDER ? CARTE_RECOMMANDER : CARTE_REPUDIER)) {
        resultat = RECOMMANDATIONS_STATUT_INTERDIT;
        goto fin;
    }
    existante = active(r, action.auteur, vue.id);
    if (type == RECOMMANDER) {
        if (existante) {
            resultat = RECOMMANDATIONS_DEJA_ACTIVE;
            goto fin;
        }

        nouvelle = calloc(1, sizeof *nouvelle);
        if (!nouvelle) {
            resultat = RECOMMANDATIONS_MEMOIRE;
            goto fin;
        }
        strcpy(nouvelle->auteur, action.auteur);
        nouvelle->carte_id = vue.id;
        nouvelle->active = 1;
    } else if (!existante) {
        resultat = RECOMMANDATIONS_ACTIVE_ABSENTE;
        goto fin;
    }
    action.type = type;
    action.carte_id = vue.id;
    if (!r->enregistrer || r->enregistrer(r->contexte, &action) != 1) {
        free(nouvelle);
        resultat = RECOMMANDATIONS_ENREGISTREMENT_ECHOUE;
        goto fin;
    }
    if (nouvelle) {
        nouvelle->suivante = r->liste;
        r->liste = nouvelle;
    } else
        existante->active = 0;
    resultat = RECOMMANDATIONS_OK;
fin:
    CRYPTO_THREAD_unlock(r->verrou);
    return resultat;
}

/*
 * Record a recommendation on an ACTIVE card if the connected author has no active
 * recommendation on it.
 */
RecommandationsResultat recommandations_recommander(Recommandations *r, Connexion connexion,
                                                    const Carte *carte)
{
    return traiter(r, connexion, carte, RECOMMANDER);
}

/*
 * End the connected author's active recommendation. Inactive cards allow repudiation;
 * archived cards do not.
 */
RecommandationsResultat recommandations_repudier(Recommandations *r, Connexion connexion,
                                                 const Carte *carte)
{
    return traiter(r, connexion, carte, REPUDIER);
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
            if (q->active && q->carte_id == id && !strcmp(q->auteur, p->auteur))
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
    CRYPTO_THREAD_read_lock(r->verrou);
    n = recommandations_actives_verrouillees(r, id);
    CRYPTO_THREAD_unlock(r->verrou);
    return n;
}

/*
 * Project a battle transfer without allocation or persistence under the shared write lock.
 * Merge active duplicates so each author contributes once to the winner.
 */
void recommandations_transferer_verrouillees(Recommandations *r, uint64_t perdante,
                                             uint64_t gagnante)
{
    Recommandation *p;
    if (!r || perdante == gagnante)
        return;
    for (p = r->liste; p; p = p->suivante) {
        if (!p->active || p->carte_id != perdante)
            continue;
        if (active(r, p->auteur, gagnante))
            p->active = 0;
        else
            p->carte_id = gagnante;
    }
}

/*
 * Restore a historical recommendation from validated state and canonicalize its author.
 * Reject active duplicates without writing a new block.
 */
RecommandationsResultat recommandations_restaurer(Recommandations *r, const char *auteur,
                                                  uint64_t id, int est_active)
{
    Recommandation *p;
    char cle[33];
    if (!r || !id || !comptes_pseudo_valide(auteur))
        return RECOMMANDATIONS_INVALIDES;
    comptes_cle_pseudo(auteur, cle);
    CRYPTO_THREAD_write_lock(r->verrou);
    if (est_active && active(r, cle, id)) {
        CRYPTO_THREAD_unlock(r->verrou);
        return RECOMMANDATIONS_DEJA_ACTIVE;
    }
    p = calloc(1, sizeof *p);
    if (!p) {
        CRYPTO_THREAD_unlock(r->verrou);
        return RECOMMANDATIONS_MEMOIRE;
    }
    strcpy(p->auteur, cle);
    p->carte_id = id;
    p->active = !!est_active;
    p->suivante = r->liste;
    r->liste = p;
    CRYPTO_THREAD_unlock(r->verrou);
    return RECOMMANDATIONS_OK;
}
