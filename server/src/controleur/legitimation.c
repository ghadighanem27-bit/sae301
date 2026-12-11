#include "controleur/legitimation.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct Entree {
    LegitimationVue vue;
    Carte *carte;
    struct Entree *suivante;
} Entree;

struct Legitimations {
    Comptes *sessions;
    CRYPTO_RWLOCK *verrou_chaine;
    CRYPTO_RWLOCK *verrou_etat;
    LegitimationsEnregistrer enregistrer;
    void *contexte;
    Entree *debut, *fin;
};

/**
 * Returns the recorded action name for a known type, or NULL for an invalid type
 *
 * @param t legitimation action type
 * @return recorded action name, or NULL for an unknown type
 */
static const char *nom_type(LegitimationType t)
{
    switch (t) {
    case LEGITIMATION:
        return "LEGITIMATION";
    case REVENDICATION:
        return "REVENDICATION";
    case AUTHENTIFICATION:
        return "AUTHENTIFICATION";
    default:
        return NULL;
    }
}

/**
 * Compares validated usernames using their canonical account keys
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
 * Compares the normalized city and country of two cards
 *
 * @param a first card view
 * @param b second card view
 * @return 1 if the normalized city and country match, 0 otherwise
 */
static int meme_ville(CarteVue a, CarteVue b)
{
    char x[241], y[241];
    carte_normaliser_texte(a.champs.ville, x);
    carte_normaliser_texte(b.champs.ville, y);
    if (strcmp(x, y))
        return 0;
    carte_normaliser_texte(a.champs.pays, x);
    carte_normaliser_texte(b.champs.pays, y);
    return !strcmp(x, y);
}

/**
 * Creates the action history using borrowed sessions, distinct chain/state locks and a
 * persistence callback
 *
 * @param s borrowed session registry
 * @param verrou_chaine chain lock for validation and persistence
 * @param verrou_etat distinct shared state lock
 * @param enregistrer callback that commits the block and returns its hash
 * @param contexte context passed to the callback
 * @return new legitimation controller, or NULL on invalid input or allocation failure
 */
Legitimations *legitimations_creer(Comptes *s, CRYPTO_RWLOCK *verrou_chaine,
                                   CRYPTO_RWLOCK *verrou_etat,
                                   LegitimationsEnregistrer enregistrer, void *contexte)
{
    Legitimations *l;
    if (!s || !verrou_chaine || !verrou_etat || verrou_chaine == verrou_etat)
        return NULL;
    l = calloc(1, sizeof *l);
    if (l) {
        l->sessions = s;
        l->verrou_chaine = verrou_chaine;
        l->verrou_etat = verrou_etat;
        l->enregistrer = enregistrer;
        l->contexte = contexte;
    }
    return l;
}

/**
 * Frees the action history after all workers have stopped. The caller owns the borrowed cards,
 * sessions and locks
 *
 * @param l legitimation controller to free
 */
void legitimations_detruire(Legitimations *l)
{
    if (!l)
        return;
    while (l->debut) {
        Entree *p = l->debut;
        l->debut = p->suivante;
        free(p);
    }
    free(l);
}

/**
 * Checks whether the user has legitimized this card, including after archival. The caller
 * holds the shared state lock
 *
 * @param l legitimation controller
 * @param pseudo username to look up
 * @param carte card ID
 * @return 1 if the user has legitimized the card, 0 otherwise
 */
int legitimations_est_legitime_verrouillees(const Legitimations *l, const char *pseudo,
                                            uint64_t carte)
{
    const Entree *p;
    if (!l || !comptes_pseudo_valide(pseudo))
        return 0;
    for (p = l->debut; p; p = p->suivante)
        if (p->vue.type == LEGITIMATION && p->vue.carte_id == carte &&
            meme_pseudo(p->vue.auteur, pseudo))
            return 1;
    return 0;
}

/**
 * Checks the user's recorded legitimation for a card under the shared read lock
 *
 * @param l legitimation controller
 * @param pseudo username to look up
 * @param carte card ID
 * @return 1 if the user has legitimized the card, 0 otherwise
 */
int legitimations_est_legitime(Legitimations *l, const char *pseudo, uint64_t carte)
{
    int resultat;
    if (!l)
        return 0;
    CRYPTO_THREAD_read_lock(l->verrou_etat);
    resultat = legitimations_est_legitime_verrouillees(l, pseudo, carte);
    CRYPTO_THREAD_unlock(l->verrou_etat);
    return resultat;
}

/**
 * Checks authorization, card eligibility and conflicts in RM-29 order under the shared state
 * lock. Enforce the city restriction and prevent ownership changes during battles
 *
 * @param l legitimation controller
 * @param t requested action type
 * @param auteur authenticated username
 * @param carte card to check
 * @return LEGITIMATIONS_OK if the action is permitted, or a validation error
 */
