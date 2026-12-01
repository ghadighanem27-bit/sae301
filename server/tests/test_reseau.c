/*
 * Tests of the network module: session table (RM-08), TCP server with one
 * thread per client, connection limit, parallel processing, line framing,
 * disconnection (RM-27) and clean shutdown through the console "stop".
 * Real sockets on 127.0.0.1 are used; the port is chosen by the system.
 */
#define _POSIX_C_SOURCE 200809L
#include "console.h"
#include "serveur.h"
#include <arpa/inet.h>
#include <assert.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static int verifications = 0;
#define VERIFIER(condition, libelle) \
    do { assert(condition); ++verifications; printf("[OK] %s\n", libelle); } while (0)

/* ------------------------------------------------------------------ */
/* Doubles: random bytes, accounts storage and transport callback.     */
/* ------------------------------------------------------------------ */

/*
 * Deterministic RAND_bytes double for the account hashing in tests.
 */
int RAND_bytes(unsigned char *buf, int num)
{
    int i;
    for (i = 0; i < num; ++i)
        buf[i] = (unsigned char)(i * 7 + 3);
    return 1;
}

typedef struct {
    Compte alice;
    int panne;
} StockageTest;

/*
 * Storage double holding the single account "Alice"; panne simulates a
 * database failure.
 */
static int trouver_compte(void *contexte, const char *cle, Compte *sortie)
{
    StockageTest *t = contexte;
    if (t->panne)
        return -1;
    if (strcmp(cle, "alice") != 0)
        return 0;
    *sortie = t->alice;
    return 1;
}

typedef struct {
    int appels;
    uintptr_t socket;
    const char *erreur;
} FermetureTest;

/*
 * Transport double recording the last close request made by Comptes.
 */
static void fermer_test(void *transport, uintptr_t socket, const char *erreur)
{
    FermetureTest *f = transport;
    ++f->appels;
    f->socket = socket;
    f->erreur = erreur;
}

/* ------------------------------------------------------------------ */
/* Session table                                                       */
/* ------------------------------------------------------------------ */

/*
 * Check the RM-08 limit, never reused tokens and slot release.
 */
static void tester_limite_sessions(void)
{
    FermetureTest f = {0};
    ComptesStockage stockage = {0};
    Comptes *c = comptes_creer(stockage, fermer_test, &f);
    Connexion ids[COMPTES_MAX_CONNEXIONS], id, precedent;
    size_t i;
    assert(c);
    for (i = 0; i < COMPTES_MAX_CONNEXIONS; ++i)
        assert(comptes_accepter(c, 100 + i, 0, &ids[i]) == COMPTES_OK);
    VERIFIER(comptes_connexions(c) == COMPTES_MAX_CONNEXIONS, "Sessions : 20 connexions acceptees");
    VERIFIER(comptes_accepter(c, 999, 0, &id) == COMPTES_COMPLET && f.socket == 999 &&
                 strcmp(f.erreur, COMPTES_ERREUR_COMPLET) == 0,
             "Sessions : 21e connexion fermee apres ERROR|503|Serveur complet");
    precedent = ids[COMPTES_MAX_CONNEXIONS - 1];
    comptes_deconnecter(c, ids[3]);
    VERIFIER(comptes_connexions(c) == COMPTES_MAX_CONNEXIONS - 1 && f.erreur == NULL,
             "Sessions : la deconnexion libere une place sans message d'erreur");
    VERIFIER(comptes_accepter(c, 200, 0, &id) == COMPTES_OK && id > precedent && id != ids[3],
             "Sessions : un jeton de connexion n'est jamais reutilise");
    comptes_detruire(c);
}

/*
 * Check that only unauthenticated sockets are closed after the delay (408).
 */
static void tester_expiration(Comptes *c, FermetureTest *f)
{
    Connexion anonyme, connecte;
    char pseudo[33];
    assert(comptes_accepter(c, 1, 10, &anonyme) == COMPTES_OK);
    assert(comptes_accepter(c, 2, 10, &connecte) == COMPTES_OK);
    assert(comptes_authentifier(c, connecte, "alice", "motdepasse1", 20) == COMPTES_OK);
    f->appels = 0;
    comptes_expirer(c, 10 + COMPTES_DELAI_AUTHENTIFICATION - 1);
    VERIFIER(f->appels == 0, "Expiration : aucune fermeture avant 60 s");
    comptes_expirer(c, 10 + COMPTES_DELAI_AUTHENTIFICATION);
    VERIFIER(f->appels == 1 && f->socket == 1 && strcmp(f->erreur, COMPTES_ERREUR_EXPIRE) == 0,
             "Expiration : socket non authentifiee fermee apres ERROR|408");
    comptes_expirer(c, 10 + COMPTES_DELAI_AUTHENTIFICATION + 5);
    VERIFIER(f->appels == 1 && comptes_session(c, connecte, pseudo),
             "Expiration : fermeture unique, session authentifiee conservee");
    comptes_deconnecter(c, anonyme);
    comptes_deconnecter(c, connecte);
}

