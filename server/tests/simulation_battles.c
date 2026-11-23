#include "scenarios.h"
#include <time.h>

/* Display a battle-controller result for the terminal user. */
static void resultat(BattlesResultat r)
{
    static const char *const textes[] = {
        "OK", "Donnees invalides (battle ou carte absente, carte hors battle)",
        "ERROR|401|Connexion requise",
        "Action interdite : lancement reserve a un proprietaire ; vote interdit aux proprietaires",
        "Conflit : cartes incompatibles/deja engagees ou vote deja enregistre",
        BATTLES_ERREUR_TERMINEE, "Echec stockage (journal plein)", "Memoire insuffisante", "Echec tirage"
    };
    puts(textes[r]);
}

/* Display a legitimacy-controller result for the terminal user. */
static void resultat_legitimation(LegitimationsResultat r)
{
    static const char *const messages[] = {
        "OK", "Donnees invalides", "Connexion requise", "Carte absente",
        "Non legitime pour cette carte", "Carte non active", "Carte archivee",
        "Deja legitime", "Legitime pour une autre ville", "Deja proprietaire",
        "Battle deja en cours", "Deja authentifiee", "Echec stockage", "Memoire insuffisante"
    };
    puts(messages[r]);
}

/* Show current card ownership, values, badges and battle reservations. */
static void afficher_cartes(Simulation *s)
{
    size_t i;
    puts("ID | Ville | Pays | Proprietaire | Statut | Valeur | Verifiee | En battle");
    CRYPTO_THREAD_read_lock(s->verrou);
    for (i = 0; i < s->nombre_cartes; ++i) {
        CarteVue v = carte_lire(s->cartes[i]);
        size_t valeur = 0;
        valeurs_calculer_carte(s->recommandations, s->cartes[i], &valeur);
        printf("%" PRIu64 " | %s | %s | %s | %s | %zu | %s | %s\n", v.id, v.champs.ville,
            v.champs.pays, v.proprietaire, carte_nom_statut(v.statut), valeur,
            v.verifiee ? "oui" : "non", carte_en_battle(s->cartes[i]) ? "oui" : "non");
    }
    CRYPTO_THREAD_unlock(s->verrou);
}

/* Show all battles or the current owner context without changing state. */
static void afficher_battles(Simulation *s, int contexte)
{
    static const char *const fins[] = {"EN_COURS", "ANNULATION", "VICTOIRE", "EGALITE", "TIRAGE_AU_SORT"};
    uint64_t id;
    int trouve = 0;
    for (id = 1; id <= MAX_BLOCS; ++id) {
        BattleVue v;
        if (!battles_lire(s->battles, id, &v)) continue;
        if (contexte && (v.type_fin != BATTLE_EN_COURS ||
            (connexion(s, carte_lire(carte(s, v.carte_a)).proprietaire) != s->utilisateur &&
             connexion(s, carte_lire(carte(s, v.carte_b)).proprietaire) != s->utilisateur))) continue;
        trouve = 1;
        printf("Battle %" PRIu64 " : cartes %" PRIu64 " / %" PRIu64 " | %s | votes %zu/%zu"
            " | fin=%" PRId64 " (reste %" PRId64 "s) | egalites=%zu/%u | precedente=%" PRIu64,
            id, v.carte_a, v.carte_b, fins[v.type_fin], v.votes_a, v.votes_b, v.fin_prevue,
            v.type_fin == BATTLE_EN_COURS && v.fin_prevue > s->heure ? v.fin_prevue - s->heure : 0,
            v.egalites, v.limite_egalites, v.id_battle_precedente);
        if (v.gagnante) printf(" | gagnante=%" PRIu64, v.gagnante);
        putchar('\n');
    }
    if (!trouve) puts(contexte ? "Aucune battle en cours pour cet utilisateur." : "Aucune battle.");
}

/* List accounts and their current ownership-based values. */
static void afficher_utilisateurs(Simulation *s)
{
    size_t i;
    puts("Pseudo | Valeur des cartes possedees");
    for (i = 0; i < s->nombre_comptes; ++i)
        printf("%s | %zu\n", s->comptes[i].pseudo, valeur_utilisateur(s, s->comptes[i].pseudo));
}

