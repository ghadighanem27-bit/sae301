/*
 * Connection and session table of the TCP server (RM-08, RM-27).
 * It owns the limit of simultaneous connections, the authentication delay and
 * the single active connection per username. It performs no socket call
 * itself: closing a socket is delegated to the transport callback.
 */
#include "reseau.h"
#include <openssl/crypto.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int utilise;
    int ferme;
    int authentifie;
    uintptr_t socket;
    Connexion id;
    uint64_t debut;
    char pseudo[33];
    char cle[33];
} Session;

struct Comptes {
    pthread_mutex_t verrou;
    ComptesStockage stockage;
    ComptesFermer fermer;
    void *transport;
    Connexion dernier;
    Session sessions[COMPTES_MAX_CONNEXIONS];
};

/*
 * Return the used session that carries the given connection token, or NULL.
 * The caller must hold the session lock.
 */
static Session *trouver_session(Comptes *c, Connexion id)
{
    size_t i;
    for (i = 0; i < COMPTES_MAX_CONNEXIONS; ++i)
        if (c->sessions[i].utilise && c->sessions[i].id == id)
            return &c->sessions[i];
    return NULL;
}

/*
 * Ask the transport to close a session socket once, optionally after sending an
 * error frame. The slot stays used until comptes_deconnecter releases it.
 * The caller must hold the session lock.
 */
static void fermer_session(Comptes *c, Session *s, const char *erreur)
{
    if (s->ferme)
        return;
    s->ferme = 1;
    if (c->fermer)
        c->fermer(c->transport, s->socket, erreur);
}

/*
 * Create an empty session table. The storage adapter is only used by
 * comptes_authentifier; the transport callback closes sockets. Return NULL on
 * allocation or lock initialization failure.
 */
Comptes *comptes_creer(ComptesStockage stockage, ComptesFermer fermer, void *transport)
{
    Comptes *c = calloc(1, sizeof *c);
    if (!c)
        return NULL;
    if (pthread_mutex_init(&c->verrou, NULL) != 0) {
        free(c);
        return NULL;
    }
    c->stockage = stockage;
    c->fermer = fermer;
    c->transport = transport;
    return c;
}

/*
 * Close every remaining connection through the transport and release the
 * table. Call it only after all worker threads have stopped.
 */
void comptes_detruire(Comptes *c)
{
    size_t i;
    if (!c)
        return;
    pthread_mutex_lock(&c->verrou);
    for (i = 0; i < COMPTES_MAX_CONNEXIONS; ++i)
        if (c->sessions[i].utilise)
            fermer_session(c, &c->sessions[i], NULL);
    pthread_mutex_unlock(&c->verrou);
    pthread_mutex_destroy(&c->verrou);
    OPENSSL_cleanse(c, sizeof *c);
    free(c);
}

/*
 * Register an accepted socket in a free slot and return a never reused token.
 * When all slots are taken, close the socket after "ERROR|503|Serveur complet".
 */
ComptesResultat comptes_accepter(Comptes *c, uintptr_t socket, uint64_t maintenant, Connexion *id)
{
    size_t i;
    if (!c || !id)
        return COMPTES_CONNEXION_INCONNUE;
    pthread_mutex_lock(&c->verrou);
    for (i = 0; i < COMPTES_MAX_CONNEXIONS && c->sessions[i].utilise; ++i)
        ;
    if (i == COMPTES_MAX_CONNEXIONS) {
        if (c->fermer)
            c->fermer(c->transport, socket, COMPTES_ERREUR_COMPLET);
        pthread_mutex_unlock(&c->verrou);
        return COMPTES_COMPLET;
    }
    memset(&c->sessions[i], 0, sizeof c->sessions[i]);
    c->sessions[i].utilise = 1;
    c->sessions[i].socket = socket;
    c->sessions[i].debut = maintenant;
    c->sessions[i].id = ++c->dernier;
    *id = c->sessions[i].id;
    pthread_mutex_unlock(&c->verrou);
    return COMPTES_OK;
}

/*
 * Close, after "ERROR|408|Délai dépassé", every socket that has not
 * authenticated within COMPTES_DELAI_AUTHENTIFICATION seconds.
 */
void comptes_expirer(Comptes *c, uint64_t maintenant)
{
    size_t i;
    if (!c)
        return;
    pthread_mutex_lock(&c->verrou);
    for (i = 0; i < COMPTES_MAX_CONNEXIONS; ++i) {
        Session *s = &c->sessions[i];
        if (s->utilise && !s->authentifie && maintenant - s->debut >= COMPTES_DELAI_AUTHENTIFICATION)
            fermer_session(c, s, COMPTES_ERREUR_EXPIRE);
    }
    pthread_mutex_unlock(&c->verrou);
}

