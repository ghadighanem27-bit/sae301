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
    char cle[33];
    if (!carte)
        return RECOMMANDATIONS_CARTE_ABSENTE;
    vue = carte_lire(carte);
    if (!carte_action_autorisee(vue.statut,
                                action->type == RECOMMANDER ? CARTE_RECOMMANDER : CARTE_REPUDIER))
        return vue.statut == ARCHIVEE ? RECOMMANDATIONS_CARTE_ARCHIVEE : RECOMMANDATIONS_CARTE_INACTIVE;
    comptes_cle_pseudo(action->auteur, cle);
    existante = active(r, cle, vue.id);
    if (action->type == RECOMMANDER) {
        if (existante)
            return RECOMMANDATIONS_DEJA_ACTIVE;
        nouvelle = calloc(1, sizeof *nouvelle);
        if (!nouvelle)
            return RECOMMANDATIONS_MEMOIRE;
        strcpy(nouvelle->auteur, cle);
        nouvelle->carte_id = vue.id;
        nouvelle->active = 1;
    } else if (!existante)
        return RECOMMANDATIONS_ACTIVE_ABSENTE;

    action->carte_id = vue.id;
    if (enregistrer && (!r->enregistrer || r->enregistrer(r->contexte, action) != 1)) {
        free(nouvelle);
        return RECOMMANDATIONS_ENREGISTREMENT_ECHOUE;
    }
    if (nouvelle) {
        nouvelle->suivante = r->liste;
        r->liste = nouvelle;
    } else
        existante->active = 0;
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
    CRYPTO_THREAD_write_lock(r->verrou);
    if (!comptes_session(r->sessions, connexion, action.auteur))
        resultat = RECOMMANDATIONS_NON_AUTHENTIFIE;
    else if (type != RECOMMANDER && type != REPUDIER)
        resultat = RECOMMANDATIONS_INVALIDES;
    else {
        action.type = type;
        resultat = appliquer(r, &action, carte, 1);
    }
    CRYPTO_THREAD_unlock(r->verrou);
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
    CRYPTO_THREAD_write_lock(r->verrou);
    resultat = carte_lire(carte).id == action.carte_id
        ? appliquer(r, &action, carte, 0) : RECOMMANDATIONS_INVALIDES;
    CRYPTO_THREAD_unlock(r->verrou);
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
