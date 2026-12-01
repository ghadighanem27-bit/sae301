/*
 * Network module of the server: TCP listening socket, accept loop, one POSIX
 * thread per client, line framing, serialized sends and clean shutdown.
 * Lock order (architecture.md 2.2): verrou_clients, then the session lock
 * inside Comptes, then the per-client verrou_envoi.
 */
#define _POSIX_C_SOURCE 200809L
#include "serveur.h"
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

typedef struct {
    int actif;      /* thread created and not joined yet */
    int termine;    /* thread finished, waiting to be joined */
    int fd;
    Connexion id;
    pthread_t thread;
    pthread_mutex_t verrou_envoi;
    Serveur *serveur;
} Client;

struct Serveur {
    int ecoute;
    uint16_t port;
    int arret;
    Comptes *comptes;
    ServeurConfig config;
    pthread_mutex_t verrou_clients;
    Client clients[COMPTES_MAX_CONNEXIONS];
};

static volatile sig_atomic_t arret_signal = 0;

/*
 * Return the monotonic clock in seconds, the single clock given to Comptes.
 */
uint64_t serveur_maintenant(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec;
}

/*
 * Write a whole buffer on a socket, retrying partial writes and interruptions.
 * Return 0 on success and -1 if the peer is gone or the send timed out.
 */
static int envoyer_tout(int fd, const char *donnees, size_t n)
{
    while (n > 0) {
        ssize_t r = send(fd, donnees, n, MSG_NOSIGNAL);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            return -1;
        donnees += r;
        n -= (size_t)r;
    }
    return 0;
}

/*
 * Send one protocol frame: the message followed by "\n". The caller must hold
 * the client's send lock when the socket is shared with other threads.
 */
static int envoyer_trame(int fd, const char *message)
{
    if (envoyer_tout(fd, message, strlen(message)) != 0)
        return -1;
    return envoyer_tout(fd, "\n", 1);
}

/*
 * Transport callback of Comptes: send the optional error frame, then shut the
 * socket down so the client thread reads end of stream. The descriptor itself
 * is closed by the accept loop after the thread is joined, so it is never
 * reused while a thread still uses it.
 */
static void fermer_socket(void *transport, uintptr_t socket, const char *erreur)
{
    (void)transport;
    if (erreur)
        envoyer_trame((int)socket, erreur);
    shutdown((int)socket, SHUT_RDWR);
}

/*
 * Request a clean shutdown from any thread (console command "stop", tests).
 * The accept loop notices it within one second.
 */
void serveur_arreter(Serveur *s)
{
    pthread_mutex_lock(&s->verrou_clients);
    s->arret = 1;
    pthread_mutex_unlock(&s->verrou_clients);
}

/*
 * Request a clean shutdown from a signal handler (SIGINT, SIGTERM). Only sets
 * an atomic flag, which is async-signal-safe.
 */
void serveur_signal_arret(void)
{
    arret_signal = 1;
}

/*
 * Return 1 once a shutdown has been requested by a call or by a signal.
 */
int serveur_arret_demande(Serveur *s)
{
    int arret;
    pthread_mutex_lock(&s->verrou_clients);
    arret = s->arret || arret_signal;
    pthread_mutex_unlock(&s->verrou_clients);
    return arret;
}

/*
 * Open, bind and listen on the configured IPv4 address and port. Return the
 * descriptor, or -1 after printing the reason.
 */
static int ouvrir_ecoute(const ServeurConfig *config, uint16_t *port)
{
    struct sockaddr_in adresse = {0};
    socklen_t taille = sizeof adresse;
    int oui = 1, fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        perror("socket");
        return -1;
    }
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &oui, sizeof oui);
    adresse.sin_family = AF_INET;
    adresse.sin_port = htons(config->port);
    adresse.sin_addr.s_addr = htonl(INADDR_ANY);
    if (config->adresse && inet_pton(AF_INET, config->adresse, &adresse.sin_addr) != 1) {
        fprintf(stderr, "Adresse IPv4 invalide : %s\n", config->adresse);
        close(fd);
        return -1;
    }
    if (bind(fd, (struct sockaddr *)&adresse, sizeof adresse) != 0 || listen(fd, 32) != 0 ||
        getsockname(fd, (struct sockaddr *)&adresse, &taille) != 0) {
        perror("bind/listen");
        close(fd);
        return -1;
    }
    *port = ntohs(adresse.sin_port);
    return fd;
}

