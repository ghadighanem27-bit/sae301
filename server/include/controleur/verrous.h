#ifndef CONTROLEUR_VERROUS_H
#define CONTROLEUR_VERROUS_H

#include <stdlib.h>

#ifdef _WIN32
#include <windows.h>
typedef CRITICAL_SECTION VerrouChaine;
typedef CRITICAL_SECTION VerrouEtat;
#else
#include <pthread.h>
typedef pthread_mutex_t VerrouChaine;
typedef pthread_rwlock_t VerrouEtat;
#endif

/* Allocate the exclusive lock used to serialize chain mutations. */
static inline VerrouChaine *verrou_chaine_creer(void)
{
    VerrouChaine *verrou = malloc(sizeof *verrou);
    if (!verrou)
        return NULL;
#ifdef _WIN32
    InitializeCriticalSection(verrou);
#else
    if (pthread_mutex_init(verrou, NULL) != 0) {
        free(verrou);
        return NULL;
    }
#endif
    return verrou;
}

/* Allocate the lock for published in-memory state. */
static inline VerrouEtat *verrou_etat_creer(void)
{
    VerrouEtat *verrou = malloc(sizeof *verrou);
    if (!verrou)
        return NULL;
#ifdef _WIN32
    InitializeCriticalSection(verrou);
#else
    if (pthread_rwlock_init(verrou, NULL) != 0) {
        free(verrou);
        return NULL;
    }
#endif
    return verrou;
}

/* Acquire the chain lock exclusively. */
static inline void verrou_chaine_prendre(VerrouChaine *verrou)
{
#ifdef _WIN32
    EnterCriticalSection(verrou);
#else
    pthread_mutex_lock(verrou);
#endif
}

/* Release the chain lock. */
static inline void verrou_chaine_relacher(VerrouChaine *verrou)
{
#ifdef _WIN32
    LeaveCriticalSection(verrou);
#else
    pthread_mutex_unlock(verrou);
#endif
}

/* Acquire shared access to published state. */
static inline void verrou_etat_lire(VerrouEtat *verrou)
{
#ifdef _WIN32
    EnterCriticalSection(verrou);
#else
    pthread_rwlock_rdlock(verrou);
#endif
}

/* Acquire exclusive access to published state. */
static inline void verrou_etat_ecrire(VerrouEtat *verrou)
{
#ifdef _WIN32
    EnterCriticalSection(verrou);
#else
    pthread_rwlock_wrlock(verrou);
#endif
}

/* Release either a read or a write acquisition. */
static inline void verrou_etat_relacher(VerrouEtat *verrou)
{
#ifdef _WIN32
    LeaveCriticalSection(verrou);
#else
    pthread_rwlock_unlock(verrou);
#endif
}

/* Destroy a chain lock after all users have stopped. */
static inline void verrou_chaine_detruire(VerrouChaine *verrou)
{
#ifdef _WIN32
    DeleteCriticalSection(verrou);
#else
    pthread_mutex_destroy(verrou);
#endif
    free(verrou);
}

/* Destroy a state lock after all users have stopped. */
static inline void verrou_etat_detruire(VerrouEtat *verrou)
{
#ifdef _WIN32
    DeleteCriticalSection(verrou);
#else
    pthread_rwlock_destroy(verrou);
#endif
    free(verrou);
}

#endif
