/*
 * Administration console of the server: one thread reading commands typed on
 * the server terminal. "stop" requests the clean shutdown (socket.md 6).
 */
#define _POSIX_C_SOURCE 200809L
#include "console.h"
#include <errno.h>
#include <poll.h>
#include <string.h>
#include <unistd.h>

#define CONSOLE_TAILLE_LIGNE 128

/*
 * Run an optional administration command, or report that the module providing
 * it is not integrated yet.
 */
static void lancer(Console *c, ConsoleCommande commande, const char *nom)
{
    if (!commande)
        fprintf(c->sortie, "Commande %s indisponible dans cette version.\n", nom);
    else if (commande(c->contexte, c->sortie) != 0)
        fprintf(c->sortie, "Commande %s en echec.\n", nom);
}

/*
 * Execute one console command. Return 1 when the command requested the
 * shutdown, 0 otherwise. Unknown commands print the help.
 */
int console_executer_commande(Console *c, const char *commande)
{
    if (strcmp(commande, "stop") == 0) {
        fprintf(c->sortie, "Arret du serveur demande.\n");
        fflush(c->sortie);
        serveur_arreter(c->serveur);
        return 1;
    }
    if (strcmp(commande, "verify") == 0)
        lancer(c, c->verifier, "verify");
    else if (strcmp(commande, "rebuild") == 0)
        lancer(c, c->reconstruire, "rebuild");
    else if (commande[0] != 0)
        fprintf(c->sortie, "Commandes : stop, verify, rebuild, help\n");
    fflush(c->sortie);
    return 0;
}

/*
 * Wait at most one second for input so the shutdown flag is tested regularly.
 * Return 1 if data is readable, 0 on timeout and -1 if the input is closed.
 */
static int attendre_entree(int fd)
{
    struct pollfd attente = {fd, POLLIN, 0};
    int r = poll(&attente, 1, 1000);
    if (r < 0)
        return errno == EINTR ? 0 : -1;
    if (r == 0)
        return 0;
    return (attente.revents & (POLLIN | POLLHUP)) ? 1 : -1;
}

/*
 * Body of the console thread: assemble lines from the input descriptor and
 * execute them until "stop", end of input or a shutdown requested elsewhere
 * (signal). Closing the input does not stop the server (run in background).
 */
static void *executer_console(void *argument)
{
    Console *c = argument;
    char ligne[CONSOLE_TAILLE_LIGNE];
    size_t n = 0;
    while (!serveur_arret_demande(c->serveur)) {
        char octet;
        ssize_t r;
        int etat = attendre_entree(c->entree);
        if (etat < 0)
            break;
        if (etat == 0)
            continue;
        r = read(c->entree, &octet, 1);
        if (r < 0 && errno == EINTR)
            continue;
        if (r <= 0)
            break;
        if (octet == '\n') {
            ligne[n] = 0;
            if (n > 0 && ligne[n - 1] == '\r')
                ligne[n - 1] = 0;
            n = 0;
            if (console_executer_commande(c, ligne))
                break;
        } else if (n < CONSOLE_TAILLE_LIGNE - 1)
            ligne[n++] = octet;
    }
    return NULL;
}

/*
 * Start the console thread. Return 0 on success and -1 if the thread cannot
 * be created; the caller joins the thread after serveur_executer returns.
 */
int console_demarrer(Console *c, pthread_t *thread)
{
    if (!c || !c->serveur || !thread)
        return -1;
    if (!c->sortie)
        c->sortie = stdout;
    return pthread_create(thread, NULL, executer_console, c) == 0 ? 0 : -1;
}