/* List legitimacy history, optionally restricted to the selected user. */
static void afficher_actions(Simulation *s, int seulement_legitimations)
{
    static const char *const types[] = {"LEGITIMATION", "REVENDICATION", "AUTHENTIFICATION"};
    LegitimationVue action;
    size_t i;
    int trouve = 0;
    char pseudo[33];
    if (seulement_legitimations && !comptes_session((Comptes *)s, s->utilisateur, pseudo)) {
        puts("Connexion requise."); return;
    }
    for (i = 0; legitimations_lire(s->legitimations, i, &action); ++i) {
        CarteVue v = carte_lire(carte(s, action.carte_id));
        if (seulement_legitimations &&
            (action.type != LEGITIMATION || strcmp(action.auteur, pseudo))) continue;
        trouve = 1;
        printf("%s | %s | carte %" PRIu64 " | %s / %s | %s\n",
            types[action.type], action.auteur, action.carte_id, v.champs.ville,
            v.champs.pays, carte_nom_statut(v.statut));
        if (seulement_legitimations)
            puts(v.statut == ARCHIVEE ? "  Historique : ne compte plus pour la limite d'une ville." :
                "  Compte pour la limite d'une ville.");
        else printf("  Hash du journal simule : %s\n", action.hash);
    }
    if (!trouve) puts("Aucune action correspondante.");
}

/* Print available terminal commands and representative manual scenarios. */
static void aide(void)
{
    puts("\nCommandes :\n"
        "  inscrire pseudo motdepasse       : creer un compte en memoire\n"
        "  connecter pseudo [motdepasse]    : verifier le mot de passe et choisir l'utilisateur\n"
        "  utilisateurs                    : comptes et valeur de chacun\n"
        "  deconnecter                     : aucune session selectionnee\n"
        "  cartes                          : etat, valeurs et badges\n"
        "  creer titre|ville|pays|description|image_url|credit : creer une carte\n"
        "  detail 1                        : lire les donnees immuables d'une carte\n"
        "  lancer 1 2                      : engager deux cartes\n"
        "  voter 1 2                       : voter battle 1, carte 2\n"
        "  battles                         : afficher toutes les battles\n"
        "  avancer 60                      : avancer l'heure de 60s et appliquer les fins\n"
        "  redemarrer 120                  : simuler 120s d'arret puis rejouer le journal\n"
        "  recommander 1 / repudier 1      : agir sur une recommandation\n"
        "  legitimer 1                     : se declarer porteur de cette ville\n"
        "  revendiquer 1                   : devenir proprietaire si legitime\n"
        "  authentifier 1                  : ajouter le badge et afficher le sceau\n"
        "  legitimations                   : legitimites de l'utilisateur courant\n"
        "  actions                         : historique des trois actions et hashes\n"
        "  stockage panne / stockage ok    : simuler une panne ou une reprise du stockage\n"
        "  blocs                           : journal en memoire avec hashes simules\n"
        "  scenarios                       : lancer les scenarios RM-01 a RM-21\n"
        "  aide / quitter\n\n"
        "Essai : connecter alice -> lancer 1 2 -> connecter chloe -> voter 1 1\n"
        "        -> avancer 60 -> cartes -> redemarrer 0 -> cartes\n"
        "Egalite : Chloe vote carte 1, David vote carte 2, avancer 60.\n"
        "Recommencer avec le NOUVEL identifiant pour chaque relance.\n"
        "Erreurs a essayer : cartes 1/3 (meme proprietaire), 1/4 (pays),\n"
        "1/5 (inactive), vote par Alice/Bruno, double vote, vote apres fin.\n");
    puts("Comptes de depart : alice, bruno, chloe, david ; mot de passe : motdepasse.\n"
        "Exemple sans image : creer Mon titre|Nice|France|Ma description||\n"
        "Les commandes d'inscription/connexion acceptent un mot de passe sans espaces.\n"
        "Porteur : connecter bruno -> legitimer 1 -> authentifier 1 -> revendiquer 1\n"
        "          -> legitimations -> actions -> redemarrer 0 -> cartes\n"
        "La carte 5 INACTIVE est une fixture ; le controleur RM-22 n'est pas implemente.\n"
        "RM-08 : sockets, capacite et expiration non testables (module reseau absent).\n");
}

/* Show immutable data and current ownership for one card. */
static void afficher_detail(Simulation *s, uint64_t id)
{
    Carte *c = carte(s, id);
    CarteVue v;
    if (!c) { puts("Carte absente."); return; }
    v = carte_lire(c);
    printf("Carte %" PRIu64 " : %s\nVille : %s\nPays : %s\nDescription : %s\n"
        "Image : %s\nCredit : %s\nCreateur : %s\nProprietaire : %s\nStatut : %s\n",
        v.id, v.champs.titre, v.champs.ville, v.champs.pays, v.champs.description,
        v.champs.image_url, v.champs.credit_image, v.createur, v.proprietaire, carte_nom_statut(v.statut));
}

