#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif
#include "controleur/battle.h"
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <openssl/rand.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif

typedef struct Vote {
    char auteur[33];
    uint64_t carte;
    struct Vote *suivant;
} Vote;

typedef struct Battle {
    BattleVue vue;
    Carte *a, *b;
    char createur[33];
    Vote *votes;
    struct Battle *precedente, *relance, *suivante;
} Battle;

struct Battles {
    Comptes *sessions;
    CRYPTO_RWLOCK *verrou_chaine;
    CRYPTO_RWLOCK *verrou_etat;
    Recommandations *recommandations;
    BattlesServices services;
    Battle *liste;
    uint64_t prochain_id;
    unsigned duree, limite, delai_retry_bdd;
    int64_t prochain_essai_bdd;
    int arret, timer_actif;
#ifdef _WIN32
    HANDLE thread;
#else
    pthread_t thread;
#endif
};

typedef struct BattleNotification {
    int est_fin;
    char proprietaire[33];
    uint64_t id_battle;
    BattleVue vue;
    RecommandationTransfert *transferts;
    size_t nb_transferts;
    struct BattleNotification *suivante;
} BattleNotification;

typedef struct {
    BattleNotification *debut;
    BattleNotification *fin;
} FileNotifications;

/**
 * Reads server time in UTC seconds from the injected clock or the system clock
 *
 * @param b battle controller
 * @return current UTC time in seconds
 */
static int64_t maintenant(Battles *b)
{
    return b->services.maintenant ? b->services.maintenant(b->services.contexte)
                                  : (int64_t)time(NULL);
}

/**
 * Finds a battle by ID while the caller holds the shared state lock
 *
 * @param b battle controller
 * @param id battle ID
 * @return matching battle, or NULL if the ID is unknown
 */
