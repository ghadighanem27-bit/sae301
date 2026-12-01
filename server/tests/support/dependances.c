#include "controleur/recommandation.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

/* Session/account and lock doubles: no network, passwords or crypto needed.
 * Detects recursive acquisition; does not test concurrent execution. */
#ifdef TEST_THREADS
#ifdef _WIN32
/* Allocate the selected fixture lock implementation. */
CRYPTO_RWLOCK *CRYPTO_THREAD_lock_new(void)
{
    CRYPTO_RWLOCK *v = malloc(sizeof *v);
    if (v) InitializeCriticalSection(v);
    return v;
}
/* Acquire the fixture lock for shared read access. */
int CRYPTO_THREAD_read_lock(CRYPTO_RWLOCK *v) { EnterCriticalSection(v); return 1; }
/* Acquire the fixture lock for exclusive write access. */
int CRYPTO_THREAD_write_lock(CRYPTO_RWLOCK *v) { EnterCriticalSection(v); return 1; }
/* Release the fixture lock. */
int CRYPTO_THREAD_unlock(CRYPTO_RWLOCK *v) { LeaveCriticalSection(v); return 1; }
/* Release a fixture lock after the workers have stopped. */
void CRYPTO_THREAD_lock_free(CRYPTO_RWLOCK *v) { DeleteCriticalSection(v); free(v); }
#else
/* Allocate a POSIX mutex for multithreaded Linux tests. */
CRYPTO_RWLOCK *CRYPTO_THREAD_lock_new(void)
{
    CRYPTO_RWLOCK *v = malloc(sizeof *v);
    if (v && pthread_mutex_init(v, NULL) != 0) { free(v); return NULL; }
    return v;
}
/* Acquire the POSIX fixture mutex for shared read access. */
int CRYPTO_THREAD_read_lock(CRYPTO_RWLOCK *v) { return pthread_mutex_lock(v) == 0; }
/* Acquire the POSIX fixture mutex for exclusive write access. */
int CRYPTO_THREAD_write_lock(CRYPTO_RWLOCK *v) { return pthread_mutex_lock(v) == 0; }
/* Release the POSIX fixture mutex. */
int CRYPTO_THREAD_unlock(CRYPTO_RWLOCK *v) { return pthread_mutex_unlock(v) == 0; }
/* Destroy and free the POSIX fixture mutex after workers stop. */
void CRYPTO_THREAD_lock_free(CRYPTO_RWLOCK *v) { pthread_mutex_destroy(v); free(v); }
#endif
#else
/* Allocate the selected fixture lock implementation. */
CRYPTO_RWLOCK *CRYPTO_THREAD_lock_new(void) { return calloc(1, sizeof(CRYPTO_RWLOCK)); }
/* Acquire the fixture lock and detect recursive use in the default double. */
int CRYPTO_THREAD_read_lock(CRYPTO_RWLOCK *v) { assert(v && !v->locked); v->locked = 1; return 1; }
/* Acquire the fixture lock for exclusive state access. */
int CRYPTO_THREAD_write_lock(CRYPTO_RWLOCK *v) { return CRYPTO_THREAD_read_lock(v); }
/* Release the fixture lock. */
int CRYPTO_THREAD_unlock(CRYPTO_RWLOCK *v) { assert(v && v->locked); v->locked = 0; return 1; }
/* Release a fixture lock after the workers have stopped. */
void CRYPTO_THREAD_lock_free(CRYPTO_RWLOCK *v) { assert(v && !v->locked); free(v); }
#endif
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