/* Handle display-only commands; return zero for an unknown command. */
static int commande_affichage(Simulation *s, const char *commande)
{
    if (!strcmp(commande, "aide")) aide();
    else if (!strcmp(commande, "cartes")) afficher_cartes(s);
    else if (!strcmp(commande, "utilisateurs")) afficher_utilisateurs(s);
    else if (!strcmp(commande, "legitimations")) afficher_actions(s, 1);
    else if (!strcmp(commande, "actions")) afficher_actions(s, 0);
    else if (!strcmp(commande, "battles")) afficher_battles(s, 0);
    else if (!strcmp(commande, "blocs")) {
        size_t i;
        for (i = 0; i < s->nombre; ++i)
            printf("%zu : %s\n  Hash simule : %s\n", i + 1, s->journal[i].texte, s->journal[i].hash);
    } else return 0;
    return 1;
}

/* Preserve spaces and empty optional fields in a card-creation command. */
static void commande_creation(Simulation *s, const char *ligne)
{
    char creation[CARTES_ACTION_MAX + 32];
    CartesResultat r;
    if (!strncmp(ligne, "creer ", 6)) {
        if (strlen(ligne + 6) > CARTES_ACTION_MAX - 12) {
            puts("Creation refusee : commande trop longue."); return;
        }
        strcpy(creation, "CREATE_CARD|"); strcat(creation, ligne + 6);
    } else strcpy(creation, ligne);
    r = creer(s, creation);
    if (r == CARTES_OK) printf("OK : carte %" PRIu64 " creee.\n", s->compteur.prochain_id - 1);
    else printf("Creation refusee : code %d%s\n", (int)r,
        r == CARTES_INVALIDES ? " (champs, UTF-8, image/credit ou taille serialisee)" : "");
}

/* Handle account commands using the existing password checks and session double. */
static int commande_compte(Simulation *s, const char *commande, int n,
    const char *arg1, const char *arg2)
{
    if (n == 1 && !strcmp(commande, "deconnecter")) s->utilisateur = 0;
    else if (n == 3 && !strcmp(commande, "inscrire")) {
        ComptesResultat r = inscrire(s, arg1, arg2);
        puts(r == COMPTES_OK ? "Inscription acceptee (hors journal metier)." :
            r == COMPTES_DOUBLON ? "Inscription refusee : pseudo deja utilise." :
            r == COMPTES_INVALIDES ? "Inscription refusee : pseudo ou mot de passe invalide." :
            "Echec inscription (stockage en memoire ou hachage).");
    } else if ((n == 2 || n == 3) && !strcmp(commande, "connecter")) {
        Connexion c = connexion(s, arg1);
        if (!c || !comptes_verifier(&s->comptes[c - 1], n == 3 ? arg2 : "motdepasse"))
            puts("Connexion refusee : identifiants invalides.");
        else { s->utilisateur = c; afficher_battles(s, 1); }
    } else return 0;
    return 1;
}

/* Run one of the three legitimacy actions and show its result or seal. */
static void commande_legitimation(Simulation *s, const char *commande, uint64_t id)
{
    LegitimationsResultat r;
    char sceau[65] = "";
    if (!strcmp(commande, "legitimer"))
        r = legitimations_legitimer(s->legitimations, s->utilisateur, carte(s, id));
    else if (!strcmp(commande, "revendiquer"))
        r = legitimations_revendiquer(s->legitimations, s->utilisateur, carte(s, id));
    else r = legitimations_authentifier(s->legitimations, s->utilisateur, carte(s, id), sceau);
    resultat_legitimation(r);
    if (*sceau) printf("Sceau d'authenticite (journal simule) : %s\n", sceau);
}

