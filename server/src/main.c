/**
 * @file main.c
 * Runs the TCP server, dispatches requests and restores the blockchain before accepting clients.
 * The optional arguments are the listening port and IPv4 address.
 */
#define _POSIX_C_SOURCE 200809L
#include "console.h"
#include "controleur/controleur.h"
#include "controleur/erreur.h"
#include "persistance.h"
#include "serveur.h"
#include <inttypes.h>
#include <libpq-fe.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define TAILLE_TRAME_CARTE (TAILLE_DATA + 128)

/**
 * Connected account tracked for USER presence updates.
 */
typedef struct {
    Connexion id;
    char pseudo[sizeof ((Compte){0}).pseudo];
} UtilisateurConnecte;

/**
 * Server resources shared by the protocol handlers and controller callbacks.
 */
typedef struct {
    Serveur *serveur;
    ComptesStockage stockage;
    Blockchain chaine;
    Controleur *controleur;
    pthread_mutex_t verrou_utilisateurs;
    UtilisateurConnecte utilisateurs[COMPTES_MAX_CONNEXIONS];
} Application;

/**
 * Requests shutdown from the SIGINT or SIGTERM handler so the main thread can stop the server.
 *
 * @param numero signal number supplied by the operating system
 */
static void sur_signal(int numero)
{
    (void)numero;
    serveur_signal_arret();
}

/**
 * Installs the shutdown handlers and ignores SIGPIPE so a closed socket reports a write error.
 *
 * @return 0 on success, or -1 if a signal handler could not be installed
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

/**
 * Connection receiving a card list from persistence.
 */
typedef struct {
    Serveur *serveur;
    Connexion id;
} DestinataireCartes;

/**
 * Serializes a card as a CARD or OK_CARD frame. Rejects text that would break protocol
 * framing.
 *
 * @param trame output buffer of at least TAILLE_TRAME_CARTE bytes
 * @param commande protocol command to put at the start of the frame
 * @param carte card view to serialize
 * @param valeur current recommendation value
 * @return 1 on success, or 0 if the frame is invalid or too long
 */
static int formater_carte(char trame[static TAILLE_TRAME_CARTE], const char *commande,
                         const CarteVue *carte, size_t valeur)
{
    const CarteChamps *champs = &carte->champs;
    const char *image = champs->image_url ? champs->image_url : "";
    const char *credit = champs->credit_image ? champs->credit_image : "";
    const char *statut = carte->statut == ACTIVE ? "ACTIVE" :
                        carte->statut == INACTIVE ? "INACTIVE" : "ARCHIVEE";
    const char *textes[] = {champs->titre, champs->ville, champs->pays,
                           champs->description, image, credit,
                           carte->proprietaire, carte->createur};

    for (size_t i = 0; i < sizeof textes / sizeof textes[0]; i++) {
        if (strpbrk(textes[i], "|\r\n"))
            return 0;
    }

    int taille = snprintf(trame, TAILLE_TRAME_CARTE,
        "%s|%" PRIu64 "|%s|%s|%s|%s|%s|%s|%s|%s|%s|%zu|%s", commande, carte->id,
        champs->titre, champs->ville, champs->pays, champs->description, image,
        credit, carte->proprietaire, carte->createur, statut, valeur,
        carte->verifiee ? "true" : "false");
    return taille >= 0 && (size_t)taille < TAILLE_TRAME_CARTE;
}

/**
 * Formats and sends one card to the connection requesting the list.
 *
 * @param contexte DestinataireCartes containing the server and target connection
 * @param carte borrowed card view supplied by persistence
 * @param valeur current recommendation value
 * @return 1 if the frame was sent, or 0 on failure
 */
static int envoyer_carte(void *contexte, const CarteVue *carte, size_t valeur)
{
    const DestinataireCartes *destinataire = contexte;
    char trame[TAILLE_TRAME_CARTE];

    return formater_carte(trame, "CARD", carte, valeur) &&
           serveur_envoyer(destinataire->serveur, destinataire->id, trame) == 0;
}

/**
 * Output frame populated by the controller before network I/O.
 */
typedef struct {
    const char *commande;
    char texte[TAILLE_TRAME_CARTE];
} TrameCarte;

/**
 * Copies a card view into an outgoing frame while the controller holds its read lock.
 *
 * @param contexte TrameCarte containing the command and output buffer
 * @param carte borrowed card view supplied by the controller
 * @param valeur current recommendation value
 * @return 1 if the frame was formatted, or 0 on failure
 */
static int remplir_trame_carte(void *contexte, const CarteVue *carte, size_t valeur)
{
    TrameCarte *trame = contexte;
    return formater_carte(trame->texte, trame->commande, carte, valeur);
}

/**
 * Broadcasts the current card to authenticated clients after releasing the controller's read
 * lock.
 *
 * @param app running server and controller
 * @param id identifier of the card to broadcast
 */