/*
 * Return 1 if another open session is already authenticated with this key.
 * The caller must hold the session lock.
 */
static int pseudo_connecte(const Comptes *c, const char *cle)
{
    size_t i;
    for (i = 0; i < COMPTES_MAX_CONNEXIONS; ++i)
        if (c->sessions[i].utilise && c->sessions[i].authentifie && strcmp(c->sessions[i].cle, cle) == 0)
            return 1;
    return 0;
}

/*
 * Check credentials against the storage adapter, then mark the session as
 * authenticated. The stored account casing becomes the session identity.
 * The caller must hold the session lock.
 */
static ComptesResultat verifier_identifiants(Comptes *c, Session *s, const char *pseudo,
                                             const char *mot_de_passe)
{
    Compte compte = {0};
    char cle[33];
    int r;
    ComptesResultat resultat = COMPTES_OK;
    if (!comptes_pseudo_valide(pseudo) || !comptes_mot_de_passe_valide(mot_de_passe))
        return COMPTES_IDENTIFIANTS;
    comptes_cle_pseudo(pseudo, cle);
    if (pseudo_connecte(c, cle))
        return COMPTES_DEJA_CONNECTE;
    if (!c->stockage.trouver)
        return COMPTES_STOCKAGE;
    r = c->stockage.trouver(c->stockage.contexte, cle, &compte);
    if (r < 0)
        resultat = COMPTES_STOCKAGE;
    else if (r == 0 || !comptes_verifier(&compte, mot_de_passe))
        resultat = COMPTES_IDENTIFIANTS;
    else {
        s->authentifie = 1;
        strcpy(s->cle, cle);
        strcpy(s->pseudo, compte.pseudo[0] ? compte.pseudo : pseudo);
    }
    OPENSSL_cleanse(&compte, sizeof compte);
    return resultat;
}

/*
 * Authenticate an open connection (LOGIN). Refuse unknown or closing
 * connections, expired delays, a second login on the same socket and a
 * username already connected elsewhere (RM-08).
 */
ComptesResultat comptes_authentifier(Comptes *c, Connexion id, const char *pseudo,
                                     const char *mot_de_passe, uint64_t maintenant)
{
    Session *s;
    ComptesResultat resultat;
    if (!c)
        return COMPTES_CONNEXION_INCONNUE;
    pthread_mutex_lock(&c->verrou);
    s = trouver_session(c, id);
    if (!s || s->ferme)
        resultat = COMPTES_CONNEXION_INCONNUE;
    else if (s->authentifie)
        resultat = COMPTES_DEJA_CONNECTE;
    else if (maintenant - s->debut >= COMPTES_DELAI_AUTHENTIFICATION) {
        fermer_session(c, s, COMPTES_ERREUR_EXPIRE);
        resultat = COMPTES_EXPIRE;
    } else
        resultat = verifier_identifiants(c, s, pseudo, mot_de_passe);
    pthread_mutex_unlock(&c->verrou);
    return resultat;
}

/*
 * Release a connection slot and its username (RM-27). The transport closes the
 * socket if it was not already closed. Unknown tokens are ignored.
 */
void comptes_deconnecter(Comptes *c, Connexion id)
{
    Session *s;
    if (!c)
        return;
    pthread_mutex_lock(&c->verrou);
    s = trouver_session(c, id);
    if (s) {
        fermer_session(c, s, NULL);
        memset(s, 0, sizeof *s);
    }
    pthread_mutex_unlock(&c->verrou);
}

/*
 * Return the number of occupied connection slots, authenticated or not.
 */
size_t comptes_connexions(Comptes *c)
{
    size_t i, n = 0;
    if (!c)
        return 0;
    pthread_mutex_lock(&c->verrou);
    for (i = 0; i < COMPTES_MAX_CONNEXIONS; ++i)
        n += c->sessions[i].utilise != 0;
    pthread_mutex_unlock(&c->verrou);
    return n;
}

/*
 * Copy the username of an authenticated connection. Return 1 on success and 0
 * for an unknown, closing or unauthenticated connection.
 */
int comptes_session(Comptes *c, Connexion id, char pseudo[33])
{
    Session *s;
    int ok = 0;
    if (!c || !pseudo)
        return 0;
    pthread_mutex_lock(&c->verrou);
    s = trouver_session(c, id);
    if (s && s->authentifie && !s->ferme) {
        strcpy(pseudo, s->pseudo);
        ok = 1;
    }
    pthread_mutex_unlock(&c->verrou);
    return ok;
}