/* Dispatch one terminal command; return zero when the session must end. */
static int executer_commande(Simulation *s, const char *ligne, int *succes)
{
    char commande[32], arg1[261] = "", arg2[261] = "", extra[2];
    uint64_t x = 0, y = 0;
    int n;
    if (!strncmp(ligne, "creer ", 6) || !strncmp(ligne, "CREATE_CARD|", 12)) {
        commande_creation(s, ligne); return 1;
    }
    n = sscanf(ligne, "%31s %260s %260s %1s", commande, arg1, arg2, extra);
    if (n < 1) return 1;
    if (n == 1 && !strcmp(commande, "quitter")) return 0;
    if (n == 1 && commande_affichage(s, commande)) return 1;
    if (commande_compte(s, commande, n, arg1, arg2)) return 1;
    if (n == 1 && !strcmp(commande, "scenarios")) {
        if (!scenarios()) *succes = 0;
    } else if (n == 2 && !strcmp(commande, "stockage") &&
            (!strcmp(arg1, "panne") || !strcmp(arg1, "ok"))) {
        s->echec_stockage = !strcmp(arg1, "panne");
        puts(s->echec_stockage ? "Stockage simule indisponible : les ecritures seront refusees." :
            "Stockage simule retabli.");
        if (!s->echec_stockage) resultat(battles_expirer(s->battles));
    } else if (n == 2 && !strcmp(commande, "detail") && nombre(arg1, &x)) afficher_detail(s, x);
    else if (n == 3 && !strcmp(commande, "lancer") && nombre(arg1, &x) && nombre(arg2, &y)) {
        uint64_t id = 0;
        resultat(battles_lancer(s->battles, s->utilisateur, carte(s, x), carte(s, y), &id));
        if (id) printf("Battle creee : %" PRIu64 "\n", id);
    } else if (n == 3 && !strcmp(commande, "voter") && nombre(arg1, &x) && nombre(arg2, &y))
        resultat(battles_voter(s->battles, s->utilisateur, x, y));
    else if (n == 2 && nombre(arg1, &x) && (!strcmp(commande, "legitimer") ||
            !strcmp(commande, "revendiquer") || !strcmp(commande, "authentifier")))
        commande_legitimation(s, commande, x);
    else if (n == 2 && nombre(arg1, &x) &&
            (!strcmp(commande, "avancer") || !strcmp(commande, "redemarrer"))) {
        if (x > (uint64_t)(INT64_MAX - s->heure)) { puts("Duree trop grande."); return 1; }
        s->heure += (int64_t)x;
        if (!strcmp(commande, "redemarrer")) {
            if (!redemarrer(s)) { puts("Echec de restauration."); *succes = 0; return 0; }
        } else resultat(battles_expirer(s->battles));
        afficher_battles(s, 0);
    } else if (n == 2 && nombre(arg1, &x) &&
            (!strcmp(commande, "recommander") || !strcmp(commande, "repudier"))) {
        RecommandationsResultat r = !strcmp(commande, "recommander") ?
            recommandations_recommander(s->recommandations, s->utilisateur, carte(s, x)) :
            recommandations_repudier(s->recommandations, s->utilisateur, carte(s, x));
        static const char *const messages[] = {"OK", "Connexion requise", "Carte absente",
            "Statut interdit (carte archivee ou inactive pour recommander)", "Recommandation deja active",
            "Aucune recommandation active", "Echec stockage", "Memoire insuffisante", "Donnees invalides"};
        puts(messages[r]);
    } else puts("Commande invalide. Taper aide.");
    return 1;
}

/* Read bounded lines, discard an oversized command and keep the terminal usable. */
static int boucle_interactive(Simulation *s)
{
    char ligne[CARTES_ACTION_MAX + 32];
    int succes = 1;
    for (;;) {
        printf("\n[%s | heure=%" PRId64 "] > ", pseudo_courant(s), s->heure); fflush(stdout);
        if (!fgets(ligne, sizeof ligne, stdin)) break;
        if (!strchr(ligne, '\n') && !feof(stdin)) {
            int c;
            while ((c = getchar()) != '\n' && c != EOF) {}
            puts("Commande trop longue."); continue;
        }
        ligne[strcspn(ligne, "\r\n")] = 0;
        if (!executer_commande(s, ligne, &succes)) break;
    }
    return succes;
}

/* Select automated scenarios or initialize the interactive simulation. */
int main(int argc, char **argv)
{
    Simulation *s;
    int succes = 0;
    srand((unsigned)time(NULL));
    if (argc == 2 && !strcmp(argv[1], "--scenarios"))
        return scenarios() ? EXIT_SUCCESS : EXIT_FAILURE;
    s = calloc(1, sizeof *s);
    if (!s) return EXIT_FAILURE;
    s->verrou = CRYPTO_THREAD_lock_new();
    if (s->verrou && preparer_scenario(s)) {
        puts("SIMULATION RM-01 a RM-21 - sans reseau ni base de donnees\n"
            "Heure manuelle. Sessions et hasard simules. Tout est perdu en quittant.");
        aide(); afficher_cartes(s);
        succes = boucle_interactive(s);
    }
    liberer(s);
    if (s->verrou) CRYPTO_THREAD_lock_free(s->verrou);
    free(s);
    return succes ? EXIT_SUCCESS : EXIT_FAILURE;
}