static void diffuser_carte(Application *app, uint64_t id)
{
    TrameCarte trame = {.commande = "CARD"};
    if (controleur_lire_cartes(app->controleur, id, remplir_trame_carte, &trame))
        serveur_diffuser(app->serveur, trame.texte);
}

/**
 * Passes a CREATE_CARD request to the controller and sends OK_CARD after a successful commit.
 *
 * @param app running server and controller
 * @param id requester's connection identifier
 * @param ligne complete CREATE_CARD request without its line terminator
 */
static void creer_carte(Application *app, Connexion id, const char *ligne)
{
    uint64_t id_carte;
    TrameCarte trame = {.commande = "OK_CARD"};
    CartesResultat resultat = controleur_creer_carte(app->controleur, id, ligne,
                                                     strlen(ligne), &id_carte);

    if (resultat == CARTES_OK &&
        !controleur_lire_cartes(app->controleur, id_carte, remplir_trame_carte, &trame))
        resultat = CARTES_MEMOIRE;

    serveur_envoyer(app->serveur, id, resultat == CARTES_OK ? trame.texte : cartes_erreur(resultat));
    if (resultat == CARTES_OK)
        diffuser_carte(app, id_carte);
}

/**
 * Reads the card projection from PostgreSQL and sends its CARD frames to one client.
 *
 * @param serveur server owning the connection
 * @param id destination connection identifier
 * @return 1 if the list was sent, or 0 on a database or send error
 */
static int lister_cartes(Serveur *serveur, Connexion id)
{
    DestinataireCartes destinataire = {serveur, id};
    return persistance_lister_cartes(envoyer_carte, &destinataire) == PERSISTANCE_OK;
}

/**
 * Formats a USER frame with the account's current value and connection status.
 *
 * @param app application holding the controller and connected-user registry
 * @param pseudo account name with its stored capitalization
 * @param trame output buffer of at least 96 bytes
 * @return 1 on success, or 0 if the account name or value could not be read
 */
static int formater_utilisateur(Application *app, const char *pseudo, char trame[96])
{
    int connecte = 0;
    size_t valeur;

    if (!comptes_pseudo_valide(pseudo) ||
        !controleur_valeur_utilisateur(app->controleur, pseudo, &valeur))
        return 0;
    pthread_mutex_lock(&app->verrou_utilisateurs);
    for (size_t i = 0; i < COMPTES_MAX_CONNEXIONS; i++) {
        if (app->utilisateurs[i].id && strcmp(app->utilisateurs[i].pseudo, pseudo) == 0) {
            connecte = 1;
            break;
        }
    }
    pthread_mutex_unlock(&app->verrou_utilisateurs);
    snprintf(trame, 96, "USER|%s|%zu|%s", pseudo, valeur, connecte ? "true" : "false");
    return 1;
}

/**
 * Broadcasts the given account's current value and presence to authenticated clients.
 *
 * @param app running application
 * @param pseudo account name whose state should be sent
 */
static void diffuser_utilisateur(Application *app, const char *pseudo)
{
    char trame[96];
    if (formater_utilisateur(app, pseudo, trame))
        serveur_diffuser(app->serveur, trame);
}

/**
 * Records an authenticated account in a free slot of the presence registry.
 *
 * @param app application owning the presence registry
 * @param id authenticated connection identifier
 * @param pseudo account name returned by the session manager
 */
static void noter_connexion(Application *app, Connexion id, const char *pseudo)
{
    pthread_mutex_lock(&app->verrou_utilisateurs);
    for (size_t i = 0; i < COMPTES_MAX_CONNEXIONS; i++) {
        if (!app->utilisateurs[i].id) {
            app->utilisateurs[i].id = id;
            strcpy(app->utilisateurs[i].pseudo, pseudo);
            break;
        }
    }
    pthread_mutex_unlock(&app->verrou_utilisateurs);
}

/**
 * Removes a connection from the presence registry and broadcasts the account's updated status.
 *
 * @param contexte application passed to the network callback
 * @param serveur server invoking the callback
 * @param id connection identifier being removed
 */
static void noter_deconnexion(void *contexte, Serveur *serveur, Connexion id)
{
    Application *app = contexte;
    char pseudo[sizeof ((Compte){0}).pseudo] = "";
    (void)serveur;
    pthread_mutex_lock(&app->verrou_utilisateurs);
    for (size_t i = 0; i < COMPTES_MAX_CONNEXIONS; i++) {
        if (app->utilisateurs[i].id == id) {
            strcpy(pseudo, app->utilisateurs[i].pseudo);
            app->utilisateurs[i].id = 0;
            break;
        }
    }
    pthread_mutex_unlock(&app->verrou_utilisateurs);
    if (pseudo[0])
        diffuser_utilisateur(app, pseudo);
}

