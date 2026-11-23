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
    CRYPTO_RWLOCK *verrou;
    Recommandations *recommandations;
    BattlesServices services;
    Battle *liste;
    uint64_t prochain_id;
    unsigned duree, limite;
    int arret, timer_actif;
#ifdef _WIN32
    HANDLE thread;
#else
    pthread_t thread;
#endif
};

static int64_t maintenant(Battles *b)
{
    return b->services.maintenant ? b->services.maintenant(b->services.contexte) : (int64_t)time(NULL);
}
static Battle *chercher(Battles *b, uint64_t id)
{
    Battle *p;
    for (p = b->liste; p; p = p->suivante) if (p->vue.id == id) return p;
    return NULL;
}
static int meme_pseudo(const char *a, const char *b)
{
    char x[33], y[33];
    comptes_cle_pseudo(a, x); comptes_cle_pseudo(b, y);
    return !strcmp(x, y);
}
/* Convention du cahier : espaces reduits, casse ASCII ignoree,
 * accents significatifs. Les noms viennent des cartes UTF-8 validees. */
static void normaliser(const char *p, char sortie[241])
{
    size_t n = 0;
    int espace = 0;
    for (; *p; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c == ' ') { if (n) espace = 1; continue; }
        if (espace) sortie[n++] = ' ';
        espace = 0;
        sortie[n++] = c >= 'A' && c <= 'Z' ? (char)(c + 'a' - 'A') : (char)c;
    }
    sortie[n] = 0;
}
static int compatibles(Carte *a, Carte *b)
{
    CarteVue x = carte_lire(a), y = carte_lire(b);
    char pays_a[241], pays_b[241];
    if (!a || !b || x.id == y.id || x.statut != ACTIVE || y.statut != ACTIVE ||
        carte_en_battle(a) || carte_en_battle(b) || meme_pseudo(x.proprietaire, y.proprietaire)) return 0;
    normaliser(x.champs.pays, pays_a); normaliser(y.champs.pays, pays_b);
    return !strcmp(pays_a, pays_b);
}
static size_t egalites(const Battle *p)
{
    size_t n = 0;
    for (p = p->precedente; p; p = p->precedente)
        if (p->vue.type_fin == BATTLE_EGALITE) ++n;
    return n;
}
static int enregistrer(Battles *b, const char *bloc)
{
    return b->services.enregistrer &&
        b->services.enregistrer(b->services.contexte, bloc, strlen(bloc)) == 1;
}
static void ouvrir(Battles *b, Battle *p)
{
    p->suivante = b->liste; b->liste = p;
    if (p->precedente) p->precedente->relance = p;
    carte_reserver_battle(p->a, 1); carte_reserver_battle(p->b, 1);
    b->prochain_id = p->vue.id == UINT64_MAX ? 0 : p->vue.id + 1;
}
static void appliquer_resultat(Battles *b, Battle *p, BattleFin fin, uint64_t gagnante)
{
    p->vue.type_fin = fin; p->vue.gagnante = gagnante;
    /* Une egalite reserve les cartes jusqu'a l'ecriture de sa relance. */
    if (fin != BATTLE_EGALITE) {
        carte_reserver_battle(p->a, 0); carte_reserver_battle(p->b, 0);
    }
    if (gagnante) {
        Carte *perdante = gagnante == p->vue.carte_a ? p->b : p->a;
        recommandations_transferer_verrouillees(b->recommandations,
            carte_lire(perdante).id, gagnante);
        carte_appliquer_statut(perdante, ARCHIVEE);
    }
}
Battles *battles_creer(Comptes *s, CRYPTO_RWLOCK *v, Recommandations *r, BattlesServices services)
{
    Battles *b;
    if (!s || !v || !r) return NULL;
    b = calloc(1, sizeof *b);
    if (b) {
        b->sessions = s; b->verrou = v; b->recommandations = r; b->services = services;
        b->prochain_id = 1; b->duree = BATTLES_DUREE; b->limite = BATTLES_LIMITE_EGALITES;
    }
    return b;
}
int battles_parametrer(Battles *b, unsigned duree, unsigned limite)
{
    if (!b || !duree) return 0;
    CRYPTO_THREAD_write_lock(b->verrou);
    b->duree = duree; b->limite = limite;
    CRYPTO_THREAD_unlock(b->verrou);
    return 1;
}
static Battle *nouvelle(Battles *b, Carte *a, Carte *c, Battle *precedente)
{
    int64_t date = maintenant(b);
    Battle *p;
    if (!b->prochain_id || date < 0 || date > INT64_MAX - b->duree) return NULL;
    p = calloc(1, sizeof *p);
    if (!p) return NULL;
    p->a = a; p->b = c; p->precedente = precedente;
    p->vue.id = b->prochain_id; p->vue.carte_a = carte_lire(a).id; p->vue.carte_b = carte_lire(c).id;
    p->vue.fin_prevue = date + b->duree;
    p->vue.limite_egalites = precedente ? precedente->vue.limite_egalites : b->limite;
    p->vue.id_battle_precedente = precedente ? precedente->vue.id : 0;
    if (precedente) strcpy(p->createur, precedente->createur);
    return p;
}
static void informer(Battles *b, Battle *p)
{
    if (b->services.informer) {
        const char *autre = meme_pseudo(p->createur, carte_lire(p->a).proprietaire) ?
            carte_lire(p->b).proprietaire : carte_lire(p->a).proprietaire;
        b->services.informer(b->services.contexte, autre, p->vue.id);
    }
}
BattlesResultat battles_lancer(Battles *b, Connexion connexion, Carte *a, Carte *c, uint64_t *id)
{
    char auteur[33], bloc[256];
    Battle *p;
    BattlesResultat r;
    if (!b || !id) return BATTLES_INVALIDES;
    *id = 0;
    CRYPTO_THREAD_write_lock(b->verrou);
    if (!comptes_session(b->sessions, connexion, auteur)) { r = BATTLES_NON_AUTHENTIFIE; goto fin; }
    if (!compatibles(a, c)) { r = BATTLES_CONFLIT; goto fin; }
    if (!meme_pseudo(auteur, carte_lire(a).proprietaire) &&
        !meme_pseudo(auteur, carte_lire(c).proprietaire)) { r = BATTLES_INTERDIT; goto fin; }
    p = nouvelle(b, a, c, NULL);
    if (!p) { r = BATTLES_MEMOIRE; goto fin; }
    strcpy(p->createur, auteur);
    snprintf(bloc, sizeof bloc, "LANCER_BATTLE|%s|%" PRIu64 "|%" PRIu64 "|%" PRIu64 "|%" PRId64 "|%u",
        auteur, p->vue.id, p->vue.carte_a, p->vue.carte_b, p->vue.fin_prevue, p->vue.limite_egalites);
    if (!enregistrer(b, bloc)) { free(p); r = BATTLES_STOCKAGE; goto fin; }
    ouvrir(b, p); *id = p->vue.id; informer(b, p); r = BATTLES_OK;
fin:
    CRYPTO_THREAD_unlock(b->verrou);
    return r;
}
static int vote_existe(Battle *p, const char *auteur)
{
    Vote *v;
    for (v = p->votes; v; v = v->suivant) if (meme_pseudo(v->auteur, auteur)) return 1;
    return 0;
}
static void ajouter_vote(Battle *p, Vote *v)
{
    v->suivant = p->votes; p->votes = v;
    if (v->carte == p->vue.carte_a) ++p->vue.votes_a; else ++p->vue.votes_b;
}
BattlesResultat battles_voter(Battles *b, Connexion connexion, uint64_t id, uint64_t carte)
{
    Battle *p;
    Vote *v;
    char auteur[33], bloc[160];
    BattlesResultat r;
    if (!b) return BATTLES_INVALIDES;
    CRYPTO_THREAD_write_lock(b->verrou);
    if (!comptes_session(b->sessions, connexion, auteur)) { r = BATTLES_NON_AUTHENTIFIE; goto fin; }
    p = chercher(b, id);
    if (!p) { r = BATTLES_INVALIDES; goto fin; }
    if (p->vue.type_fin != BATTLE_EN_COURS || maintenant(b) >= p->vue.fin_prevue) {
        r = BATTLES_TERMINEE; goto fin;
    }
    if (carte != p->vue.carte_a && carte != p->vue.carte_b) { r = BATTLES_INVALIDES; goto fin; }
    if (meme_pseudo(auteur, carte_lire(p->a).proprietaire) ||
        meme_pseudo(auteur, carte_lire(p->b).proprietaire)) { r = BATTLES_INTERDIT; goto fin; }
    if (vote_existe(p, auteur)) { r = BATTLES_CONFLIT; goto fin; }
    v = calloc(1, sizeof *v);
    if (!v) { r = BATTLES_MEMOIRE; goto fin; }
    strcpy(v->auteur, auteur); v->carte = carte;
    snprintf(bloc, sizeof bloc, "VOTER_BATTLE|%s|%" PRIu64 "|%" PRIu64, auteur, id, carte);
    if (!enregistrer(b, bloc)) { free(v); r = BATTLES_STOCKAGE; goto fin; }
    ajouter_vote(p, v); r = BATTLES_OK;
fin:
    CRYPTO_THREAD_unlock(b->verrou);
    return r;
}
static BattlesResultat relancer(Battles *b, Battle *p)
{
    char bloc[160];
    Battle *suite = nouvelle(b, p->a, p->b, p);
    if (!suite) return BATTLES_MEMOIRE;
    snprintf(bloc, sizeof bloc, "RELANCER_BATTLE|SERVEUR|%" PRIu64 "|%" PRIu64 "|%" PRId64,
        suite->vue.id, p->vue.id, suite->vue.fin_prevue);
    if (!enregistrer(b, bloc)) { free(suite); return BATTLES_STOCKAGE; }
    ouvrir(b, suite); informer(b, suite);
    return BATTLES_OK;
}
static BattlesResultat terminer(Battles *b, Battle *p)
{
    BattleFin fin;
    uint64_t gagnante = 0, perdante = 0;
    unsigned char hasard;
    char bloc[192];
    const char *nom;
    if (!p->vue.votes_a && !p->vue.votes_b) { fin = BATTLE_ANNULATION; nom = "ANNULATION"; }
    else if (p->vue.votes_a != p->vue.votes_b) {
        fin = BATTLE_VICTOIRE; nom = "VICTOIRE";
        gagnante = p->vue.votes_a > p->vue.votes_b ? p->vue.carte_a : p->vue.carte_b;
    } else if (egalites(p) >= p->vue.limite_egalites) {
        if (RAND_bytes(&hasard, 1) != 1) return BATTLES_CRYPTO;
        fin = BATTLE_TIRAGE_AU_SORT; nom = "TIRAGE_AU_SORT";
        gagnante = (hasard & 1) ? p->vue.carte_a : p->vue.carte_b;
    } else { fin = BATTLE_EGALITE; nom = "EGALITE"; }
    if (gagnante) {
        perdante = gagnante == p->vue.carte_a ? p->vue.carte_b : p->vue.carte_a;
        snprintf(bloc, sizeof bloc, "RESULTAT_BATTLE|SERVEUR|%" PRIu64 "|%s|%" PRIu64 "|%" PRIu64,
            p->vue.id, nom, gagnante, perdante);
    } else snprintf(bloc, sizeof bloc, "RESULTAT_BATTLE|SERVEUR|%" PRIu64 "|%s||", p->vue.id, nom);
    if (!enregistrer(b, bloc)) return BATTLES_STOCKAGE;
    appliquer_resultat(b, p, fin, gagnante);
    return fin == BATTLE_EGALITE ? relancer(b, p) : BATTLES_OK;
}
BattlesResultat battles_expirer(Battles *b)
{
    Battle *p;
    BattlesResultat r = BATTLES_OK, courant;
    if (!b) return BATTLES_INVALIDES;
    CRYPTO_THREAD_write_lock(b->verrou);
    /* Parcours de la liste initiale : une relance ajoutee en tete ne sera pas
     * close pendant ce tick, meme apres un long arret du serveur. */
    for (p = b->liste; p; p = p->suivante) {
        courant = BATTLES_OK;
        if (p->vue.type_fin == BATTLE_EGALITE && !p->relance) courant = relancer(b, p);
        else if (p->vue.type_fin == BATTLE_EN_COURS && maintenant(b) >= p->vue.fin_prevue)
            courant = terminer(b, p);
        if (courant != BATTLES_OK) r = courant;
    }
    CRYPTO_THREAD_unlock(b->verrou);
    return r;
}
int battles_lire(Battles *b, uint64_t id, BattleVue *vue)
{
    Battle *p;
    if (!b || !vue) return 0;
    CRYPTO_THREAD_read_lock(b->verrou);
    p = chercher(b, id);
    if (p) { *vue = p->vue; vue->egalites = egalites(p); }
    CRYPTO_THREAD_unlock(b->verrou);
    return p != NULL;
}

