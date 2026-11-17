#include "reseau.h"
#include <openssl/crypto.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    Connexion id;
    uintptr_t socket;
    uint64_t debut;
    char pseudo[33];
} Session;
struct Comptes {
    CRYPTO_RWLOCK *verrou;
    ComptesStockage stockage;
    ComptesFermer fermer;
    void *transport;
    Connexion prochain;
    Session sessions[20];
};
Comptes *comptes_creer(ComptesStockage s, ComptesFermer fermer, void *transport)
{
    Comptes *c;
    if (!fermer) return NULL;
    c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->verrou = CRYPTO_THREAD_lock_new();
    if (!c->verrou) { free(c); return NULL; }
    c->stockage = s; c->fermer = fermer; c->transport = transport; c->prochain = 1;
    return c;
}
static Session *chercher(Comptes *c, Connexion id)
{
    size_t i;
    for (i = 0; i < 20; ++i) if (id && c->sessions[i].id == id) return &c->sessions[i];
    return NULL;
}
static void fermer_session(Comptes *c, Session *s, const char *erreur)
{
    c->fermer(c->transport, s->socket, erreur);
    memset(s, 0, sizeof *s);
}
static int expiree(Session *s, uint64_t now)
{
    return !s->pseudo[0] && now >= s->debut && now - s->debut >= 60;
}
ComptesResultat comptes_accepter(Comptes *c, uintptr_t socket, uint64_t now, Connexion *id)
{
    size_t i;
    if (!c || !id) return COMPTES_INVALIDES;
    *id = 0;
    CRYPTO_THREAD_write_lock(c->verrou);
    for (i = 0; i < 20; ++i) if (!c->sessions[i].id && c->prochain) {
        Session *s = &c->sessions[i];
        s->id = c->prochain++; s->socket = socket; s->debut = now; *id = s->id;
        CRYPTO_THREAD_unlock(c->verrou);
        return COMPTES_OK;
    }
    c->fermer(c->transport, socket, COMPTES_ERREUR_COMPLET);
    CRYPTO_THREAD_unlock(c->verrou);
    return COMPTES_COMPLET;
}
void comptes_expirer(Comptes *c, uint64_t now)
{
    size_t i;
    if (!c) return;
    CRYPTO_THREAD_write_lock(c->verrou);
    for (i = 0; i < 20; ++i)
        if (c->sessions[i].id && expiree(&c->sessions[i], now))
            fermer_session(c, &c->sessions[i], COMPTES_ERREUR_EXPIRE);
    CRYPTO_THREAD_unlock(c->verrou);
}
ComptesResultat comptes_authentifier(Comptes *c, Connexion id, const char *p,
    const char *mdp, uint64_t now)
{
    Session *s;
    Compte u = {0};
    char cle[33];
    size_t i;
    int r;
    ComptesResultat resultat = COMPTES_IDENTIFIANTS;
    if (!c) return COMPTES_INVALIDES;
    CRYPTO_THREAD_write_lock(c->verrou);
    s = chercher(c, id);
    if (!s) { resultat = COMPTES_CONNEXION_INCONNUE; goto fin; }
    if (expiree(s, now)) {
        fermer_session(c, s, COMPTES_ERREUR_EXPIRE); resultat = COMPTES_EXPIRE; goto fin;
    }
    if (s->pseudo[0]) { resultat = COMPTES_DEJA_CONNECTE; goto fin; }
    if (!comptes_pseudo_valide(p) || !comptes_mot_de_passe_valide(mdp)) goto fin;
    comptes_cle_pseudo(p, cle);
    if (!c->stockage.trouver) { resultat = COMPTES_STOCKAGE; goto fin; }
    r = c->stockage.trouver(c->stockage.contexte, cle, &u);
    if (r < 0) { resultat = COMPTES_STOCKAGE; goto fin; }
    if (!r || !comptes_verifier(&u, mdp)) goto fin;
    for (i = 0; i < 20; ++i) if (!strcmp(c->sessions[i].pseudo, cle)) {
        resultat = COMPTES_DEJA_CONNECTE; goto fin;
    }
    strcpy(s->pseudo, cle); resultat = COMPTES_OK;
fin:
    OPENSSL_cleanse(&u, sizeof u);
    CRYPTO_THREAD_unlock(c->verrou);
    return resultat;
}
void comptes_deconnecter(Comptes *c, Connexion id)
{
    Session *s;
    if (!c) return;
    CRYPTO_THREAD_write_lock(c->verrou);
    s = chercher(c, id);
    if (s) fermer_session(c, s, NULL);
    CRYPTO_THREAD_unlock(c->verrou);
}
size_t comptes_connexions(Comptes *c)
{
    size_t i, n = 0;
    if (!c) return 0;
    CRYPTO_THREAD_write_lock(c->verrou);
    for (i = 0; i < 20; ++i) if (c->sessions[i].id) ++n;
    CRYPTO_THREAD_unlock(c->verrou);
    return n;
}
int comptes_session(Comptes *c, Connexion id, char pseudo[33])
{
    Session *s;
    int ok;
    if (!c || !pseudo) return 0;
    CRYPTO_THREAD_write_lock(c->verrou);
    s = chercher(c, id); ok = s && s->pseudo[0];
    strcpy(pseudo, ok ? s->pseudo : "");
    CRYPTO_THREAD_unlock(c->verrou);
    return ok;
}
void comptes_detruire(Comptes *c)
{
    size_t i;
    if (!c) return;
    for (i = 0; i < 20; ++i) if (c->sessions[i].id) fermer_session(c, &c->sessions[i], NULL);
    CRYPTO_THREAD_lock_free(c->verrou); free(c);
}