/**
 * Reads public account names from PostgreSQL and sends their USER frames to the requester.
 *
 * @param app running application and account presence registry
 * @param id destination connection identifier
 * @return 1 if the list was sent, or 0 on a database or send error
 */
static int lister_utilisateurs(Application *app, Connexion id)
{
    const char *info = getenv("SAE_DB_CONNINFO");
    if (!info)
        info = "host=localhost port=5432 dbname=sae_db user=sae301 connect_timeout=5";
    PGconn *db = PQconnectdb(info);
    PGresult *lignes = PQstatus(db) == CONNECTION_OK ?
        PQexec(db, "SELECT pseudo FROM compte ORDER BY lower(pseudo COLLATE \"C\"), pseudo") : NULL;
    PQfinish(db);

    int ok = lignes && PQresultStatus(lignes) == PGRES_TUPLES_OK;
    for (int i = 0; ok && i < PQntuples(lignes); i++) {
        char trame[96];
        ok = formater_utilisateur(app, PQgetvalue(lignes, i, 0), trame) &&
             serveur_envoyer(app->serveur, id, trame) == 0;
    }
    PQclear(lignes);
    return ok;
}

/**
 * Copies the current owner's account name while the controller holds its read lock.
 *
 * @param contexte output buffer large enough for an account name
 * @param carte borrowed card view supplied by the controller
 * @param valeur card value supplied by the callback interface
 * @return 1 after copying the owner's name
 */
static int copier_proprietaire(void *contexte, const CarteVue *carte, size_t valeur)
{
    (void)valeur;
    strcpy(contexte, carte->proprietaire);
    return 1;
}

/**
 * Broadcasts the current value and presence of the account that owns the card.
 *
 * @param app running application
 * @param id identifier of the card whose owner should be updated
 */
static void diffuser_proprietaire(Application *app, uint64_t id)
{
    char pseudo[sizeof ((Compte){0}).pseudo];
    if (controleur_lire_cartes(app->controleur, id, copier_proprietaire, pseudo))
        diffuser_utilisateur(app, pseudo);
}

/**
 * Formats a REC frame for an active or ended recommendation.
 *
 * @param trame output buffer of at least 96 bytes
 * @param pseudo account that made the recommendation
 * @param id identifier of the recommended card
 * @param active nonzero for an active recommendation
 */
static void formater_recommandation(char trame[96], const char *pseudo, uint64_t id, int active)
{
    snprintf(trame, 96, "REC|%s|%" PRIu64 "|%s", pseudo, id, active ? "true" : "false");
}

/**
 * Calculates the number of seconds until a running battle's deadline.
 *
 * @param battle battle snapshot containing the deadline and state
 * @return remaining seconds, or 0 if the battle has ended or the clock is unavailable
 */
static int64_t temps_battle(const BattleVue *battle)
{
    int64_t maintenant = (int64_t)time(NULL);
    return battle->type_fin == BATTLE_EN_COURS && maintenant >= 0 &&
           battle->fin_prevue > maintenant ? battle->fin_prevue - maintenant : 0;
}

/**
 * Formats a BATTLE frame with the current score, remaining time and optional result fields.
 *
 * @param trame output buffer of at least 256 bytes
 * @param battle battle snapshot to serialize
 */
static void formater_battle(char trame[256], const BattleVue *battle)
{
    static const char *const types[] = {"", "ANNULATION", "VICTOIRE", "EGALITE", "TIRAGE_AU_SORT"};
    char gagnante[24] = "", precedente[24] = "";
    if (battle->gagnante)
        snprintf(gagnante, sizeof gagnante, "%" PRIu64, battle->gagnante);
    if (battle->id_battle_precedente)
        snprintf(precedente, sizeof precedente, "%" PRIu64, battle->id_battle_precedente);
    snprintf(trame, 256, "BATTLE|%" PRIu64 "|%" PRIu64 "|%" PRIu64 "|%s|%zu|%zu|%" PRId64
             "|%s|%s|%s|%s", battle->id, battle->carte_a, battle->carte_b, battle->createur,
             battle->votes_a, battle->votes_b, temps_battle(battle),
             battle->type_fin == BATTLE_EN_COURS ? "EN_COURS" : "TERMINEE",
             gagnante, types[battle->type_fin], precedente);
}

/**
 * Broadcasts a battle snapshot to authenticated clients.
 *
 * @param app running application
 * @param battle battle snapshot to broadcast
 */
static void diffuser_battle(Application *app, const BattleVue *battle)
{
    char trame[256];
    formater_battle(trame, battle);
    serveur_diffuser(app->serveur, trame);
}

/**
 * Broadcasts a rematch opened by the controller. An initial battle is broadcast by its request
 * handler.
 *
 * @param contexte application passed to the battle callback
 * @param proprietaire owner name supplied by the controller callback
 * @param id identifier of the battle that was opened
 */