/*
 * Create the server: session table, client slots and listening socket.
 * Return NULL if any resource cannot be obtained; nothing is leaked then.
 */
Serveur *serveur_creer(const ServeurConfig *config)
{
    size_t i;
    Serveur *s = config ? calloc(1, sizeof *s) : NULL;
    if (!s)
        return NULL;
    s->config = *config;
    s->ecoute = -1;
    if (pthread_mutex_init(&s->verrou_clients, NULL) != 0) {
        free(s);
        return NULL;
    }
    for (i = 0; i < COMPTES_MAX_CONNEXIONS; ++i) {
        pthread_mutex_init(&s->clients[i].verrou_envoi, NULL);
        s->clients[i].serveur = s;
        s->clients[i].fd = -1;
    }
    s->comptes = comptes_creer(config->stockage, fermer_socket, s);
    s->ecoute = s->comptes ? ouvrir_ecoute(config, &s->port) : -1;
    if (s->ecoute < 0) {
        serveur_detruire(s);
        return NULL;
    }
    return s;
}

/*
 * Return the listening port, useful when the system chose it (port 0).
 */
uint16_t serveur_port(const Serveur *s)
{
    return s->port;
}

/*
 * Return the session table shared with the controllers (comptes_session).
 */
Comptes *serveur_comptes(Serveur *s)
{
    return s->comptes;
}

/*
 * Find the live client of a connection token and return it with its send lock
 * held, or NULL. Uses hand-over-hand locking so the slot cannot be released
 * while the caller writes on its socket.
 */
static Client *verrouiller_client(Serveur *s, Connexion id)
{
    size_t i;
    Client *trouve = NULL;
    pthread_mutex_lock(&s->verrou_clients);
    for (i = 0; i < COMPTES_MAX_CONNEXIONS && !trouve; ++i)
        if (s->clients[i].actif && !s->clients[i].termine && s->clients[i].id == id)
            trouve = &s->clients[i];
    if (trouve)
        pthread_mutex_lock(&trouve->verrou_envoi);
    pthread_mutex_unlock(&s->verrou_clients);
    return trouve;
}

/*
 * Send one message line to a connected client. Safe from any thread: answers
 * and pushed messages never interleave. Return 0 on success, -1 otherwise.
 */
int serveur_envoyer(Serveur *s, Connexion id, const char *message)
{
    int r;
    Client *c = verrouiller_client(s, id);
    if (!c)
        return -1;
    r = envoyer_trame(c->fd, message);
    pthread_mutex_unlock(&c->verrou_envoi);
    return r;
}

/*
 * Send a message to every live client, or only to authenticated ones. Return
 * the number of clients reached.
 */
static size_t diffuser(Serveur *s, const char *message, int authentifies)
{
    size_t i, n = 0;
    char pseudo[33];
    for (i = 0; i < COMPTES_MAX_CONNEXIONS; ++i) {
        Client *c = &s->clients[i];
        pthread_mutex_lock(&s->verrou_clients);
        if (!c->actif || c->termine || (authentifies && !comptes_session(s->comptes, c->id, pseudo))) {
            pthread_mutex_unlock(&s->verrou_clients);
            continue;
        }
        pthread_mutex_lock(&c->verrou_envoi);
        pthread_mutex_unlock(&s->verrou_clients);
        n += envoyer_trame(c->fd, message) == 0;
        pthread_mutex_unlock(&c->verrou_envoi);
    }
    return n;
}

/*
 * Push a state message (CARD, USER, BATTLE...) to every authenticated client.
 */
size_t serveur_diffuser(Serveur *s, const char *message)
{
    return diffuser(s, message, 1);
}

