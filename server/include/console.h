#ifndef CONSOLE_H
#define CONSOLE_H
#include "serveur.h"
#include <pthread.h>
#include <stdio.h>

/*
 * Administration console thread (architecture.md 2.2): reads commands on a
 * file descriptor (standard input in production) and handles "stop", "verify",
 * "rebuild" and "help". It ends when the server stops or the input closes.
 */
/* Administration command provided by another module: writes its report on
 * sortie and returns 0 on success. */
typedef int (*ConsoleCommande)(void *contexte, FILE *sortie);

typedef struct {
    Serveur *serveur;
    int entree;                    /* file descriptor read, 0 = stdin */
    FILE *sortie;                  /* where reports are written */
    ConsoleCommande verifier;      /* "verify": chain_verify, NULL = unavailable */
    ConsoleCommande reconstruire;  /* "rebuild": derived tables, NULL = unavailable */
    void *contexte;
} Console;

int console_demarrer(Console *console, pthread_t *thread);
int console_executer_commande(Console *console, const char *commande);
#endif