static void publier_relance_battle(void *contexte, const char *proprietaire, uint64_t id)
{
    Application *app = contexte;
    const ControleurModules *modules = controleur_modules(app->controleur);
    BattleVue battle;
    (void)proprietaire;
    /* A request that opens the first battle sends its own acknowledgment first. */
    if (modules && battles_lire(modules->battles, id, &battle) && battle.id_battle_precedente)
        diffuser_battle(app, &battle);
}

/**
 * Broadcasts the battle result, followed by recommendation transfers and affected card and
 * user values.
 *
 * @param contexte application passed to the battle callback
 * @param battle closed battle and its outcome
 * @param transferts borrowed array of affected recommendations
 * @param nombre number of entries in transferts
 */
static void publier_fin_battle(void *contexte, const BattleVue *battle,
                               const RecommandationTransfert *transferts, size_t nombre)
{
    Application *app = contexte;
    char trame[256];
    diffuser_battle(app, battle);
    if (!battle->gagnante)
        return;

    uint64_t perdante = battle->gagnante == battle->carte_a ? battle->carte_b : battle->carte_a;
    for (size_t i = 0; i < nombre; i++) {
        formater_recommandation(trame, transferts[i].auteur, perdante, 0);
        serveur_diffuser(app->serveur, trame);
    }
    for (size_t i = 0; i < nombre; i++) {
        if (transferts[i].transferee) {
            formater_recommandation(trame, transferts[i].auteur, battle->gagnante, 1);
            serveur_diffuser(app->serveur, trame);
        }
    }
    diffuser_carte(app, perdante);
    diffuser_carte(app, battle->gagnante);
    diffuser_proprietaire(app, perdante);
    diffuser_proprietaire(app, battle->gagnante);
}

/**
 * Card and battle actions recognized by the protocol dispatcher.
 */
typedef enum {
    COMMANDE_INCONNUE, RECOMMEND, REPUDIATE, START_BATTLE, VOTE_BATTLE,
    LEGITIMATE, CLAIM, AUTHENTICATE, DEACTIVATE, ACTIVATE
} CommandeCarte;

/**
 * Matches a command name to an action handled by the card and battle controllers.
 *
 * @param ligne request beginning with the command name
 * @param longueur number of bytes in the command name
 * @return matching command, or COMMANDE_INCONNUE
 */
static CommandeCarte commande_carte(const char *ligne, size_t longueur)
{
    static const char *const noms[] = {
        "", "RECOMMEND", "REPUDIATE", "START_BATTLE", "VOTE_BATTLE",
        "LEGITIMATE", "CLAIM", "AUTHENTICATE", "DEACTIVATE", "ACTIVATE"
    };
    for (size_t i = 1; i < sizeof noms / sizeof noms[0]; i++) {
        if (longueur == strlen(noms[i]) && strncmp(ligne, noms[i], longueur) == 0)
            return (CommandeCarte)i;
    }
    return COMMANDE_INCONNUE;
}

/**
 * Parses a pipe-prefixed positive decimal identifier and advances the cursor to the next
 * separator or end.
 *
 * @param champ cursor currently pointing at the expected separator
 * @param id output identifier on success
 * @return 1 on success, or 0 for a missing, invalid or overflowing identifier
 */
static int lire_id(const char **champ, uint64_t *id)
{
    const char *p = *champ;
    uint64_t valeur = 0;
    if (*p != '|' || *++p < '0' || *p > '9')
        return 0;
    for (; *p >= '0' && *p <= '9'; p++) {
        unsigned chiffre = (unsigned)(*p - '0');
        if (valeur > (UINT64_MAX - chiffre) / 10)
            return 0;
        valeur = valeur * 10 + chiffre;
    }
    *champ = p;
    *id = valeur;
    return valeur != 0;
}

/**
 * Dispatches a recommendation or repudiation, then sends the result and broadcasts updated
 * values.
 *
 * @param app running application
 * @param recommandations recommendation controller
 * @param id requester's connection identifier
 * @param pseudo authenticated requester's account name
 * @param carte_id identifier of the requested card
 * @param carte target card, or NULL if it does not exist
 * @param recommander nonzero to recommend and zero to repudiate
 */
static void traiter_recommandation(Application *app, Recommandations *recommandations,
                                   Connexion id, const char *pseudo, uint64_t carte_id,
                                   Carte *carte, int recommander)
{
    RecommandationsResultat resultat = recommandations_traiter(recommandations, id, carte,
                                                                recommander ? RECOMMANDER : REPUDIER);
    if (resultat != RECOMMANDATIONS_OK) {
        serveur_envoyer(app->serveur, id, recommandations_erreur(resultat));
        return;
    }
    char trame[96];
    snprintf(trame, sizeof trame, "%s|%" PRIu64 "|%zu",
             recommander ? "OK_RECOMMEND" : "OK_REPUDIATE", carte_id,
             recommandations_actives(recommandations, carte_id));
    serveur_envoyer(app->serveur, id, trame);
    formater_recommandation(trame, pseudo, carte_id, recommander);
    serveur_diffuser(app->serveur, trame);
    diffuser_carte(app, carte_id);
    diffuser_proprietaire(app, carte_id);
}

