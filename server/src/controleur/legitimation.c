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
    CRYPTO_RWLOCK *verrou;
    LegitimationsEnregistrer enregistrer;
    void *contexte;
    Entree *debut, *fin;
};

/* Return the recorded action name for a known type, or NULL for an invalid type. */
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

/* Compare validated usernames using their canonical account keys. */
static int meme_pseudo(const char *a, const char *b)
{
    char x[33], y[33];
    comptes_cle_pseudo(a, x);
    comptes_cle_pseudo(b, y);
    return !strcmp(x, y);
}

/*
 * Normalize ASCII case and spaces in a validated city or country name. Preserve accents and
 * other UTF-8 bytes.
 */
static void normaliser(const char *p, char sortie[241])
{
    size_t n = 0;
    int espace = 0;
    for (; *p; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c == ' ') {
            if (n)
                espace = 1;
            continue;
        }
        if (espace)
            sortie[n++] = ' ';
        espace = 0;
        sortie[n++] = c >= 'A' && c <= 'Z' ? (char)(c + 'a' - 'A') : (char)c;
    }
    sortie[n] = 0;
}

/*
 * Compare both city and country in normalized form; identical city names in different
 * countries remain distinct.
 */
static int meme_ville(CarteVue a, CarteVue b)
{
    char x[241], y[241];
    normaliser(a.champs.ville, x);
    normaliser(b.champs.ville, y);
    if (strcmp(x, y))
        return 0;
    normaliser(a.champs.pays, x);
    normaliser(b.champs.pays, y);
    return !strcmp(x, y);
}

/*
 * Create the action history using borrowed sessions, the shared state lock and a persistence
 * callback.
 */
Legitimations *legitimations_creer(Comptes *s, CRYPTO_RWLOCK *v,
                                   LegitimationsEnregistrer enregistrer, void *contexte)
{
    Legitimations *l;
    if (!s || !v)
        return NULL;
    l = calloc(1, sizeof *l);
    if (l) {
        l->sessions = s;
        l->verrou = v;
        l->enregistrer = enregistrer;
        l->contexte = contexte;
    }
    return l;
}

/*
 * Free the action history after all workers have stopped. Borrowed cards, sessions and the
 * lock are not destroyed.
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

/*
 * Check whether the user has a recorded legitimation for this exact card without acquiring a
 * lock. The caller holds the shared state lock; archival does not erase this history.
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

/* Check the user's recorded legitimation for a card under the shared read lock. */
int legitimations_est_legitime(Legitimations *l, const char *pseudo, uint64_t carte)
{
    int resultat;
    if (!l)
        return 0;
    CRYPTO_THREAD_read_lock(l->verrou);
    resultat = legitimations_est_legitime_verrouillees(l, pseudo, carte);
    CRYPTO_THREAD_unlock(l->verrou);
    return resultat;
}

/*
 * Check authorization, card eligibility and conflicts in RM-29 order under the shared state
 * lock. Enforce the city restriction and prevent ownership changes during battles.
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

/*
 * Project a validated and committed action, then append it to chronological history under
 * the shared write lock. Validation and allocation must have completed before commit.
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

/*
 * Authenticate, validate and persist one action under the shared write lock before
 * projecting it. Return the actual committed block hash when an authentication seal is
 * requested.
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
    CRYPTO_THREAD_write_lock(l->verrou);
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
    comptes_cle_pseudo(auteur, p->vue.auteur);
    p->carte = carte;
    snprintf(action, sizeof action, "%s|%s|%" PRIu64, nom_type(t), p->vue.auteur, p->vue.carte_id);
    if (!l->enregistrer || l->enregistrer(l->contexte, action, strlen(action), p->vue.hash) != 1) {
        free(p);
        resultat = LEGITIMATIONS_STOCKAGE;
        goto fin;
    }
    appliquer(l, p);
    if (sceau)
        memcpy(sceau, p->vue.hash, 65);
fin:
    CRYPTO_THREAD_unlock(l->verrou);
    return resultat;
}

/*
 * Record a legitimation for the connected user on an eligible card, subject to the
 * single-city restriction.
 */
LegitimationsResultat legitimations_legitimer(Legitimations *l, Connexion c, Carte *carte)
{
    return traiter(l, c, carte, LEGITIMATION, NULL);
}

/*
 * Transfer ownership to a legitimate connected claimant when the card is ACTIVE and outside
 * a battle.
 */
LegitimationsResultat legitimations_revendiquer(Legitimations *l, Connexion c, Carte *carte)
{
    return traiter(l, c, carte, REVENDICATION, NULL);
}

/*
 * Authenticate an eligible card for a legitimate connected user and return the committed
 * block hash as its seal.
 */
LegitimationsResultat legitimations_authentifier(Legitimations *l, Connexion c, Carte *carte,
                                                 char sceau[65])
{
    if (!sceau)
        return LEGITIMATIONS_INVALIDES;
    return traiter(l, c, carte, AUTHENTIFICATION, sceau);
}

/*
 * Copy a zero-based chronological history entry under the shared read lock without exposing
 * internal pointers.
 */
int legitimations_lire(Legitimations *l, size_t index, LegitimationVue *sortie)
{
    Entree *p;
    if (!l || !sortie)
        return 0;
    CRYPTO_THREAD_read_lock(l->verrou);
    for (p = l->debut; p && index; p = p->suivante)
        --index;
    if (p)
        *sortie = p->vue;
    CRYPTO_THREAD_unlock(l->verrou);
    return p != NULL;
}

/* Check that a recorded block hash contains exactly 64 hexadecimal characters. */
static int hash_valide(const char *hash)
{
    size_t i;
    if (!hash || strlen(hash) != 64)
        return 0;
    for (i = 0; i < 64; ++i)
        if (!((hash[i] >= '0' && hash[i] <= '9') || (hash[i] >= 'a' && hash[i] <= 'f') ||
              (hash[i] >= 'A' && hash[i] <= 'F')))
            return 0;
    return 1;
}

/*
 * Parse a canonical recorded action and project it using the verified block hash in global
 * chain order. Replay acquires the shared write lock and performs no persistence or session
 * lookup.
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
    CRYPTO_THREAD_write_lock(l->verrou);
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
    comptes_cle_pseudo(auteur, p->vue.auteur);
    memcpy(p->vue.hash, hash, 65);
    p->carte = carte;
    appliquer(l, p);
fin:
    CRYPTO_THREAD_unlock(l->verrou);
    return resultat;
}
