#include "controleur/recommandation.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* In-memory session and account doubles. */
#ifndef SIMULATION_COMPTES
/* Canonicalize the ASCII account key for the unit-test session double. */
void comptes_cle_pseudo(const char *p, char cle[33])
{
    size_t i;
    for (i = 0; p[i]; ++i) cle[i] = p[i] >= 'A' && p[i] <= 'Z' ? (char)(p[i] + 'a' - 'A') : p[i];
    cle[i] = 0;
}
/* Validate a pseudo for unit tests that do not link the real account controller. */
int comptes_pseudo_valide(const char *p)
{
    size_t n = 0;
    char cle[33];
    if (!p) return 0;
    while (p[n]) {
        char c = p[n];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-')) return 0;
        if (++n > 32) return 0;
    }
    if (n < 3) return 0;
    comptes_cle_pseudo(p, cle);
    return strcmp(cle, "serveur") != 0;
}
/* Read the canonical identity selected by the simulated session; no sockets. */
int comptes_session(Comptes *c, Connexion id, char pseudo[33])
{
    static const char *const noms[] = { "alice", "bruno", "chloe", "david" };
    if (!c || id < 1 || id > 4) return 0;
    strcpy(pseudo, noms[id - 1]);
    return 1;
}
#endif