/**
 * Dispatches a legitimation, ownership claim or authentication and publishes the committed
 * action.
 *
 * @param app running application
 * @param legitimations legitimation controller
 * @param id requester's connection identifier
 * @param pseudo authenticated requester's account name
 * @param carte_id identifier of the requested card
 * @param carte target card, or NULL if it does not exist
 * @param commande legitimation, claim or authentication command
 */
static void traiter_legitimation(Application *app, Legitimations *legitimations,
                                 Connexion id, const char *pseudo, uint64_t carte_id,
                                 Carte *carte, CommandeCarte commande)
{
    char reponse[128], ancien[sizeof ((Compte){0}).pseudo] = "", sceau[TAILLE_HASH + 1];
    const char *type;
    LegitimationsResultat resultat;
    if (commande == LEGITIMATE) {
        type = "LEGITIMATION";
        resultat = legitimations_legitimer(legitimations, id, carte);
        snprintf(reponse, sizeof reponse, "OK_LEGITIMATE|%" PRIu64, carte_id);
    } else if (commande == CLAIM) {
        type = "REVENDICATION";
        controleur_lire_cartes(app->controleur, carte_id, copier_proprietaire, ancien);
        resultat = legitimations_revendiquer(legitimations, id, carte);
        snprintf(reponse, sizeof reponse, "OK_CLAIM|%" PRIu64 "|%s", carte_id, pseudo);
    } else {
        type = "AUTHENTIFICATION";
        resultat = legitimations_authentifier(legitimations, id, carte, sceau);
        if (resultat == LEGITIMATIONS_OK)
            snprintf(reponse, sizeof reponse, "OK_AUTHENTICATE|%" PRIu64 "|%s", carte_id, sceau);
    }
    if (resultat != LEGITIMATIONS_OK) {
        serveur_envoyer(app->serveur, id, legitimations_erreur(resultat));
        return;
    }
    serveur_envoyer(app->serveur, id, reponse);
    snprintf(reponse, sizeof reponse, "ACTION|%s|%s|%" PRIu64, type, pseudo, carte_id);
    serveur_diffuser(app->serveur, reponse);
    if (commande != LEGITIMATE)
        diffuser_carte(app, carte_id);
    if (commande == CLAIM) {
        if (ancien[0])
            diffuser_utilisateur(app, ancien);
        diffuser_proprietaire(app, carte_id);
    }
}

/**
 * Dispatches a card activation or deactivation and broadcasts the card after success.
 *
 * @param app running application
 * @param inactivations card status controller
 * @param id requester's connection identifier
 * @param carte_id identifier of the requested card
 * @param carte target card, or NULL if it does not exist
 * @param activer nonzero to activate and zero to deactivate
 */
static void traiter_statut(Application *app, Inactivations *inactivations,
                           Connexion id, uint64_t carte_id, Carte *carte, int activer)
{
    InactivationsResultat resultat = activer ? inactivations_reactiver(inactivations, id, carte) :
                                             inactivations_desactiver(inactivations, id, carte);
    if (resultat != INACTIVATIONS_OK) {
        serveur_envoyer(app->serveur, id, inactivations_erreur(resultat));
        return;
    }
    char trame[48];
    snprintf(trame, sizeof trame, "%s|%" PRIu64, activer ? "OK_ACTIVATE" : "OK_DEACTIVATE", carte_id);
    serveur_envoyer(app->serveur, id, trame);
    diffuser_carte(app, carte_id);
}

/**
 * Opens a battle or records a vote, sends the acknowledgment and broadcasts the resulting
 * battle state.
 *
 * @param app running application
 * @param battles battle controller
 * @param id requester's connection identifier
 * @param premier first card identifier on creation, or battle identifier for a vote
 * @param second second card identifier on creation, or voted card identifier
 * @param lancer nonzero to open a battle and zero to vote
 */