/*
 * Check LOGIN outcomes: wrong password, success, stored casing, duplicate
 * login and storage failure.
 */
static void tester_authentification(void)
{
    StockageTest t = {0};
    FermetureTest f = {0};
    ComptesStockage stockage = {&t, trouver_compte, NULL};
    Comptes *c = comptes_creer(stockage, fermer_test, &f);
    Connexion a, b;
    char pseudo[33];
    strcpy(t.alice.pseudo, "Alice");
    assert(c && comptes_hacher("motdepasse1", &t.alice) == COMPTES_OK);
    assert(comptes_accepter(c, 1, 0, &a) == COMPTES_OK && comptes_accepter(c, 2, 0, &b) == COMPTES_OK);
    VERIFIER(!comptes_session(c, a, pseudo), "LOGIN : aucune identite avant connexion");
    VERIFIER(comptes_authentifier(c, a, "alice", "mauvais-mdp", 1) == COMPTES_IDENTIFIANTS &&
                 comptes_authentifier(c, a, "bob", "motdepasse1", 1) == COMPTES_IDENTIFIANTS,
             "LOGIN : mot de passe faux ou pseudo inconnu refuses (401)");
    VERIFIER(comptes_authentifier(c, a, "ALICE", "motdepasse1", 1) == COMPTES_OK &&
                 comptes_session(c, a, pseudo) && strcmp(pseudo, "Alice") == 0,
             "LOGIN : succes, pseudo insensible a la casse, casse du compte conservee");
    VERIFIER(comptes_authentifier(c, b, "alice", "motdepasse1", 1) == COMPTES_DEJA_CONNECTE,
             "LOGIN : un pseudo n'a qu'une connexion active (409)");
    VERIFIER(comptes_authentifier(c, 12345, "alice", "motdepasse1", 1) == COMPTES_CONNEXION_INCONNUE,
             "LOGIN : connexion inconnue refusee");
    comptes_deconnecter(c, a);
    t.panne = 1;
    VERIFIER(comptes_authentifier(c, b, "alice", "motdepasse1", 1) == COMPTES_STOCKAGE,
             "LOGIN : panne du stockage signalee (500)");
    t.panne = 0;
    VERIFIER(comptes_authentifier(c, b, "alice", "motdepasse1", 1) == COMPTES_OK,
             "LOGIN : le pseudo est libere par la deconnexion");
    comptes_deconnecter(c, b);
    tester_expiration(c, &f);
    comptes_detruire(c);
}

/* ------------------------------------------------------------------ */
/* TCP server                                                          */
/* ------------------------------------------------------------------ */

/*
 * Test request handler: PING answers PONG at once, SLOW answers DONE after one
 * second (simulates mining), anything else is echoed back.
 */
static void traiter_test(void *contexte, Serveur *s, Connexion id, const char *ligne)
{
    struct timespec seconde = {1, 0};
    (void)contexte;
    if (strcmp(ligne, "PING") == 0)
        serveur_envoyer(s, id, "PONG");
    else if (strcmp(ligne, "SLOW") == 0) {
        nanosleep(&seconde, NULL);
        serveur_envoyer(s, id, "DONE");
    } else
        serveur_envoyer(s, id, ligne);
}

/*
 * Return a monotonic time in milliseconds.
 */
static long millisecondes(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000L + t.tv_nsec / 1000000L;
}

/*
 * Connect a test client to 127.0.0.1:port. Return the socket or -1.
 */