/*
 * Handle one complete line: refuse it during shutdown, otherwise give it to
 * the request handler. Empty lines are ignored.
 */
static void traiter_ligne(Client *c, char *ligne)
{
    Serveur *s = c->serveur;
    size_t n = strlen(ligne);
    if (n > 0 && ligne[n - 1] == '\r')
        ligne[--n] = 0;
    if (n == 0)
        return;
    if (serveur_arret_demande(s))
        serveur_envoyer(s, c->id, SERVEUR_ERREUR_ARRET);
    else if (s->config.traiter)
        s->config.traiter(s->config.contexte, s, c->id, ligne);
    else
        serveur_envoyer(s, c->id, SERVEUR_ERREUR_COMMANDE);
}

/*
 * Read the socket until end of stream and cut the byte stream into lines. A
 * line longer than SERVEUR_TAILLE_LIGNE is refused once with a syntax error
 * and skipped up to its "\n".
 */
static void lire_requetes(Client *c)
{
    char tampon[SERVEUR_TAILLE_LIGNE + 1];
    size_t rempli = 0;
    int ignorer = 0;
    for (;;) {
        char *fin;
        ssize_t r = recv(c->fd, tampon + rempli, SERVEUR_TAILLE_LIGNE - rempli, 0);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            return;
        rempli += (size_t)r;
        tampon[rempli] = 0;
        while ((fin = memchr(tampon, '\n', rempli)) != NULL) {
            size_t taille = (size_t)(fin - tampon) + 1;
            *fin = 0;
            if (!ignorer)
                traiter_ligne(c, tampon);
            ignorer = 0;
            memmove(tampon, tampon + taille, rempli - taille + 1);
            rempli -= taille;
        }
        if (rempli == SERVEUR_TAILLE_LIGNE) {
            if (!ignorer)
                serveur_envoyer(c->serveur, c->id, SERVEUR_ERREUR_SYNTAXE);
            ignorer = 1;
            rempli = 0;
        }
    }
}

/*
 * Body of a client thread: serve requests, then release the session (RM-27)
 * and mark the slot as finished so the accept loop joins it.
 */
static void *executer_client(void *argument)
{
    Client *c = argument;
    Serveur *s = c->serveur;
    lire_requetes(c);
    if (s->config.deconnexion)
        s->config.deconnexion(s->config.contexte, s, c->id);
    comptes_deconnecter(s->comptes, c->id);
    pthread_mutex_lock(&s->verrou_clients);
    pthread_mutex_lock(&c->verrou_envoi);
    c->termine = 1;
    pthread_mutex_unlock(&c->verrou_envoi);
    pthread_mutex_unlock(&s->verrou_clients);
    return NULL;
}

/*
 * Join client threads and close their sockets. With tous = 0 only finished
 * threads are joined; with tous = 1 every thread is waited for. Only the
 * accept loop thread calls it, so slots cannot be reused meanwhile.
 */
static void recolter_clients(Serveur *s, int tous)
{
    size_t i;
    for (i = 0; i < COMPTES_MAX_CONNEXIONS; ++i) {
        Client *c = &s->clients[i];
        int joindre;
        pthread_mutex_lock(&s->verrou_clients);
        joindre = c->actif && (tous || c->termine);
        pthread_mutex_unlock(&s->verrou_clients);
        if (!joindre)
            continue;
        pthread_join(c->thread, NULL);
        close(c->fd);
        pthread_mutex_lock(&s->verrou_clients);
        c->actif = 0;
        c->fd = -1;
        pthread_mutex_unlock(&s->verrou_clients);
    }
}

/*
 * Give an accepted socket a slot, a session and its own thread. A full server
 * answers "ERROR|503|Serveur complet" and closes the socket (RM-08).
 */