static void traiter_battle(Application *app, Battles *battles, Connexion id,
                           uint64_t premier, uint64_t second, int lancer)
{
    uint64_t battle_id = premier;
    BattlesResultat resultat;
    if (lancer) {
        Carte *a = controleur_carte(app->controleur, premier);
        Carte *b = controleur_carte(app->controleur, second);
        resultat = battles_lancer_detail(battles, id, a, b, &battle_id);
    } else {
        resultat = battles_voter_detail(battles, id, premier, second);
    }
    BattleVue battle;
    if (resultat == BATTLES_OK && !battles_lire(battles, battle_id, &battle))
        resultat = BATTLES_ABSENTE;
    if (resultat != BATTLES_OK) {
        serveur_envoyer(app->serveur, id, battles_erreur(resultat));
        return;
    }
    char reponse[128];
    if (lancer)
        snprintf(reponse, sizeof reponse, "OK_BATTLE|%" PRIu64 "|%" PRIu64 "|%" PRIu64 "|%" PRId64,
                 battle.id, battle.carte_a, battle.carte_b, temps_battle(&battle));
    else
        snprintf(reponse, sizeof reponse, "OK_VOTE|%" PRIu64 "|%zu|%zu", battle.id,
                 battle.votes_a, battle.votes_b);
    serveur_envoyer(app->serveur, id, reponse);
    diffuser_battle(app, &battle);
}

/**
 * Validates numeric arguments and the client session before calling the appropriate action
 * controller.
 *
 * @param app running application
 * @param id requester's connection identifier
 * @param commande recognized card or battle action
 * @param champs request suffix starting at the first argument separator
 */
static void traiter_commande_carte(Application *app, Connexion id, CommandeCarte commande,
                                  const char *champs)
{
    uint64_t premier, second = 0;
    char pseudo[sizeof ((Compte){0}).pseudo];
    int battle = commande == START_BATTLE || commande == VOTE_BATTLE;
    if (!lire_id(&champs, &premier) || (battle && !lire_id(&champs, &second)) || *champs) {
        serveur_envoyer(app->serveur, id, SERVEUR_ERREUR_SYNTAXE);
        return;
    }
    if (!comptes_session(serveur_comptes(app->serveur), id, pseudo)) {
        serveur_envoyer(app->serveur, id, comptes_erreur(COMPTES_CONNEXION_INCONNUE));
        return;
    }
    const ControleurModules *modules = controleur_modules(app->controleur);
    if (battle) {
        traiter_battle(app, modules->battles, id, premier, second, commande == START_BATTLE);
        return;
    }
    Carte *carte = controleur_carte(app->controleur, premier);
    if (commande == RECOMMEND || commande == REPUDIATE)
        traiter_recommandation(app, modules->recommandations, id, pseudo, premier, carte,
                               commande == RECOMMEND);
    else if (commande == DEACTIVATE || commande == ACTIVATE)
        traiter_statut(app, modules->inactivations, id, premier, carte, commande == ACTIVATE);
    else
        traiter_legitimation(app, modules->legitimations, id, pseudo, premier, carte, commande);
}

/**
 * Sends the cards, recommendations, battles, the client's votes and action history before
 * CONTEXT_END.
 *
 * @param app running application and its controllers
 * @param id destination connection identifier
 * @param pseudo authenticated requester whose votes should be included
 * @return 1 if all frames were sent, or 0 on a read, allocation or send error
 */
static int envoyer_contexte(Application *app, Connexion id, const char *pseudo)
{
    const ControleurModules *modules = controleur_modules(app->controleur);
    size_t nb_rec = recommandations_lister(modules->recommandations, NULL, 0);
    size_t nb_battles = battles_lister(modules->battles, NULL, 0);
    size_t nb_votes = battles_lister_votes(modules->battles, pseudo, NULL, 0);
    RecommandationVue *recs = nb_rec ? calloc(nb_rec, sizeof *recs) : NULL;
    BattleVue *battles = nb_battles ? calloc(nb_battles, sizeof *battles) : NULL;
    BattleVoteVue *votes = nb_votes ? calloc(nb_votes, sizeof *votes) : NULL;
    int ok = (!nb_rec || recs) && (!nb_battles || battles) && (!nb_votes || votes);

    if (ok) {
        /* Bound each copy by its capacity. New events can also arrive as live pushes. */
        size_t recs_lues = recommandations_lister(modules->recommandations, recs, nb_rec);
        size_t battles_lues = battles_lister(modules->battles, battles, nb_battles);
        size_t votes_lus = battles_lister_votes(modules->battles, pseudo, votes, nb_votes);
        char trame[256];
        ok = lister_cartes(app->serveur, id);
        for (size_t i = 0; ok && i < nb_rec && i < recs_lues; i++) {
            formater_recommandation(trame, recs[i].auteur, recs[i].carte_id, recs[i].active);
            ok = serveur_envoyer(app->serveur, id, trame) == 0;
        }
        for (size_t i = 0; ok && i < nb_battles && i < battles_lues; i++) {
            formater_battle(trame, &battles[i]);
            ok = serveur_envoyer(app->serveur, id, trame) == 0;
        }
        for (size_t i = 0; ok && i < nb_votes && i < votes_lus; i++) {
            snprintf(trame, sizeof trame, "VOTE|%" PRIu64 "|%" PRIu64,
                     votes[i].id_battle, votes[i].id_carte);
            ok = serveur_envoyer(app->serveur, id, trame) == 0;
        }
        static const char *const types[] = {"LEGITIMATION", "REVENDICATION", "AUTHENTIFICATION"};
        LegitimationVue action;
        for (size_t i = 0; ok && legitimations_lire(modules->legitimations, i, &action); i++) {
            snprintf(trame, sizeof trame, "ACTION|%s|%s|%" PRIu64,
                     types[action.type], action.auteur, action.carte_id);
            ok = serveur_envoyer(app->serveur, id, trame) == 0;
        }
        if (ok)
            ok = serveur_envoyer(app->serveur, id, "CONTEXT_END") == 0;
    }

    free(votes);
    free(battles);
    free(recs);
    return ok;
}