static Battle *chercher(Battles *b, uint64_t id)
{
    Battle *p;
    for (p = b->liste; p; p = p->suivante)
        if (p->vue.id == id)
            return p;
    return NULL;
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
 * Checks existence, authorization, eligibility and conflicts in RM-29 order. The caller holds
 * the chain mutex
 *
 * @param auteur authenticated username
 * @param a first card
 * @param b second card
 * @return BATTLES_OK if the battle can open, or the first validation error
 */
static BattlesResultat valider_lancement(const char *auteur, Carte *a, Carte *b)
{
    CarteVue x = carte_lire(a), y = carte_lire(b);
    char pays_a[241], pays_b[241];
    if (!a || !b)
        return BATTLES_CARTE_ABSENTE;
    if (!meme_pseudo(auteur, x.proprietaire) && !meme_pseudo(auteur, y.proprietaire))
        return BATTLES_INTERDIT;
    if (x.statut == ARCHIVEE || y.statut == ARCHIVEE)
        return BATTLES_CARTE_ARCHIVEE;
    if (x.statut != ACTIVE || y.statut != ACTIVE)
        return BATTLES_CARTE_INACTIVE;
    carte_normaliser_texte(x.champs.pays, pays_a);
    carte_normaliser_texte(y.champs.pays, pays_b);
    if (x.id == y.id || meme_pseudo(x.proprietaire, y.proprietaire) || strcmp(pays_a, pays_b))
        return BATTLES_CARTES_NON_ELIGIBLES;
    if (carte_en_battle(a) || carte_en_battle(b))
        return BATTLES_EN_COURS;
    return BATTLES_OK;
}

/**
 * Counts previous ties by following the recorded predecessor chain
 *
 * @param p battle whose predecessors are counted
 * @return number of previous ties
 */
static size_t egalites(const Battle *p)
{
    size_t n = 0;
    for (p = p->precedente; p; p = p->precedente)
        if (p->vue.type_fin == BATTLE_EGALITE)
            ++n;
    return n;
}

/**
 * Persists exactly one block through the adapter. Success means the block is durably committed
 * before the projection changes
 *
 * @param b battle controller
 * @param bloc NUL-terminated block payload
 * @return 1 after durable commit, 0 on failure
 */
static int enregistrer(Battles *b, const char *bloc)
{
    return b->services.enregistrer &&
           b->services.enregistrer(b->services.contexte, bloc, strlen(bloc)) == 1;
}

/**
 * Publishes a committed battle, links its predecessor and reserves both cards under the shared
 * write lock
 *
 * @param b battle controller
 * @param p committed battle to publish
 */
static void ouvrir(Battles *b, Battle *p)
{
    p->suivante = b->liste;
    b->liste = p;
    if (p->precedente)
        p->precedente->relance = p;
    carte_reserver_battle(p->a, 1);
    carte_reserver_battle(p->b, 1);
    b->prochain_id = p->vue.id == UINT64_MAX ? 0 : p->vue.id + 1;
}

/**
 * Fills a public BattleVue from an internal Battle node
 *
 * @param p source battle
 * @param vue output view
 */
static void remplir_vue(const Battle *p, BattleVue *vue)
{
    *vue = p->vue;
    strcpy(vue->createur, p->createur);
    vue->egalites = egalites(p);
}

/**
 * Projects a committed result under the state write lock, transferring recommendations and
 * archiving the loser when needed. A tie keeps both cards reserved until its relaunch is
 * committed
 *
 * @param b battle controller
 * @param p battle being resolved
 * @param fin recorded outcome
 * @param gagnante winning card ID, or zero when there is no winner
 * @param transferts optional output array for affected recommendations
 * @param capacite capacity of the output array
 * @return total number of recommendations affected
 */
static size_t appliquer_resultat(Battles *b, Battle *p, BattleFin fin, uint64_t gagnante,
                                 RecommandationTransfert *transferts, size_t capacite)
{
    size_t nb_transferts = 0;
    p->vue.type_fin = fin;
    p->vue.gagnante = gagnante;

    if (fin != BATTLE_EGALITE) {
        carte_reserver_battle(p->a, 0);
        carte_reserver_battle(p->b, 0);
    }
    if (gagnante) {
        Carte *perdante = gagnante == p->vue.carte_a ? p->b : p->a;
        nb_transferts = recommandations_transferer_verrouillees(
            b->recommandations, carte_lire(perdante).id, gagnante, transferts, capacite);
        carte_appliquer_statut(perdante, ARCHIVEE);
    }
    return nb_transferts;
}

/**
 * Creates the battle projection with borrowed sessions, recommendations and distinct chain and
 * state locks. It sets defaults and leaves timer startup to battles_demarrer_timer
 *
 * @param s borrowed session registry
 * @param verrou_chaine chain lock for validation and persistence
 * @param verrou_etat distinct shared state lock
 * @param r borrowed recommendation controller
 * @param services clock, persistence and notification callbacks
 * @return new battle controller, or NULL on invalid input or allocation failure
 */
Battles *battles_creer(Comptes *s, CRYPTO_RWLOCK *verrou_chaine, CRYPTO_RWLOCK *verrou_etat,
                       Recommandations *r, BattlesServices services)
{
    Battles *b;
    if (!s || !verrou_chaine || !verrou_etat || verrou_chaine == verrou_etat || !r)
        return NULL;
    b = calloc(1, sizeof *b);
    if (b) {
        b->sessions = s;
        b->verrou_chaine = verrou_chaine;
        b->verrou_etat = verrou_etat;
        b->recommandations = r;
        b->services = services;
        b->prochain_id = 1;
        b->duree = BATTLES_DUREE;
        b->limite = BATTLES_LIMITE_EGALITES;
        b->delai_retry_bdd = BATTLES_DELAI_RETRY_BDD;
    }
    return b;
}

/**
 * Updates parameters for future openings without changing existing recorded deadlines or tie
 * limits
 *
 * @param b battle controller
 * @param duree duration of new battles in seconds
 * @param limite tie limit for new battles
 * @return 1 on success, 0 if the controller is missing or the duration is zero
 */
int battles_parametrer(Battles *b, unsigned duree, unsigned limite)
{
    if (!b || !duree)
        return 0;
    CRYPTO_THREAD_write_lock(b->verrou_chaine);
    CRYPTO_THREAD_write_lock(b->verrou_etat);
    b->duree = duree;
    b->limite = limite;
    CRYPTO_THREAD_unlock(b->verrou_etat);
    CRYPTO_THREAD_unlock(b->verrou_chaine);
    return 1;
}

/**
 * Configures the RM-26 database retry interval in seconds
 *
 * @param b battle controller
 * @param delai_retry_bdd retry delay in seconds
 * @return 1 on success, 0 if the controller is missing or the delay is zero
 */
int battles_parametrer_retry(Battles *b, unsigned delai_retry_bdd)
{
    if (!b || !delai_retry_bdd)
        return 0;
    CRYPTO_THREAD_write_lock(b->verrou_chaine);
    CRYPTO_THREAD_write_lock(b->verrou_etat);
    b->delai_retry_bdd = delai_retry_bdd;
    CRYPTO_THREAD_unlock(b->verrou_etat);
    CRYPTO_THREAD_unlock(b->verrou_chaine);
    return 1;
}

/**
 * Allocates an unpublished battle with a fresh server deadline. Relaunches inherit the
 * original tie limit and creator, but start with no votes
 *
 * @param b battle controller
 * @param a first card
 * @param c second card
 * @param precedente preceding tied battle, or NULL for a new series
 * @return unpublished battle, or NULL if its ID, deadline or allocation fails
 */
static Battle *nouvelle(Battles *b, Carte *a, Carte *c, Battle *precedente)
{
    int64_t date = maintenant(b);
    Battle *p;
    if (!b->prochain_id || date < 0 || date > INT64_MAX - b->duree)
        return NULL;
    p = calloc(1, sizeof *p);
    if (!p)
        return NULL;
    p->a = a;
    p->b = c;
    p->precedente = precedente;
    p->vue.id = b->prochain_id;
    p->vue.carte_a = carte_lire(a).id;
    p->vue.carte_b = carte_lire(c).id;
    p->vue.fin_prevue = date + b->duree;
    p->vue.limite_egalites = precedente ? precedente->vue.limite_egalites : b->limite;
    p->vue.id_battle_precedente = precedente ? precedente->vue.id : 0;
    if (precedente)
        strcpy(p->createur, precedente->createur);
    return p;
}

/**
 * Copies the opponent owner's username for a deferred notification sent after the locks are
 * released
 *
 * @param p newly opened battle
 * @param proprietaire output buffer for the owner's username (33 chars)
 */
static void preparer_notification(Battle *p, char proprietaire[33])
{
    const char *autre = meme_pseudo(p->createur, carte_lire(p->a).proprietaire)
                            ? carte_lire(p->b).proprietaire
                            : carte_lire(p->a).proprietaire;
    strcpy(proprietaire, autre);
}

/**
 * Appends a deferred notification to preserve chronological dispatch order
 *
 * @param file notification queue
 * @param n notification to append
 */
static void enfiler_notification(FileNotifications *file, BattleNotification *n)
{
    if (file->fin)
        file->fin->suivante = n;
    else
        file->debut = n;
    file->fin = n;
}

/**
 * Dispatches and frees deferred notifications after all locks have been released
 *
 * @param b battle controller
 * @param file queue of pending notifications
 */
static void diffuser_notifications(Battles *b, FileNotifications *file)
{
    BattleNotification *liste = file->debut;
    while (liste) {
        BattleNotification *suivante = liste->suivante;
        if (liste->est_fin) {
            if (b->services.informer_fin)
                b->services.informer_fin(b->services.contexte, &liste->vue, liste->transferts,
                                         liste->nb_transferts);
            free(liste->transferts);
        } else if (b->services.informer) {
            b->services.informer(b->services.contexte, liste->proprietaire, liste->id_battle);
        }
        free(liste);
        liste = suivante;
    }
}

/**
 * Authenticates the requester, validates both cards and commits LANCER_BATTLE under the chain
 * mutex. It briefly takes the state write lock to publish the battle and notifies the owner
 * after releasing all locks
 *
 * @param b battle controller
 * @param connexion requester's connection
 * @param a first card, or NULL if missing
 * @param c second card, or NULL if missing
 * @param id required output for the new battle ID, set to zero on refusal
 * @return BATTLES_OK on success, or a detailed battle error
 */
BattlesResultat battles_lancer_detail(Battles *b, Connexion connexion, Carte *a, Carte *c,
                                      uint64_t *id)
{
    char auteur[33], bloc[256], autre[33];
    Battle *p;
    BattlesResultat r;
    uint64_t id_lance = 0;
    if (!b || !id)
        return BATTLES_INVALIDES;
    *id = 0;
    CRYPTO_THREAD_write_lock(b->verrou_chaine);
    if (!comptes_session(b->sessions, connexion, auteur)) {
        r = BATTLES_NON_AUTHENTIFIE;
        goto fin;
    }
    r = valider_lancement(auteur, a, c);
    if (r != BATTLES_OK)
        goto fin;
    p = nouvelle(b, a, c, NULL);
    if (!p) {
        r = BATTLES_MEMOIRE;
        goto fin;
    }
    strcpy(p->createur, auteur);
    snprintf(bloc, sizeof bloc,
             "LANCER_BATTLE|%s|%" PRIu64 "|%" PRIu64 "|%" PRIu64 "|%" PRId64 "|%u", auteur,
             p->vue.id, p->vue.carte_a, p->vue.carte_b, p->vue.fin_prevue, p->vue.limite_egalites);
    if (!enregistrer(b, bloc)) {
        free(p);
        r = BATTLES_STOCKAGE;
        goto fin;
    }
    preparer_notification(p, autre);
    id_lance = p->vue.id;
    CRYPTO_THREAD_write_lock(b->verrou_etat);
    ouvrir(b, p);
    CRYPTO_THREAD_unlock(b->verrou_etat);
    *id = id_lance;
    r = BATTLES_OK;
fin:
    CRYPTO_THREAD_unlock(b->verrou_chaine);
    if (r == BATTLES_OK && b->services.informer)
        b->services.informer(b->services.contexte, autre, id_lance);
    return r;
}

/**
 * Opens a battle using the legacy refusal groups. Use battles_lancer_detail for exact RM-31
 * errors
 *
 * @param b battle controller
 * @param connexion requester's connection
 * @param a first card
 * @param c second card
 * @param id required output for the new battle ID, set to zero on refusal
 * @return BATTLES_OK on success, or a battle error that groups several refusal causes
 */
BattlesResultat battles_lancer(Battles *b, Connexion connexion, Carte *a, Carte *c, uint64_t *id)
{
    BattlesResultat r = battles_lancer_detail(b, connexion, a, c, id);
    switch (r) {
    case BATTLES_CARTE_ABSENTE:
    case BATTLES_CARTES_NON_ELIGIBLES:
    case BATTLES_CARTE_INACTIVE:
    case BATTLES_CARTE_ARCHIVEE:
    case BATTLES_EN_COURS:
        return BATTLES_CONFLIT;
    default:
        return r;
    }
}

/**
 * Checks whether an author has already voted in this battle, ignoring username case. The
 * caller holds the shared state lock
 *
 * @param p battle to search
 * @param auteur voter's username
 * @return 1 if the user has voted, 0 otherwise
 */
static int vote_existe(Battle *p, const char *auteur)
{
    Vote *v;
    for (v = p->votes; v; v = v->suivant)
        if (meme_pseudo(v->auteur, auteur))
            return 1;
    return 0;
}

/**
 * Attaches an already allocated vote and updates its card tally under the shared write lock
 *
 * @param p battle receiving the vote
 * @param v allocated vote to attach
 */
static void ajouter_vote(Battle *p, Vote *v)
{
    v->suivant = p->votes;
    p->votes = v;
    if (v->carte == p->vue.carte_a)
        ++p->vue.votes_a;
    else
        ++p->vue.votes_b;
}

/**
 * Accepts one immutable vote from a connected non-owner before the server deadline. It
 * persists the vote before updating the tally under the shared write lock
 *
 * @param b battle controller
 * @param connexion voter's connection
 * @param id battle ID
 * @param carte ID of the card receiving the vote
 * @return BATTLES_OK on success, or a detailed vote error
 */
BattlesResultat battles_voter_detail(Battles *b, Connexion connexion, uint64_t id, uint64_t carte)
{
    Battle *p;
    Vote *v;
    char auteur[33], bloc[160];
    BattlesResultat r;
    if (!b)
        return BATTLES_INVALIDES;
    CRYPTO_THREAD_write_lock(b->verrou_chaine);
    if (!comptes_session(b->sessions, connexion, auteur)) {
        r = BATTLES_NON_AUTHENTIFIE;
        goto fin;
    }
    if (!id || !carte) {
        r = BATTLES_INVALIDES;
        goto fin;
    }
    p = chercher(b, id);
    if (!p) {
        r = BATTLES_ABSENTE;
        goto fin;
    }
    if (meme_pseudo(auteur, carte_lire(p->a).proprietaire) ||
        meme_pseudo(auteur, carte_lire(p->b).proprietaire)) {
        r = BATTLES_VOTE_INTERDIT;
        goto fin;
    }
    if (carte != p->vue.carte_a && carte != p->vue.carte_b) {
        r = BATTLES_CARTE_HORS_BATTLE;
        goto fin;
    }
    if (p->vue.type_fin != BATTLE_EN_COURS || maintenant(b) >= p->vue.fin_prevue) {
        r = BATTLES_TERMINEE;
        goto fin;
    }
    if (vote_existe(p, auteur)) {
        r = BATTLES_VOTE_DEJA_ENREGISTRE;
        goto fin;
    }
    v = calloc(1, sizeof *v);
    if (!v) {
        r = BATTLES_MEMOIRE;
        goto fin;
    }
    strcpy(v->auteur, auteur);
    v->carte = carte;
    snprintf(bloc, sizeof bloc, "VOTER_BATTLE|%s|%" PRIu64 "|%" PRIu64, auteur, id, carte);
    if (!enregistrer(b, bloc)) {
        free(v);
        r = BATTLES_STOCKAGE;
        goto fin;
    }
    CRYPTO_THREAD_write_lock(b->verrou_etat);
    ajouter_vote(p, v);
    CRYPTO_THREAD_unlock(b->verrou_etat);
    r = BATTLES_OK;
fin:
    CRYPTO_THREAD_unlock(b->verrou_chaine);
    return r;
}

/**
 * Casts a vote using the legacy refusal groups. Use battles_voter_detail for exact RM-31
 * errors
 *
 * @param b battle controller
 * @param connexion voter's connection
 * @param id battle ID
 * @param carte ID of the card receiving the vote
 * @return BATTLES_OK on success, or a vote error that groups several refusal causes
 */
BattlesResultat battles_voter(Battles *b, Connexion connexion, uint64_t id, uint64_t carte)
{
    BattlesResultat r = battles_voter_detail(b, connexion, id, carte);
    if (r == BATTLES_ABSENTE || r == BATTLES_CARTE_HORS_BATTLE)
        return BATTLES_INVALIDES;
    if (r == BATTLES_VOTE_DEJA_ENREGISTRE)
        return BATTLES_CONFLIT;
    if (r == BATTLES_VOTE_INTERDIT)
        return BATTLES_INTERDIT;
    return r;
}

/**
 * Commits and publishes a fresh battle after a tie, inheriting its predecessor link but no
 * votes. Defer notification until after the chain mutex is released
 *
 * @param b battle controller
 * @param p tied battle to relaunch
 * @param notifs queue for deferred notifications
 * @return BATTLES_OK on success, or a memory or storage error
 */
static BattlesResultat relancer(Battles *b, Battle *p, FileNotifications *notifs)
{
    char bloc[160];
    Battle *suite = nouvelle(b, p->a, p->b, p);
    BattleNotification *n = NULL;
    if (!suite)
        return BATTLES_MEMOIRE;
    if (b->services.informer) {
        n = calloc(1, sizeof *n);
        if (!n) {
            free(suite);
            return BATTLES_MEMOIRE;
        }
        preparer_notification(suite, n->proprietaire);
        n->id_battle = suite->vue.id;
    }
    snprintf(bloc, sizeof bloc, "RELANCER_BATTLE|SERVEUR|%" PRIu64 "|%" PRIu64 "|%" PRId64,
             suite->vue.id, p->vue.id, suite->vue.fin_prevue);
    if (!enregistrer(b, bloc)) {
        free(n);
        free(suite);
        return BATTLES_STOCKAGE;
    }
    CRYPTO_THREAD_write_lock(b->verrou_etat);
    ouvrir(b, suite);
    CRYPTO_THREAD_unlock(b->verrou_etat);
    if (n)
        enfiler_notification(notifs, n);
    return BATTLES_OK;
}

/**
 * Chooses the first applicable RM-16 outcome and commits one result block before applying it.
 * It records any random winner and opens a new battle only after a tie
 *
 * @param b battle controller
 * @param p expired battle
 * @param notifs queue for deferred notifications
 * @return BATTLES_OK on success, or an error from resolving or relaunching the battle
 */
static BattlesResultat terminer(Battles *b, Battle *p, FileNotifications *notifs)
{
    BattleFin fin;
    uint64_t gagnante = 0, perdante = 0;
    unsigned char hasard;
    char bloc[192];
    const char *nom;
    BattleNotification *n = NULL;
    size_t capacite = 0;
    if (!p->vue.votes_a && !p->vue.votes_b) {
        fin = BATTLE_ANNULATION;
        nom = "ANNULATION";
    } else if (p->vue.votes_a != p->vue.votes_b) {
        fin = BATTLE_VICTOIRE;
        nom = "VICTOIRE";
        gagnante = p->vue.votes_a > p->vue.votes_b ? p->vue.carte_a : p->vue.carte_b;
    } else if (egalites(p) >= p->vue.limite_egalites) {
        if (RAND_bytes(&hasard, 1) != 1)
            return BATTLES_CRYPTO;
        fin = BATTLE_TIRAGE_AU_SORT;
        nom = "TIRAGE_AU_SORT";
        gagnante = (hasard & 1) ? p->vue.carte_a : p->vue.carte_b;
    } else {
        fin = BATTLE_EGALITE;
        nom = "EGALITE";
    }
    if (gagnante) {
        perdante = gagnante == p->vue.carte_a ? p->vue.carte_b : p->vue.carte_a;
        snprintf(bloc, sizeof bloc, "RESULTAT_BATTLE|SERVEUR|%" PRIu64 "|%s|%" PRIu64 "|%" PRIu64,
                 p->vue.id, nom, gagnante, perdante);
    } else
        snprintf(bloc, sizeof bloc, "RESULTAT_BATTLE|SERVEUR|%" PRIu64 "|%s||", p->vue.id, nom);
    if (b->services.informer_fin) {
        n = calloc(1, sizeof *n);
        if (!n)
            return BATTLES_MEMOIRE;
        n->est_fin = 1;
        if (perdante) {
            capacite = recommandations_actives(b->recommandations, perdante);
            if (capacite) {
                n->transferts = calloc(capacite, sizeof *n->transferts);
                if (!n->transferts) {
                    free(n);
                    return BATTLES_MEMOIRE;
                }
            }
        }
    }
    if (!enregistrer(b, bloc)) {
        if (n) {
            free(n->transferts);
            free(n);
        }
        return BATTLES_STOCKAGE;
    }
    CRYPTO_THREAD_write_lock(b->verrou_etat);
    if (n) {
        n->nb_transferts = appliquer_resultat(b, p, fin, gagnante, n->transferts, capacite);
        remplir_vue(p, &n->vue);
    } else {
        appliquer_resultat(b, p, fin, gagnante, NULL, 0);
    }
    CRYPTO_THREAD_unlock(b->verrou_etat);
    if (n)
        enfiler_notification(notifs, n);
    return fin == BATTLE_EGALITE ? relancer(b, p, notifs) : BATTLES_OK;
}

/**
 * Rechecks deadlines under the chain mutex and retries pending tie relaunches. Respect the
 * RM-26 database retry interval after a storage failure, and dispatch notifications after
 * releasing all locks
 *
 * @param b battle controller
 * @return BATTLES_OK when processing succeeds, or a battle error
 */
BattlesResultat battles_expirer(Battles *b)
{
    Battle *p;
    BattlesResultat r = BATTLES_OK, courant;
    FileNotifications notifs = {NULL, NULL};
    int64_t date;
    if (!b)
        return BATTLES_INVALIDES;
    CRYPTO_THREAD_write_lock(b->verrou_chaine);
    if (b->services.entretien_periodique)
        b->services.entretien_periodique();
    date = maintenant(b);
    if (b->prochain_essai_bdd && date < b->prochain_essai_bdd) {
        CRYPTO_THREAD_unlock(b->verrou_chaine);
        return BATTLES_STOCKAGE;
    }
    for (p = b->liste; p; p = p->suivante) {
        courant = BATTLES_OK;
        if (p->vue.type_fin == BATTLE_EGALITE && !p->relance)
            courant = relancer(b, p, &notifs);
        else if (p->vue.type_fin == BATTLE_EN_COURS && date >= p->vue.fin_prevue)
            courant = terminer(b, p, &notifs);
        if (courant != BATTLES_OK)
            r = courant;
    }
    if (r == BATTLES_STOCKAGE) {
        b->prochain_essai_bdd = date <= INT64_MAX - (int64_t)b->delai_retry_bdd
                                    ? date + (int64_t)b->delai_retry_bdd
                                    : INT64_MAX;
    } else if (r == BATTLES_OK) {
        b->prochain_essai_bdd = 0;
    }
    CRYPTO_THREAD_unlock(b->verrou_chaine);
    diffuser_notifications(b, &notifs);
    return r;
}

/**
 * Copies a battle view under the state read lock and derives its tie count from the
 * predecessor chain
 *
 * @param b battle controller
 * @param id battle ID
 * @param vue output view
 * @return 1 if the view was copied, 0 otherwise
 */
int battles_lire(Battles *b, uint64_t id, BattleVue *vue)
{
    Battle *p;
    if (!b || !vue)
        return 0;
    CRYPTO_THREAD_read_lock(b->verrou_etat);
    p = chercher(b, id);
    if (p)
        remplir_vue(p, vue);
    CRYPTO_THREAD_unlock(b->verrou_etat);
    return p != NULL;
}

/**
 * Enumerates all battles under the state read lock for GET_CONTEXT
 *
 * @param b battle controller
 * @param sortie optional output array of battle views
 * @param capacite capacity of the output array
 * @return total number of battles
 */
size_t battles_lister(Battles *b, BattleVue *sortie, size_t capacite)
{
    if (!b)
        return 0;
    CRYPTO_THREAD_read_lock(b->verrou_etat);
    size_t n = battles_lister_verrouillees(b, sortie, capacite);
    CRYPTO_THREAD_unlock(b->verrou_etat);
    return n;
}

/** Copies battle views under the caller's state lock. */
size_t battles_lister_verrouillees(Battles *b, BattleVue *sortie, size_t capacite)
{
    const Battle *p;
    size_t n = 0;
    for (p = b->liste; p; p = p->suivante) {
        if (sortie && n < capacite)
            remplir_vue(p, &sortie[n]);
        ++n;
    }
    return n;
}

/**
 * Lists a user's votes under the state read lock and matches the username case-insensitively
 *
 * @param b battle controller
 * @param pseudo voter's username
 * @param sortie optional output array of votes
 * @param capacite capacity of the output array
 * @return total number of votes cast by the user
 */
size_t battles_lister_votes(Battles *b, const char *pseudo, BattleVoteVue *sortie, size_t capacite)
{
    if (!b || !comptes_pseudo_valide(pseudo))
        return 0;
    CRYPTO_THREAD_read_lock(b->verrou_etat);
    size_t n = battles_lister_votes_verrouilles(b, pseudo, sortie, capacite);
    CRYPTO_THREAD_unlock(b->verrou_etat);
    return n;
}

/** Copies only the given user's votes under the caller's state lock. */
size_t battles_lister_votes_verrouilles(Battles *b, const char *pseudo, BattleVoteVue *sortie,
                                        size_t capacite)
{
    const Battle *p;
    size_t n = 0;
    for (p = b->liste; p; p = p->suivante) {
        const Vote *v;
        for (v = p->votes; v; v = v->suivant) {
            if (!meme_pseudo(v->auteur, pseudo))
                continue;
            if (sortie && n < capacite) {
                sortie[n].id_battle = p->vue.id;
                sortie[n].id_carte = v->carte;
            }
            ++n;
        }
    }
    return n;
}

/**
 * Parses an unsigned decimal integer, rejecting empty input, leading zeros, signs, non-digits
 * and overflow
 *
 * @param s NUL-terminated decimal input
 * @param n output integer
 * @return 1 on success, 0 on invalid input or overflow
 */
static int entier(const char *s, uint64_t *n)
{
    uint64_t v = 0;
    if (!*s || (s[0] == '0' && s[1] != '\0'))
        return 0;
    for (; *s; ++s) {
        unsigned c = (unsigned char)*s - '0';
        if (c > 9 || v > (UINT64_MAX - c) / 10)
            return 0;
        v = v * 10 + c;
    }
    *n = v;
    return 1;
}

/**
 * Validates and projects one parsed battle block in chronological order under the shared write
 * lock. Restore recorded outcomes without persistence, notifications or fresh randomness
 *
 * @param b battle controller
 * @param c parsed block fields
 * @param n number of fields
 * @param a first card for a battle opening
 * @param d second card for a battle opening
 * @return BATTLES_OK on success, or an invalid input or memory error
 */
static BattlesResultat rejouer(Battles *b, char **c, size_t n, Carte *a, Carte *d)
{
    uint64_t id, x = 0, y = 0, date = 0, limite = 0;
    Battle *p, *suite;
    if (n < 4 || !entier(c[2], &id) || !id)
        return BATTLES_INVALIDES;
    p = chercher(b, id);
    if (!strcmp(c[0], "LANCER_BATTLE")) {
        if (n != 7 || p || !b->prochain_id || id < b->prochain_id || !comptes_pseudo_valide(c[1]) ||
            !entier(c[3], &x) || !entier(c[4], &y) || !entier(c[5], &date) || !date ||
            date > INT64_MAX || !entier(c[6], &limite) || limite > UINT_MAX ||
            valider_lancement(c[1], a, d) != BATTLES_OK ||
            carte_lire(a).id != x || carte_lire(d).id != y)
            return BATTLES_INVALIDES;
        suite = calloc(1, sizeof *suite);
        if (!suite)
            return BATTLES_MEMOIRE;
        suite->a = a;
        suite->b = d;
        strcpy(suite->createur, c[1]);
        suite->vue.id = id;
        suite->vue.carte_a = x;
        suite->vue.carte_b = y;
        suite->vue.fin_prevue = (int64_t)date;
        suite->vue.limite_egalites = (unsigned)limite;
        ouvrir(b, suite);
        return BATTLES_OK;
    }
    if (!strcmp(c[0], "RELANCER_BATTLE")) {
        if (n != 5 || strcmp(c[1], "SERVEUR") || p || !b->prochain_id || id < b->prochain_id ||
            !entier(c[3], &x) || !entier(c[4], &date) || !date || date > INT64_MAX)
            return BATTLES_INVALIDES;
        p = chercher(b, x);
        if (!p || p->vue.type_fin != BATTLE_EGALITE || p->relance)
            return BATTLES_INVALIDES;
        suite = calloc(1, sizeof *suite);
        if (!suite)
            return BATTLES_MEMOIRE;
        suite->a = p->a;
        suite->b = p->b;
        suite->precedente = p;
        strcpy(suite->createur, p->createur);
        suite->vue.id = id;
        suite->vue.id_battle_precedente = x;
        suite->vue.carte_a = p->vue.carte_a;
        suite->vue.carte_b = p->vue.carte_b;
        suite->vue.fin_prevue = (int64_t)date;
        suite->vue.limite_egalites = p->vue.limite_egalites;
        ouvrir(b, suite);
        return BATTLES_OK;
    }
    if (!p || p->vue.type_fin != BATTLE_EN_COURS)
        return BATTLES_INVALIDES;
    if (!strcmp(c[0], "VOTER_BATTLE")) {
        Vote *v;
        if (n != 4 || !comptes_pseudo_valide(c[1]) || !entier(c[3], &x) ||
            (x != p->vue.carte_a && x != p->vue.carte_b) || vote_existe(p, c[1]) ||
            meme_pseudo(c[1], carte_lire(p->a).proprietaire) ||
            meme_pseudo(c[1], carte_lire(p->b).proprietaire))
            return BATTLES_INVALIDES;
        v = calloc(1, sizeof *v);
        if (!v)
            return BATTLES_MEMOIRE;
        comptes_cle_pseudo(c[1], v->auteur);
        v->carte = x;
        ajouter_vote(p, v);
        return BATTLES_OK;
    }
    if (!strcmp(c[0], "RESULTAT_BATTLE")) {
        BattleFin fin;
        if (n != 6 || strcmp(c[1], "SERVEUR"))
            return BATTLES_INVALIDES;
        if (!strcmp(c[3], "ANNULATION"))
            fin = BATTLE_ANNULATION;
        else if (!strcmp(c[3], "EGALITE"))
            fin = BATTLE_EGALITE;
        else if (!strcmp(c[3], "VICTOIRE"))
            fin = BATTLE_VICTOIRE;
        else if (!strcmp(c[3], "TIRAGE_AU_SORT"))
            fin = BATTLE_TIRAGE_AU_SORT;
        else
            return BATTLES_INVALIDES;
        if (fin == BATTLE_ANNULATION || fin == BATTLE_EGALITE) {
            if (*c[4] || *c[5])
                return BATTLES_INVALIDES;
        } else if (!entier(c[4], &x) || !entier(c[5], &y) || x == y ||
                   !((x == p->vue.carte_a && y == p->vue.carte_b) ||
                     (x == p->vue.carte_b && y == p->vue.carte_a)))
            return BATTLES_INVALIDES;
        if (!p->vue.votes_a && !p->vue.votes_b) {
            if (fin != BATTLE_ANNULATION)
                return BATTLES_INVALIDES;
        } else if (p->vue.votes_a != p->vue.votes_b) {
            uint64_t gagnante = p->vue.votes_a > p->vue.votes_b ? p->vue.carte_a : p->vue.carte_b;
            if (fin != BATTLE_VICTOIRE || x != gagnante)
                return BATTLES_INVALIDES;
        } else if (fin !=
                   (egalites(p) >= p->vue.limite_egalites ? BATTLE_TIRAGE_AU_SORT : BATTLE_EGALITE))
            return BATTLES_INVALIDES;
        appliquer_resultat(b, p, fin, x, NULL, 0);
        return BATTLES_OK;
    }
    return BATTLES_INVALIDES;
}

/**
 * Splits a recorded battle action while preserving empty fields, then replays it under the
 * shared write lock. Use only after blockchain verification and before serving clients
 *
 * @param b battle controller
 * @param bloc verified block payload
 * @param a first card for a battle opening
 * @param d second card for a battle opening
 * @return BATTLES_OK on success, or a replay error
 */
BattlesResultat battles_rejouer(Battles *b, const char *bloc, Carte *a, Carte *d)
{
    char copie[256], *c[8], *p;
    size_t n = 1;
    BattlesResultat r;
    if (!b || !bloc || strlen(bloc) >= sizeof copie)
        return BATTLES_INVALIDES;
    strcpy(copie, bloc);
    c[0] = copie;
    for (p = copie; *p; ++p)
        if (*p == '|') {
            if (n == 8)
                return BATTLES_INVALIDES;
            *p = 0;
            c[n++] = p + 1;
        }
    CRYPTO_THREAD_write_lock(b->verrou_chaine);
    CRYPTO_THREAD_write_lock(b->verrou_etat);
    r = rejouer(b, c, n, a, d);
    CRYPTO_THREAD_unlock(b->verrou_etat);
    CRYPTO_THREAD_unlock(b->verrou_chaine);
    return r;
}

/**
 * Processes expired battles and periodic maintenance until shutdown is requested
 *
 * @param contexte battle controller passed to the worker
 * @return 0 when the worker stops
 */
#ifdef _WIN32
static DWORD WINAPI temporiser(LPVOID contexte)
#else
static void *temporiser(void *contexte)
#endif
{
    Battles *b = contexte;
    for (;;) {
        int arret;
        CRYPTO_THREAD_read_lock(b->verrou_etat);
        arret = b->arret;
        CRYPTO_THREAD_unlock(b->verrou_etat);
        if (arret)
            break;
        battles_expirer(b);
#ifdef _WIN32
        Sleep(1000);
#else
        struct timespec pause = {1, 0};
        nanosleep(&pause, NULL);
#endif
    }
    return 0;
}

/**
 * Closes overdue restored battles before starting the timer worker. Call only after successful
 * blockchain verification and complete replay. If the first pass returns BATTLES_STOCKAGE, the
 * worker still starts and retries under RM-26
 *
 * @param b battle controller
 * @return 1 if the worker starts, 0 otherwise
 */
int battles_demarrer_timer(Battles *b)
{
    BattlesResultat r;
    if (!b || b->timer_actif)
        return 0;
    r = battles_expirer(b);
    if (r != BATTLES_OK && r != BATTLES_STOCKAGE)
        return 0;
    b->arret = 0;
#ifdef _WIN32
    b->thread = CreateThread(NULL, 0, temporiser, b, 0, NULL);
    if (!b->thread)
        return 0;
#else
    if (pthread_create(&b->thread, NULL, temporiser, b))
        return 0;
#endif
    b->timer_actif = 1;
    return 1;
}

/**
 * Requests timer shutdown under the state lock and joins the worker before releasing its
 * resources
 *
 * @param b battle controller
 */
void battles_arreter_timer(Battles *b)
{
    if (!b || !b->timer_actif)
        return;
    CRYPTO_THREAD_write_lock(b->verrou_etat);
    b->arret = 1;
    CRYPTO_THREAD_unlock(b->verrou_etat);
#ifdef _WIN32
    WaitForSingleObject(b->thread, INFINITE);
    CloseHandle(b->thread);
#else
    pthread_join(b->thread, NULL);
#endif
    b->timer_actif = 0;
}

/**
 * Stops the timer, releases reservations and frees battles and votes. Borrowed cards,
 * sessions, recommendations and the lock must remain alive until destruction completes
 *
 * @param b battle controller to destroy
 */
void battles_detruire(Battles *b)
{
    Battle *p;
    if (!b)
        return;
    battles_arreter_timer(b);
    while ((p = b->liste) != NULL) {
        Vote *v;
        b->liste = p->suivante;
        carte_reserver_battle(p->a, 0);
        carte_reserver_battle(p->b, 0);
        while ((v = p->votes) != NULL) {
            p->votes = v->suivant;
            free(v);
        }
        free(p);
    }
    free(b);
}