static LegitimationsResultat valider(Legitimations *l, LegitimationType t, const char *auteur,
                                     Carte *carte)
{
    CarteVue v;
    Entree *p;
    int legitime;
    if (!carte)
        return LEGITIMATIONS_CARTE_ABSENTE;
    v = carte_lire(carte);
    legitime = legitimations_est_legitime_verrouillees(l, auteur, v.id);

    if (t != LEGITIMATION && !legitime)
        return LEGITIMATIONS_NON_LEGITIME;
    if (v.statut == ARCHIVEE)
        return LEGITIMATIONS_CARTE_ARCHIVEE;
    if (v.statut != ACTIVE)
        return LEGITIMATIONS_CARTE_INACTIVE;
    if (t == LEGITIMATION) {
        if (legitime)
            return LEGITIMATIONS_DEJA_LEGITIME;
        for (p = l->debut; p; p = p->suivante)
            if (p->vue.type == LEGITIMATION && meme_pseudo(p->vue.auteur, auteur)) {
                CarteVue precedente = carte_lire(p->carte);
                if (precedente.statut != ARCHIVEE && !meme_ville(v, precedente))
                    return LEGITIMATIONS_AUTRE_VILLE;
            }
    } else if (t == REVENDICATION) {
        if (meme_pseudo(v.proprietaire, auteur))
            return LEGITIMATIONS_DEJA_PROPRIETAIRE;
        if (carte_en_battle(carte))
            return LEGITIMATIONS_BATTLE_EN_COURS;
    } else if (v.verifiee)
        return LEGITIMATIONS_DEJA_AUTHENTIFIEE;
    return LEGITIMATIONS_OK;
}

/**
 * Projects a validated and committed action, then appends it to chronological history under
 * the shared write lock. Validation and allocation must have completed before commit
 *
 * @param l legitimation controller
 * @param p allocated and committed history entry
 */
static void appliquer(Legitimations *l, Entree *p)
{

    if (p->vue.type == REVENDICATION)
        carte_appliquer_proprietaire(p->carte, p->vue.auteur);
    else if (p->vue.type == AUTHENTIFICATION)
        carte_appliquer_verification(p->carte, 1);
    if (l->fin)
        l->fin->suivante = p;
    else
        l->debut = p;
    l->fin = p;
}

/**
 * Authenticates, validates and persists one action under the chain mutex, then briefly takes
 * the state write lock to publish it. It copies the committed block hash when requested
 *
 * @param l legitimation controller
 * @param connexion requester's connection
 * @param carte card to update
 * @param t requested action type
 * @param sceau optional output buffer for the block hash (65 chars)
 * @return LEGITIMATIONS_OK on success, or an action error
 */
static LegitimationsResultat traiter(Legitimations *l, Connexion connexion, Carte *carte,
                                     LegitimationType t, char *sceau)
{
    char auteur[33], action[96];
    Entree *p;
    LegitimationsResultat resultat;
    if (sceau)
        sceau[0] = 0;
    if (!l)
        return LEGITIMATIONS_INVALIDES;
    CRYPTO_THREAD_write_lock(l->verrou_chaine);
    if (!comptes_session(l->sessions, connexion, auteur)) {
        resultat = LEGITIMATIONS_NON_AUTHENTIFIE;
        goto fin;
    }
    resultat = valider(l, t, auteur, carte);
    if (resultat != LEGITIMATIONS_OK)
        goto fin;
    p = calloc(1, sizeof *p);
    if (!p) {
        resultat = LEGITIMATIONS_MEMOIRE;
        goto fin;
    }
    p->vue.type = t;
    p->vue.carte_id = carte_lire(carte).id;
    strcpy(p->vue.auteur, auteur);
    p->carte = carte;
    snprintf(action, sizeof action, "%s|%s|%" PRIu64, nom_type(t), p->vue.auteur, p->vue.carte_id);
    if (!l->enregistrer || l->enregistrer(l->contexte, action, strlen(action), p->vue.hash) != 1) {
        free(p);
        resultat = LEGITIMATIONS_STOCKAGE;
        goto fin;
    }
    CRYPTO_THREAD_write_lock(l->verrou_etat);
    appliquer(l, p);
    CRYPTO_THREAD_unlock(l->verrou_etat);
    if (sceau)
        memcpy(sceau, p->vue.hash, 65);
fin:
    CRYPTO_THREAD_unlock(l->verrou_chaine);
    return resultat;
}

/**
 * Records a legitimation for the connected user on an eligible card, subject to the
 * single-city restriction
 *
 * @param l legitimation controller
 * @param c requester's connection
 * @param carte card to legitimize
 * @return LEGITIMATIONS_OK on success, or a legitimation error
 */
LegitimationsResultat legitimations_legitimer(Legitimations *l, Connexion c, Carte *carte)
{
    return traiter(l, c, carte, LEGITIMATION, NULL);
}

/**
 * Transfers ownership to a legitimate connected claimant when the card is ACTIVE and outside a
 * battle
 *
 * @param l legitimation controller
 * @param c claimant's connection
 * @param carte card to claim
 * @return LEGITIMATIONS_OK on success, or a claim error
 */