static void accepter_client(Serveur *s, int fd)
{
    size_t i;
    int oui = 1;
    Connexion id;
    struct timeval delai = {5, 0};
    setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &oui, sizeof oui);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &delai, sizeof delai);
    pthread_mutex_lock(&s->verrou_clients);
    for (i = 0; i < COMPTES_MAX_CONNEXIONS && s->clients[i].actif; ++i)
        ;
    if (i == COMPTES_MAX_CONNEXIONS) {
        pthread_mutex_unlock(&s->verrou_clients);
        fermer_socket(s, (uintptr_t)fd, COMPTES_ERREUR_COMPLET);
        close(fd);
        return;
    }
    if (comptes_accepter(s->comptes, (uintptr_t)fd, serveur_maintenant(), &id) != COMPTES_OK) {
        pthread_mutex_unlock(&s->verrou_clients);
        close(fd);
        return;
    }
    s->clients[i].fd = fd;
    s->clients[i].id = id;
    s->clients[i].termine = 0;
    s->clients[i].actif = pthread_create(&s->clients[i].thread, NULL, executer_client, &s->clients[i]) == 0;
    pthread_mutex_unlock(&s->verrou_clients);
    if (!s->clients[i].actif) {
        comptes_deconnecter(s->comptes, id);
        close(fd);
    }
}

/*
 * Return the number of client threads not joined yet.
 */
static size_t clients_actifs(Serveur *s)
{
    size_t i, n = 0;
    pthread_mutex_lock(&s->verrou_clients);
    for (i = 0; i < COMPTES_MAX_CONNEXIONS; ++i)
        n += s->clients[i].actif != 0;
    pthread_mutex_unlock(&s->verrou_clients);
    return n;
}

/*
 * Clean shutdown (socket.md section 6): stop accepting, warn every client with
 * SERVER_SHUTDOWN, leave them SERVEUR_DELAI_ARRET seconds to close (new
 * requests get 503), then stop reading the remaining sockets and wait for the
 * requests in progress, mining included, to complete.
 */
static void arreter_proprement(Serveur *s)
{
    size_t i;
    uint64_t limite = serveur_maintenant() + SERVEUR_DELAI_ARRET;
    struct timespec pause = {0, 100000000};
    serveur_arreter(s);
    close(s->ecoute);
    s->ecoute = -1;
    diffuser(s, SERVEUR_MESSAGE_ARRET, 0);
    while (clients_actifs(s) > 0 && serveur_maintenant() < limite) {
        recolter_clients(s, 0);
        nanosleep(&pause, NULL);
    }
    pthread_mutex_lock(&s->verrou_clients);
    for (i = 0; i < COMPTES_MAX_CONNEXIONS; ++i)
        if (s->clients[i].actif && !s->clients[i].termine)
            shutdown(s->clients[i].fd, SHUT_RD);
    pthread_mutex_unlock(&s->verrou_clients);
    recolter_clients(s, 1);
}

/*
 * Accept loop of the main thread. poll() wakes up at least once per second to
 * expire unauthenticated sockets, join finished clients and test the shutdown
 * flag. Return 0 after a clean shutdown, -1 on a fatal listening error.
 */
int serveur_executer(Serveur *s)
{
    int resultat = 0;
    while (!serveur_arret_demande(s)) {
        struct pollfd attente = {s->ecoute, POLLIN, 0};
        int r = poll(&attente, 1, 1000);
        comptes_expirer(s->comptes, serveur_maintenant());
        recolter_clients(s, 0);
        if (r < 0 && errno != EINTR) {
            perror("poll");
            resultat = -1;
            break;
        }
        if (r > 0 && (attente.revents & POLLIN)) {
            int fd = accept(s->ecoute, NULL, NULL);
            if (fd >= 0)
                accepter_client(s, fd);
        }
    }
    arreter_proprement(s);
    return resultat;
}

/*
 * Release every resource of a stopped server: sessions, locks, sockets and
 * memory. Call it after serveur_executer has returned.
 */
void serveur_detruire(Serveur *s)
{
    size_t i;
    if (!s)
        return;
    if (s->ecoute >= 0)
        close(s->ecoute);
    comptes_detruire(s->comptes);
    for (i = 0; i < COMPTES_MAX_CONNEXIONS; ++i)
        pthread_mutex_destroy(&s->clients[i].verrou_envoi);
    pthread_mutex_destroy(&s->verrou_clients);
    free(s);
}
