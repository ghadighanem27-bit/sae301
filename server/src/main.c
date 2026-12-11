/*
 * Entry point of the server: reads the configuration, installs the shutdown
 * signals, starts the console thread and runs the accept loop until a clean
 * shutdown ("stop", SIGINT or SIGTERM).
 * Usage: serveur [port] [adresse_ipv4]   (default: 8000 on all interfaces)
 */
#define _POSIX_C_SOURCE 200809L
#include "console.h"
#include "controleur/erreur.h"
#include "persistance.h"
#include "serveur.h"
#include <inttypes.h>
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
 * Connection receiving a card list.
 */
typedef struct {
    Serveur *serveur;
    Connexion id;
} DestinataireCartes;

static int envoyer_carte(void *contexte, const CarteVue *carte, size_t valeur)
{
    const DestinataireCartes *destinataire = contexte;
    const CarteChamps *champs = &carte->champs;
    const char *statut = carte->statut == ACTIVE ? "ACTIVE" :
                        carte->statut == INACTIVE ? "INACTIVE" : "ARCHIVEE";
    const char *textes[] = {champs->titre, champs->ville, champs->pays,
                           champs->description, champs->image_url, champs->credit_image,
                           carte->proprietaire, carte->createur};
    char trame[TAILLE_DATA + 128];

    for (size_t i = 0; i < sizeof textes / sizeof textes[0]; i++) {
        if (strpbrk(textes[i], "|\r\n"))
            return 0;
    }

    int taille = snprintf(trame, sizeof trame,
        "CARD|%" PRIu64 "|%s|%s|%s|%s|%s|%s|%s|%s|%s|%zu|%s", carte->id,
        champs->titre, champs->ville, champs->pays, champs->description,
        champs->image_url, champs->credit_image, carte->proprietaire,
        carte->createur, statut, valeur, carte->verifiee ? "true" : "false");
    return taille >= 0 && (size_t)taille < sizeof trame &&
           serveur_envoyer(destinataire->serveur, destinataire->id, trame) == 0;
}

static void lister_cartes(Serveur *serveur, Connexion id, int terminer_contexte)
{
    char pseudo[sizeof ((Compte){0}).pseudo];
    DestinataireCartes destinataire = {serveur, id};

    if (!comptes_session(serveur_comptes(serveur), id, pseudo)) {
        serveur_envoyer(serveur, id, comptes_erreur(COMPTES_CONNEXION_INCONNUE));
        return;
    }
    if (persistance_lister_cartes(envoyer_carte, &destinataire) != PERSISTANCE_OK)
        serveur_envoyer(serveur, id, comptes_erreur(COMPTES_STOCKAGE));
    else if (terminer_contexte)
        serveur_envoyer(serveur, id, "CONTEXT_END");
}

/*
 * Handles account commands, card lists and the dashboard context.
 */
static void traiter_requete(void *contexte, Serveur *serveur, Connexion id, const char *ligne)
{
    const ComptesStockage *stockage = contexte;
    Comptes *sessions = serveur_comptes(serveur);
    size_t longueur = strcspn(ligne, "|");
    int inscription = longueur == sizeof "REGISTER" - 1 &&
                     strncmp(ligne, "REGISTER", longueur) == 0;
    int connexion = longueur == sizeof "LOGIN" - 1 &&
                   strncmp(ligne, "LOGIN", longueur) == 0;
    int contexte_demande = longueur == sizeof "GET_CONTEXT" - 1 &&
                           strncmp(ligne, "GET_CONTEXT", longueur) == 0;
    const char *debut, *separateur;
    char pseudo[sizeof ((Compte){0}).pseudo];
    char reponse[sizeof "OK_REGISTER|" + sizeof pseudo - 1];
    ComptesResultat resultat;

    if (contexte_demande ||
        (longueur == sizeof "LIST_CARDS" - 1 && strncmp(ligne, "LIST_CARDS", longueur) == 0)) {
        if (ligne[longueur] == '\0')
            lister_cartes(serveur, id, contexte_demande);
        else
            serveur_envoyer(serveur, id, SERVEUR_ERREUR_SYNTAXE);
        return;
    }
    if (!inscription && !connexion) {
        serveur_envoyer(serveur, id, SERVEUR_ERREUR_COMMANDE);
        return;
    }

    debut = ligne[longueur] == '|' ? ligne + longueur + 1 : NULL;
    separateur = debut ? strchr(debut, '|') : NULL;
    if (!separateur || separateur == debut ||
        (size_t)(separateur - debut) >= sizeof pseudo || strchr(separateur + 1, '|')) {
        serveur_envoyer(serveur, id, SERVEUR_ERREUR_SYNTAXE);
        return;
    }

    size_t taille_pseudo = (size_t)(separateur - debut);
    memcpy(pseudo, debut, taille_pseudo);
    pseudo[taille_pseudo] = '\0';
    if (inscription)
        resultat = comptes_inscrire(*stockage, pseudo, separateur + 1);
    else
        resultat = comptes_authentifier(sessions, id, pseudo, separateur + 1,
                                         serveur_maintenant());

    if (resultat == COMPTES_EXPIRE) /* The session manager already closed the socket. */
        return;
    if (resultat != COMPTES_OK) {
        serveur_envoyer(serveur, id, comptes_erreur(resultat));
        return;
    }
    if (inscription) {
        snprintf(reponse, sizeof reponse, "OK_REGISTER|%s", pseudo);
    } else {
        if (!comptes_session(sessions, id, pseudo))
            return;
        /* Account-only startup has no cards contributing to this value. */
        snprintf(reponse, sizeof reponse, "OK_LOGIN|%s|0", pseudo);
    }
    serveur_envoyer(serveur, id, reponse);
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
    if (installer_signaux() != 0) {
        fprintf(stderr, "Installation des signaux impossible.\n");
        return 1;
    }
    if (persistance_connecter(NULL) != PERSISTANCE_OK)
        return 1;
    config.stockage = persistance_stockage_comptes();
    config.contexte = &config.stockage;
    config.traiter = traiter_requete;
    if ((serveur = serveur_creer(&config)) == NULL) {
        fprintf(stderr, "Demarrage du serveur impossible.\n");
        persistance_fermer();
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
    persistance_fermer();
    printf("Serveur arrete, ressources liberees.\n");
    return resultat == 0 ? 0 : 1;
}