LegitimationsResultat legitimations_revendiquer(Legitimations *l, Connexion c, Carte *carte)
{
    return traiter(l, c, carte, REVENDICATION, NULL);
}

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
LegitimationsResultat legitimations_authentifier(Legitimations *l, Connexion c, Carte *carte,
                                                 char sceau[65])
{
    if (!sceau)
        return LEGITIMATIONS_INVALIDES;
    return traiter(l, c, carte, AUTHENTIFICATION, sceau);
}

/**
 * Copies a zero-based chronological history entry under the shared read lock without exposing
 * internal pointers
 *
 * @param l legitimation controller
 * @param index zero-based history index
 * @param sortie output copy of the history entry
 * @return 1 if the entry was copied, 0 otherwise
 */
int legitimations_lire(Legitimations *l, size_t index, LegitimationVue *sortie)
{
    Entree *p;
    if (!l || !sortie)
        return 0;
    CRYPTO_THREAD_read_lock(l->verrou_etat);
    for (p = l->debut; p && index; p = p->suivante)
        --index;
    if (p)
        *sortie = p->vue;
    CRYPTO_THREAD_unlock(l->verrou_etat);
    return p != NULL;
}

/** Visits each action once in chronological order under the caller's state lock. */
int legitimations_visiter_verrouillees(const Legitimations *l,
                                     int (*visiter)(void *, const LegitimationVue *),
                                     void *contexte)
{
    for (const Entree *p = l->debut; p; p = p->suivante) {
        if (!visiter(contexte, &p->vue))
            return 0;
    }
    return 1;
}

/**
 * Checks that a recorded block hash contains exactly 64 lowercase hexadecimal characters
 *
 * @param hash NUL-terminated block hash to check
 * @return 1 for a valid lowercase hexadecimal hash, 0 otherwise
 */
static int hash_valide(const char *hash)
{
    size_t i;
    if (!hash || strlen(hash) != 64)
        return 0;
    for (i = 0; i < 64; ++i)
        if (!((hash[i] >= '0' && hash[i] <= '9') || (hash[i] >= 'a' && hash[i] <= 'f')))
            return 0;
    return 1;
}

/**
 * Parses a canonical recorded action and projects it using the verified block hash in global
 * chain order. Replay acquires the shared write lock and performs no persistence or session
 * lookup
 *
 * @param l legitimation controller
 * @param action verified block payload
 * @param hash NUL-terminated hash of the verified block
 * @param carte card identified by the action
 * @return LEGITIMATIONS_OK on success, or a replay error
 */
LegitimationsResultat legitimations_rejouer(Legitimations *l, const char *action, const char *hash,
                                            Carte *carte)
{
    char copie[96], canonique[96], *auteur, *id;
    uint64_t nombre = 0;
    const char *chiffre;
    LegitimationType t;
    LegitimationsResultat resultat;
    Entree *p;
    if (!l || !action || strlen(action) >= sizeof copie || !hash_valide(hash))
        return LEGITIMATIONS_INVALIDES;
    strcpy(copie, action);
    auteur = strchr(copie, '|');
    if (!auteur)
        return LEGITIMATIONS_INVALIDES;
    *auteur++ = 0;
    id = strchr(auteur, '|');
    if (!id)
        return LEGITIMATIONS_INVALIDES;
    *id++ = 0;
    if (!strcmp(copie, "LEGITIMATION"))
        t = LEGITIMATION;
    else if (!strcmp(copie, "REVENDICATION"))
        t = REVENDICATION;
    else if (!strcmp(copie, "AUTHENTIFICATION"))
        t = AUTHENTIFICATION;
    else
        return LEGITIMATIONS_INVALIDES;
    if (!comptes_pseudo_valide(auteur) || !*id)
        return LEGITIMATIONS_INVALIDES;
    for (chiffre = id; *chiffre; ++chiffre) {
        unsigned d = (unsigned char)*chiffre - (unsigned)'0';
        if (d > 9 || nombre > (UINT64_MAX - d) / 10)
            return LEGITIMATIONS_INVALIDES;
        nombre = nombre * 10 + d;
    }
    snprintf(canonique, sizeof canonique, "%s|%s|%" PRIu64, nom_type(t), auteur, nombre);
    if (!nombre || strcmp(canonique, action))
        return LEGITIMATIONS_INVALIDES;
    CRYPTO_THREAD_write_lock(l->verrou_chaine);
    if (!carte || carte_lire(carte).id != nombre) {
        resultat = LEGITIMATIONS_CARTE_ABSENTE;
        goto fin;
    }
    resultat = valider(l, t, auteur, carte);
    if (resultat != LEGITIMATIONS_OK)
        goto fin;
    p = calloc(1, sizeof *p);
    if (!p) {
        resultat = LEGITIMATIONS_MEMOIRE;
        goto fin;
    }
    p->vue.type = t;
    p->vue.carte_id = nombre;
    strcpy(p->vue.auteur, auteur);
    memcpy(p->vue.hash, hash, 65);
    p->carte = carte;
    CRYPTO_THREAD_write_lock(l->verrou_etat);
    appliquer(l, p);
    CRYPTO_THREAD_unlock(l->verrou_etat);
fin:
    CRYPTO_THREAD_unlock(l->verrou_chaine);
    return resultat;
}
