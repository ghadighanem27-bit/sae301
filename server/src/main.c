/*
 * Entry point of the server: reads the configuration, installs the shutdown
 * signals, starts the console thread and runs the accept loop until a clean
 * shutdown ("stop", SIGINT or SIGTERM).
 * Usage: serveur [port] [adresse_ipv4]   (default: 8000 on all interfaces)
 */
#define _POSIX_C_SOURCE 200809L
#include "console.h"
#include "serveur.h"
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*
 * Signal handler for SIGINT and SIGTERM: only requests the shutdown, which is
 * then performed by the main thread (async-signal-safe).
 */
static void sur_signal(int numero)
{
    (void)numero;
    serveur_signal_arret();
}

/*
 * Install the shutdown handlers and ignore SIGPIPE, so a write on a socket
 * closed by a client returns an error instead of killing the server.
 */
static int installer_signaux(void)
{
    struct sigaction action;
    memset(&action, 0, sizeof action);
    sigemptyset(&action.sa_mask);
    action.sa_handler = sur_signal;
    if (sigaction(SIGINT, &action, NULL) != 0 || sigaction(SIGTERM, &action, NULL) != 0)
        return -1;
    action.sa_handler = SIG_IGN;
    return sigaction(SIGPIPE, &action, NULL);
}

/*
 * Temporary request handler until the protocol parser (ticket #9) is
 * integrated: every command is answered "ERROR|400|Commande inconnue".
 */
static void traiter_requete(void *contexte, Serveur *serveur, Connexion id, const char *ligne)
{
    (void)contexte;
    (void)ligne;
    serveur_envoyer(serveur, id, SERVEUR_ERREUR_COMMANDE);
}

/*
 * Parse "[port] [adresse]" into the configuration. Return 0 on success and -1
 * on an invalid port.
 */
static int lire_arguments(int argc, char **argv, ServeurConfig *config)
{
    char *fin;
    long port = SERVEUR_PORT_DEFAUT;
    if (argc > 1) {
        port = strtol(argv[1], &fin, 10);
        if (*argv[1] == 0 || *fin != 0 || port < 1 || port > 65535)
            return -1;
    }
    config->port = (uint16_t)port;
    config->adresse = argc > 2 ? argv[2] : NULL;
    return 0;
}

/*
 * Start the server, wait for its clean shutdown and release every resource.
 * Return 0 after a clean shutdown and 1 on a startup or runtime error.
 */
int main(int argc, char **argv)
{
    ServeurConfig config = {0};
    Console console = {0};
    pthread_t thread_console;
    Serveur *serveur;
    int resultat, console_lancee;
    if (lire_arguments(argc, argv, &config) != 0) {
        fprintf(stderr, "Usage : %s [port] [adresse_ipv4]\n", argv[0]);
        return 1;
    }
    config.traiter = traiter_requete;
    if (installer_signaux() != 0 || (serveur = serveur_creer(&config)) == NULL) {
        fprintf(stderr, "Demarrage du serveur impossible.\n");
        return 1;
    }
    printf("Serveur en ecoute sur le port %u (%d clients max). Commandes : stop, verify, rebuild\n",
           (unsigned)serveur_port(serveur), COMPTES_MAX_CONNEXIONS);
    fflush(stdout);
    console.serveur = serveur;
    console_lancee = console_demarrer(&console, &thread_console) == 0;
    resultat = serveur_executer(serveur);
    if (console_lancee)
        pthread_join(thread_console, NULL);
    serveur_detruire(serveur);
    printf("Serveur arrete, ressources liberees.\n");
    return resultat == 0 ? 0 : 1;
}
