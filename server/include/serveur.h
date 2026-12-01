#ifndef SERVEUR_H
#define SERVEUR_H
#include "reseau.h"

/*
 * Network module: listening socket, accept loop, one POSIX thread per client,
 * line framing ("one message = one line ended by \n"), serialized sends and
 * clean shutdown (socket.md sections 1 and 6, architecture.md section 2.2).
 * It knows no business rule: every received line goes to the request handler.
 */
typedef struct Serveur Serveur;

/* Called from the client thread for each received line (without "\n").
 * Must answer through serveur_envoyer; may block (mining) without blocking
 * the other clients. */
typedef void (*ServeurTraiter)(void *contexte, Serveur *serveur, Connexion id, const char *ligne);
/* Optional: called from the client thread before its session is released. */
typedef void (*ServeurDeconnexion)(void *contexte, Serveur *serveur, Connexion id);

typedef struct {
    const char *adresse;          /* IPv4 address to bind, NULL = all interfaces */
    uint16_t port;                /* 0 = port chosen by the system (tests) */
    ComptesStockage stockage;     /* accounts table used by LOGIN */
    ServeurTraiter traiter;       /* request handler (parser/controller) */
    ServeurDeconnexion deconnexion;
    void *contexte;               /* passed back to both callbacks */
} ServeurConfig;

#define SERVEUR_PORT_DEFAUT 8000
#define SERVEUR_TAILLE_LIGNE 1024   /* 1023 bytes + "\n", as for a block data */
#define SERVEUR_DELAI_ARRET 5       /* seconds left to clients after SERVER_SHUTDOWN */
#define SERVEUR_MESSAGE_ARRET "SERVER_SHUTDOWN"
#define SERVEUR_ERREUR_ARRET "ERROR|503|Serveur en cours d'arr\303\252t"
#define SERVEUR_ERREUR_SYNTAXE "ERROR|400|Syntaxe invalide"
#define SERVEUR_ERREUR_COMMANDE "ERROR|400|Commande inconnue"

Serveur *serveur_creer(const ServeurConfig *config);
uint16_t serveur_port(const Serveur *serveur);
Comptes *serveur_comptes(Serveur *serveur);
int serveur_executer(Serveur *serveur);
void serveur_arreter(Serveur *serveur);
int serveur_arret_demande(Serveur *serveur);
void serveur_signal_arret(void);
int serveur_envoyer(Serveur *serveur, Connexion id, const char *message);
size_t serveur_diffuser(Serveur *serveur, const char *message);
void serveur_detruire(Serveur *serveur);
uint64_t serveur_maintenant(void);
#endif