static int connecter(uint16_t port)
{
    struct sockaddr_in adresse = {0};
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    adresse.sin_family = AF_INET;
    adresse.sin_port = htons(port);
    adresse.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (fd >= 0 && connect(fd, (struct sockaddr *)&adresse, sizeof adresse) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

/*
 * Send a text on a test socket. Return 0 if everything was written.
 */
static int ecrire(int fd, const char *texte)
{
    size_t n = strlen(texte);
    return send(fd, texte, n, MSG_NOSIGNAL) == (ssize_t)n ? 0 : -1;
}

/*
 * Read one line (without "\n") within delai_ms. Return 1 on a line, 0 on end
 * of stream and -1 on timeout.
 */
static int lire(int fd, char *ligne, size_t taille, int delai_ms)
{
    size_t n = 0;
    long limite = millisecondes() + delai_ms;
    for (;;) {
        struct pollfd attente = {fd, POLLIN, 0};
        char octet;
        long reste = limite - millisecondes();
        if (reste <= 0 || poll(&attente, 1, (int)reste) <= 0)
            return -1;
        if (recv(fd, &octet, 1, 0) <= 0)
            return 0;
        if (octet == '\n') {
            ligne[n] = 0;
            return 1;
        }
        if (n + 1 < taille)
            ligne[n++] = octet;
    }
}

/*
 * Send one request and return 1 if the expected answer arrives within 2 s.
 */
static int echange(int fd, const char *requete, const char *attendu)
{
    char ligne[2048];
    return ecrire(fd, requete) == 0 && lire(fd, ligne, sizeof ligne, 2000) == 1 &&
           strcmp(ligne, attendu) == 0;
}

/*
 * Wait up to 3 s until the server counts the given number of connections.
 */
static int attendre_connexions(Serveur *s, size_t attendu)
{
    long limite = millisecondes() + 3000;
    struct timespec pause = {0, 20000000};
    while (comptes_connexions(serveur_comptes(s)) != attendu && millisecondes() < limite)
        nanosleep(&pause, NULL);
    return comptes_connexions(serveur_comptes(s)) == attendu;
}

typedef struct {
    Serveur *serveur;
    int resultat;
} Execution;

/*
 * Thread body running the accept loop of the server under test.
 */
static void *executer_serveur(void *argument)
{
    Execution *e = argument;
    e->resultat = serveur_executer(e->serveur);
    return NULL;
}

/*
 * Check framing: CRLF accepted, an oversized line refused with 400 without
 * closing the connection.
 */
static void tester_trames(int fd)
{
    char longue[3000];
    memset(longue, 'a', sizeof longue - 2);
    longue[sizeof longue - 2] = '\n';
    longue[sizeof longue - 1] = 0;
    VERIFIER(echange(fd, "PING\r\n", "PONG"), "Trames : une ligne terminee par CRLF est acceptee");
    VERIFIER(echange(fd, "A|B\nPING\n", "A|B") && echange(fd, "", "PONG"),
             "Trames : deux messages dans un meme segment TCP");
    VERIFIER(echange(fd, longue, SERVEUR_ERREUR_SYNTAXE) && echange(fd, "PING\n", "PONG"),
             "Trames : ligne trop longue refusee (400), connexion conservee");
}

/*
 * Check that a slow request (mining) of one client does not block another.
 */
static void tester_parallelisme(uint16_t port)
{
    char ligne[64];
    long debut;
    int lent = connecter(port), rapide = connecter(port);
    assert(lent >= 0 && rapide >= 0);
    assert(ecrire(lent, "SLOW\n") == 0);
    debut = millisecondes();
    VERIFIER(echange(rapide, "PING\n", "PONG") && millisecondes() - debut < 500,
             "Multitache : la requete lente d'un client ne bloque pas les autres");
    VERIFIER(lire(lent, ligne, sizeof ligne, 3000) == 1 && strcmp(ligne, "DONE") == 0,
             "Multitache : la requete lente se termine normalement");
    close(lent);
    close(rapide);
}

/*
 * Fill the server to 20 connections, check the 21st is refused with 503 and
 * that a disconnection frees a place. Return the number of sockets left open.
 */
static size_t tester_limite_serveur(Serveur *s, uint16_t port, int fds[COMPTES_MAX_CONNEXIONS])
{
    char ligne[128];
    size_t i;
    int refuse, nouveau;
    for (i = 0; i < COMPTES_MAX_CONNEXIONS; ++i)
        assert((fds[i] = connecter(port)) >= 0);
    VERIFIER(attendre_connexions(s, COMPTES_MAX_CONNEXIONS), "Serveur : 20 clients connectes");
    refuse = connecter(port);
    VERIFIER(refuse >= 0 && lire(refuse, ligne, sizeof ligne, 3000) == 1 &&
                 strcmp(ligne, COMPTES_ERREUR_COMPLET) == 0 && lire(refuse, ligne, sizeof ligne, 3000) == 0,
             "Serveur : 21e client recoit ERROR|503|Serveur complet puis fermeture");
    close(refuse);
    close(fds[0]);
    VERIFIER(attendre_connexions(s, COMPTES_MAX_CONNEXIONS - 1),
             "Deconnexion : la socket et la place du client sont liberees");
    nouveau = connecter(port);
    VERIFIER(nouveau >= 0 && echange(nouveau, "PING\n", "PONG"),
             "Deconnexion : un nouveau client prend la place liberee");
    fds[0] = nouveau;
    return COMPTES_MAX_CONNEXIONS;
}

/*
 * Stop the server through the console "stop" command while a request is in
 * progress and check socket.md section 6 step by step.
 */
static void tester_arret(Serveur *s, uint16_t port, int fds[COMPTES_MAX_CONNEXIONS], pthread_t serveur)
{
    int tube[2];
    char ligne[128];
    int recu_arret = 0, recu_fin = 0, i;
    pthread_t thread_console;
    Console console = {0};
    FILE *journal = tmpfile();
    struct timespec pause = {0, 200000000};
    assert(pipe(tube) == 0 && journal);
    console.serveur = s;
    console.entree = tube[0];
    console.sortie = journal;
    assert(console_demarrer(&console, &thread_console) == 0);
    assert(ecrire(fds[1], "SLOW\n") == 0);
    nanosleep(&pause, NULL);
    assert(write(tube[1], "help\nstop\n", 10) == 10);
    pthread_join(thread_console, NULL);
    VERIFIER(serveur_arret_demande(s), "Arret : la commande console stop demande l'arret");
    for (i = 0; i < 2 && lire(fds[1], ligne, sizeof ligne, 4000) == 1; ++i) {
        recu_arret |= strcmp(ligne, SERVEUR_MESSAGE_ARRET) == 0;
        recu_fin |= strcmp(ligne, "DONE") == 0;
    }
    VERIFIER(recu_arret && recu_fin, "Arret : SERVER_SHUTDOWN envoye et requete en cours terminee");
    VERIFIER(lire(fds[2], ligne, sizeof ligne, 3000) == 1 && strcmp(ligne, SERVEUR_MESSAGE_ARRET) == 0 &&
                 echange(fds[2], "PING\n", SERVEUR_ERREUR_ARRET),
             "Arret : nouvelle requete refusee par ERROR|503|Serveur en cours d'arret");
    VERIFIER(connecter(port) < 0, "Arret : socket d'ecoute fermee, plus aucune connexion");
    for (i = 1; i < COMPTES_MAX_CONNEXIONS; ++i)
        close(fds[i]);
    pthread_join(serveur, NULL);
    VERIFIER(lire(fds[0], ligne, sizeof ligne, 1000) == 1 && lire(fds[0], ligne, sizeof ligne, 1000) == 0,
             "Arret : client reste connecte coupe apres le delai de grace");
    close(fds[0]);
    close(tube[0]);
    close(tube[1]);
    fclose(journal);
}

/*
 * Full server scenario: start, exchange, parallelism, limit, shutdown and
 * resource release.
 */
static void tester_serveur(void)
{
    ServeurConfig config = {0};
    Execution execution;
    pthread_t thread;
    int fds[COMPTES_MAX_CONNEXIONS], client;
    Serveur *s;
    config.adresse = "127.0.0.1";
    config.traiter = traiter_test;
    s = serveur_creer(&config);
    VERIFIER(s && serveur_port(s) != 0, "Serveur : socket d'ecoute ouverte");
    execution.serveur = s;
    assert(pthread_create(&thread, NULL, executer_serveur, &execution) == 0);
    client = connecter(serveur_port(s));
    VERIFIER(client >= 0 && echange(client, "PING\n", "PONG"), "Serveur : requete et reponse sur une ligne");
    tester_trames(client);
    close(client);
    VERIFIER(attendre_connexions(s, 0), "Serveur : fermeture detectee (lecture de fin de flux)");
    tester_parallelisme(serveur_port(s));
    tester_limite_serveur(s, serveur_port(s), fds);
    tester_arret(s, serveur_port(s), fds, thread);
    VERIFIER(execution.resultat == 0 && comptes_connexions(serveur_comptes(s)) == 0,
             "Arret : boucle terminee, tous les threads clients joints");
    serveur_detruire(s);
}

/*
 * Run every network test. Any failed check aborts with the file and line.
 */
int main(void)
{
    tester_limite_sessions();
    tester_authentification();
    tester_serveur();
    printf("\nBilan reseau : %d verifications reussies, 0 echec(s).\n", verifications);
    return 0;
}