/* Parsing strict : pas de champ en trop, de signe, ni de debordement. */
static int entier(const char *s, uint64_t *n)
{
    uint64_t v = 0;
    if (!*s) return 0;
    for (; *s; ++s) {
        unsigned c = (unsigned char)*s - '0';
        if (c > 9 || v > (UINT64_MAX - c) / 10) return 0;
        v = v * 10 + c;
    }
    *n = v; return 1;
}
static BattlesResultat rejouer(Battles *b, char **c, size_t n, Carte *a, Carte *d)
{
    uint64_t id, x = 0, y = 0, date = 0, limite = 0;
    Battle *p, *suite;
    if (n < 4 || !entier(c[2], &id) || !id) return BATTLES_INVALIDES;
    p = chercher(b, id);
    if (!strcmp(c[0], "LANCER_BATTLE")) {
        if (n != 7 || p || !b->prochain_id || id < b->prochain_id || !comptes_pseudo_valide(c[1]) ||
            !entier(c[3], &x) || !entier(c[4], &y) || !entier(c[5], &date) || !date || date > INT64_MAX ||
            !entier(c[6], &limite) || limite > UINT_MAX ||
            !compatibles(a, d) || carte_lire(a).id != x || carte_lire(d).id != y ||
            (!meme_pseudo(c[1], carte_lire(a).proprietaire) &&
             !meme_pseudo(c[1], carte_lire(d).proprietaire))) return BATTLES_INVALIDES;
        suite = calloc(1, sizeof *suite);
        if (!suite) return BATTLES_MEMOIRE;
        suite->a = a; suite->b = d; strcpy(suite->createur, c[1]);
        suite->vue.id = id; suite->vue.carte_a = x; suite->vue.carte_b = y;
        suite->vue.fin_prevue = (int64_t)date; suite->vue.limite_egalites = (unsigned)limite;
        ouvrir(b, suite); return BATTLES_OK;
    }
    if (!strcmp(c[0], "RELANCER_BATTLE")) {
        if (n != 5 || strcmp(c[1], "SERVEUR") || p || !b->prochain_id || id < b->prochain_id ||
            !entier(c[3], &x) || !entier(c[4], &date) || !date || date > INT64_MAX) return BATTLES_INVALIDES;
        p = chercher(b, x);
        if (!p || p->vue.type_fin != BATTLE_EGALITE || p->relance) return BATTLES_INVALIDES;
        suite = calloc(1, sizeof *suite);
        if (!suite) return BATTLES_MEMOIRE;
        suite->a = p->a; suite->b = p->b; suite->precedente = p; strcpy(suite->createur, p->createur);
        suite->vue.id = id; suite->vue.id_battle_precedente = x;
        suite->vue.carte_a = p->vue.carte_a; suite->vue.carte_b = p->vue.carte_b;
        suite->vue.fin_prevue = (int64_t)date; suite->vue.limite_egalites = p->vue.limite_egalites;
        ouvrir(b, suite); return BATTLES_OK;
    }
    if (!p || p->vue.type_fin != BATTLE_EN_COURS) return BATTLES_INVALIDES;
    if (!strcmp(c[0], "VOTER_BATTLE")) {
        Vote *v;
        if (n != 4 || !comptes_pseudo_valide(c[1]) || !entier(c[3], &x) ||
            (x != p->vue.carte_a && x != p->vue.carte_b) || vote_existe(p, c[1]) ||
            meme_pseudo(c[1], carte_lire(p->a).proprietaire) ||
            meme_pseudo(c[1], carte_lire(p->b).proprietaire)) return BATTLES_INVALIDES;
        v = calloc(1, sizeof *v);
        if (!v) return BATTLES_MEMOIRE;
        comptes_cle_pseudo(c[1], v->auteur); v->carte = x; ajouter_vote(p, v); return BATTLES_OK;
    }
    if (!strcmp(c[0], "RESULTAT_BATTLE")) {
        BattleFin fin;
        if (n != 6 || strcmp(c[1], "SERVEUR")) return BATTLES_INVALIDES;
        if (!strcmp(c[3], "ANNULATION")) fin = BATTLE_ANNULATION;
        else if (!strcmp(c[3], "EGALITE")) fin = BATTLE_EGALITE;
        else if (!strcmp(c[3], "VICTOIRE")) fin = BATTLE_VICTOIRE;
        else if (!strcmp(c[3], "TIRAGE_AU_SORT")) fin = BATTLE_TIRAGE_AU_SORT;
        else return BATTLES_INVALIDES;
        if (fin == BATTLE_ANNULATION || fin == BATTLE_EGALITE) {
            if (*c[4] || *c[5]) return BATTLES_INVALIDES;
        } else if (!entier(c[4], &x) || !entier(c[5], &y) || x == y ||
            !((x == p->vue.carte_a && y == p->vue.carte_b) ||
              (x == p->vue.carte_b && y == p->vue.carte_a))) return BATTLES_INVALIDES;
        if (!p->vue.votes_a && !p->vue.votes_b) {
            if (fin != BATTLE_ANNULATION) return BATTLES_INVALIDES;
        } else if (p->vue.votes_a != p->vue.votes_b) {
            uint64_t gagnante = p->vue.votes_a > p->vue.votes_b ? p->vue.carte_a : p->vue.carte_b;
            if (fin != BATTLE_VICTOIRE || x != gagnante) return BATTLES_INVALIDES;
        } else if (fin != (egalites(p) >= p->vue.limite_egalites ? BATTLE_TIRAGE_AU_SORT : BATTLE_EGALITE))
            return BATTLES_INVALIDES;
        appliquer_resultat(b, p, fin, x); return BATTLES_OK;
    }
    return BATTLES_INVALIDES;
}
BattlesResultat battles_rejouer(Battles *b, const char *bloc, Carte *a, Carte *d)
{
    char copie[256], *c[8], *p;
    size_t n = 1;
    BattlesResultat r;
    if (!b || !bloc || strlen(bloc) >= sizeof copie) return BATTLES_INVALIDES;
    strcpy(copie, bloc); c[0] = copie;
    for (p = copie; *p; ++p) if (*p == '|') {
        if (n == 8) return BATTLES_INVALIDES;
        *p = 0; c[n++] = p + 1;
    }
    CRYPTO_THREAD_write_lock(b->verrou);
    r = rejouer(b, c, n, a, d);
    CRYPTO_THREAD_unlock(b->verrou);
    return r;
}