/**
 * Checks that a read command has no arguments and sends the requested data to an authenticated
 * client.
 *
 * @param app running application
 * @param id requester's connection identifier
 * @param ligne request suffix immediately after the command name
 * @param contexte nonzero to send the dashboard context
 * @param utilisateurs nonzero to list users when context was not requested
 */
static void traiter_lecture(Application *app, Connexion id, const char *ligne,
                            int contexte, int utilisateurs)
{
    char pseudo[sizeof ((Compte){0}).pseudo];
    if (*ligne) {
        serveur_envoyer(app->serveur, id, SERVEUR_ERREUR_SYNTAXE);
        return;
    }
    if (!comptes_session(serveur_comptes(app->serveur), id, pseudo)) {
        serveur_envoyer(app->serveur, id, comptes_erreur(COMPTES_CONNEXION_INCONNUE));
        return;
    }
    int ok = contexte ? envoyer_contexte(app, id, pseudo) :
             utilisateurs ? lister_utilisateurs(app, id) : lister_cartes(app->serveur, id);
    if (!ok)
        serveur_envoyer(app->serveur, id, comptes_erreur(COMPTES_STOCKAGE));
}

/**
 * Dispatches one TCP request and maps protocol or controller failures to error frames.
 *
 * @param contexte running application passed to the network callback
 * @param serveur server receiving the request
 * @param id requester's connection identifier
 * @param ligne complete request without its line terminator
 */
static void traiter_requete(void *contexte, Serveur *serveur, Connexion id, const char *ligne)
{
    Application *app = contexte;
    Comptes *sessions = serveur_comptes(serveur);
    size_t longueur = strcspn(ligne, "|");
    int inscription = longueur == sizeof "REGISTER" - 1 &&
                     strncmp(ligne, "REGISTER", longueur) == 0;
    int connexion = longueur == sizeof "LOGIN" - 1 &&
                   strncmp(ligne, "LOGIN", longueur) == 0;
    int contexte_demande = longueur == sizeof "GET_CONTEXT" - 1 &&
                           strncmp(ligne, "GET_CONTEXT", longueur) == 0;
    int utilisateurs = longueur == sizeof "LIST_USERS" - 1 &&
                       strncmp(ligne, "LIST_USERS", longueur) == 0;
    CommandeCarte commande = commande_carte(ligne, longueur);
    const char *debut, *separateur;
    char pseudo[sizeof ((Compte){0}).pseudo];
    char reponse[sizeof "OK_REGISTER|" + sizeof pseudo - 1];
    ComptesResultat resultat;

    if (longueur == sizeof "CREATE_CARD" - 1 && strncmp(ligne, "CREATE_CARD", longueur) == 0) {
        creer_carte(app, id, ligne);
        return;
    }

    if (contexte_demande || utilisateurs ||
        (longueur == sizeof "LIST_CARDS" - 1 && strncmp(ligne, "LIST_CARDS", longueur) == 0)) {
        traiter_lecture(app, id, ligne + longueur, contexte_demande, utilisateurs);
        return;
    }
    if (commande != COMMANDE_INCONNUE) {
        traiter_commande_carte(app, id, commande, ligne + longueur);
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
        resultat = comptes_inscrire(app->stockage, pseudo, separateur + 1);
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
        size_t valeur;
        if (!comptes_session(sessions, id, pseudo))
            return;
        noter_connexion(app, id, pseudo);
        if (!controleur_valeur_utilisateur(app->controleur, pseudo, &valeur)) {
            serveur_envoyer(serveur, id, comptes_erreur(COMPTES_STOCKAGE));
            return;
        }
        snprintf(reponse, sizeof reponse, "OK_LOGIN|%s|%zu", pseudo, valeur);
    }
    serveur_envoyer(serveur, id, reponse);
    diffuser_utilisateur(app, pseudo);
}

/**
 * Mines and durably commits an action while the controller holds the chain lock, then appends
 * the block in memory.
 *
 * @param contexte application owning the blockchain
 * @param action NUL-terminated action payload
 * @param taille payload length in bytes excluding the terminator
 * @param hash output buffer for the committed block hash and its terminator
 * @return 1 after the block is committed and appended, or 0 on failure
 */
