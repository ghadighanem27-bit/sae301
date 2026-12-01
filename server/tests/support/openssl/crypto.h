#ifndef TEST_CRYPTO_H
#define TEST_CRYPTO_H
#include <stddef.h>
void OPENSSL_cleanse(void *, size_t);
int CRYPTO_memcmp(const void *, const void *, size_t);
/* Test double only. Never add tests/support to production include paths. */
#ifdef TEST_THREADS
#ifdef _WIN32
#include <windows.h>
typedef CRITICAL_SECTION CRYPTO_RWLOCK;
#else
#include <pthread.h>
typedef pthread_mutex_t CRYPTO_RWLOCK;
#endif
#else
typedef struct { int locked; } CRYPTO_RWLOCK;
#endif
CRYPTO_RWLOCK *CRYPTO_THREAD_lock_new(void);
int CRYPTO_THREAD_read_lock(CRYPTO_RWLOCK *lock);
int CRYPTO_THREAD_write_lock(CRYPTO_RWLOCK *lock);
int CRYPTO_THREAD_unlock(CRYPTO_RWLOCK *lock);
void CRYPTO_THREAD_lock_free(CRYPTO_RWLOCK *lock);
#endif