#ifdef _WIN32
static DWORD WINAPI temporiser(LPVOID contexte)
#else
static void *temporiser(void *contexte)
#endif
{
    Battles *b = contexte;
    for (;;) {
        int arret;
        CRYPTO_THREAD_read_lock(b->verrou); arret = b->arret; CRYPTO_THREAD_unlock(b->verrou);
        if (arret) break;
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
int battles_demarrer_timer(Battles *b)
{
    if (!b || b->timer_actif) return 0;
    if (battles_expirer(b) != BATTLES_OK) return 0;
    b->arret = 0;
#ifdef _WIN32
    b->thread = CreateThread(NULL, 0, temporiser, b, 0, NULL);
    if (!b->thread) return 0;
#else
    if (pthread_create(&b->thread, NULL, temporiser, b)) return 0;
#endif
    b->timer_actif = 1; return 1;
}
void battles_arreter_timer(Battles *b)
{
    if (!b || !b->timer_actif) return;
    CRYPTO_THREAD_write_lock(b->verrou); b->arret = 1; CRYPTO_THREAD_unlock(b->verrou);
#ifdef _WIN32
    WaitForSingleObject(b->thread, INFINITE); CloseHandle(b->thread);
#else
    pthread_join(b->thread, NULL);
#endif
    b->timer_actif = 0;
}
void battles_detruire(Battles *b)
{
    Battle *p;
    if (!b) return;
    battles_arreter_timer(b);
    while ((p = b->liste) != NULL) {
        Vote *v;
        b->liste = p->suivante;
        carte_reserver_battle(p->a, 0); carte_reserver_battle(p->b, 0);
        while ((v = p->votes) != NULL) { p->votes = v->suivant; free(v); }
        free(p);
    }
    free(b);
}