static int enregistrer_bloc(void *contexte, const char *action, size_t taille,
                           char hash[TAILLE_HASH + 1])
{
    Application *app = contexte;
    time_t maintenant = time(NULL);
    if (maintenant == (time_t)-1 || strlen(action) != taille)
        return 0;
    Bloc *bloc = bc_creer_bloc(&app->chaine, action, (int64_t)maintenant);
    if (!bloc)
        return 0;
    if (persistance_sauvegarder_bloc(bloc) != PERSISTANCE_OK) {
        free(bloc);
        return 0;
    }
    if (bc_ajouter_bloc(&app->chaine, bloc) != 0) {
        fprintf(stderr, "Bloc persiste mais non ajoute en memoire. Arret du serveur.\n");
        serveur_arreter(app->serveur);
        free(bloc);
        return 0;
    }
    memcpy(hash, bloc->hash, sizeof bloc->hash);
    return 1;
}

/**
 * Loads or initializes the chain, verifies its blocks and replays the actions in order before
 * starting the controller.
 *
 * @param app application receiving the verified chain and ready controller
 * @return 1 if the controller is ready, or 0 on initialization, verification or replay failure
 */
static int restaurer_application(Application *app)
{
    int nombre = persistance_charger_chaine(&app->chaine);
    if (nombre == PERSISTANCE_ERREUR)
        return 0;
    if (nombre == 0 &&
        (bc_initialiser(&app->chaine, BC_DIFFICULTE_DEFAUT) != 0 ||
         persistance_sauvegarder_bloc(app->chaine.premier) != PERSISTANCE_OK))
        return 0;

    ResultatVerif verification = bc_verifier(&app->chaine);
    if (!verification.valide) {
        fprintf(stderr, "Blockchain invalide au bloc %" PRId64 " : %s\n",
                verification.id_invalide, verification.raison);
        return 0;
    }
    /* Verification guarantees GENESIS|SERVEUR|difficulty with a valid numeric suffix. */
    const char *difficulte = strrchr(app->chaine.premier->data, '|') + 1;
    app->chaine.difficulte = (int)strtol(difficulte, NULL, 10);

    ControleurServices services = {
        .contexte = app, .enregistrer = enregistrer_bloc,
        .informer = publier_relance_battle, .informer_fin = publier_fin_battle
    };
    app->controleur = controleur_creer(serveur_comptes(app->serveur), services);
    if (!app->controleur)
        return 0;
    for (const Bloc *bloc = app->chaine.premier->suivant; bloc; bloc = bloc->suivant) {
        if (!controleur_rejouer(app->controleur, bloc->data, bloc->hash)) {
            fprintf(stderr, "Rejeu impossible au bloc %" PRId64 "\n", bloc->id_bloc);
            return 0;
        }
    }
    return controleur_demarrer(app->controleur);
}

/**
 * Reads the optional listening port and IPv4 address into the server configuration.
 *
 * @param argc number of command-line arguments
 * @param argv command-line argument array
 * @param config server configuration receiving the port and address
 * @return 0 on success, or -1 if the supplied port is invalid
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

/**
 * Initializes persistence and the controller, runs the server and releases its resources after
 * shutdown.
 *
 * @param argc number of command-line arguments
 * @param argv command-line argument array containing the optional port and IPv4 address
 * @return 0 after a clean shutdown, or 1 on startup or runtime failure
 */
int main(int argc, char **argv)
{
    ServeurConfig config = {0};
    Console console = {0};
    Application app = {0};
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
    if (pthread_mutex_init(&app.verrou_utilisateurs, NULL) != 0) {
        persistance_fermer();
        return 1;
    }
    config.stockage = persistance_stockage_comptes();
    app.stockage = config.stockage;
    config.contexte = &app;
    config.traiter = traiter_requete;
    config.deconnexion = noter_deconnexion;
    if ((serveur = serveur_creer(&config)) == NULL) {
        fprintf(stderr, "Demarrage du serveur impossible.\n");
        pthread_mutex_destroy(&app.verrou_utilisateurs);
        persistance_fermer();
        return 1;
    }
    app.serveur = serveur;
    if (!restaurer_application(&app)) {
        fprintf(stderr, "Restauration de la blockchain impossible.\n");
        controleur_detruire(app.controleur);
        bc_liberer(&app.chaine);
        serveur_detruire(serveur);
        pthread_mutex_destroy(&app.verrou_utilisateurs);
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
    controleur_detruire(app.controleur);
    bc_liberer(&app.chaine);
    serveur_detruire(serveur);
    pthread_mutex_destroy(&app.verrou_utilisateurs);
    persistance_fermer();
    printf("Serveur arrete, ressources liberees.\n");
    return resultat == 0 ? 0 : 1;
}
