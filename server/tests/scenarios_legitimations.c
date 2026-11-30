#include "scenarios.h"

/* Check city normalization and per-card legitimacy limits on a fresh fixture. */
int scenario_legitimations(Simulation *s, Bilan *bilan)
{
    size_t n;
    char cartes_avant[65];
    char cartes_apres[65];
    puts("\nRM-19 : legitimation par carte et limite d'une ville");
    PREPARER();
    VERIFIER(legitimations_legitimer(s->legitimations, 0, carte(s, 1)) == LEGITIMATIONS_NON_AUTHENTIFIE,
        "Legitimer sans connexion : refuse");
    VERIFIER(legitimations_legitimer(s->legitimations, 2, NULL) == LEGITIMATIONS_CARTE_ABSENTE,
        "Legitimer une carte absente : refuse");
    VERIFIER(legitimations_legitimer(s->legitimations, 2, carte(s, 5)) == LEGITIMATIONS_CARTE_INACTIVE,
        "Legitimer une carte INACTIVE : refuse");
    n = s->nombre; s->echec_stockage = 1;
    VERIFIER(legitimations_legitimer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_STOCKAGE &&
        s->nombre == n && !legitimations_est_legitime(s->legitimations, "bruno", 1),
        "Panne stockage : ni bloc ni legitimite accordee");
    s->echec_stockage = 0;
    VERIFIER(legitimations_legitimer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_OK &&
        legitimations_est_legitime(s->legitimations, "BRUNO", 1),
        "Bruno devient porteur de Nice, identite canonique sans distinction de casse");
    n = s->nombre;
    VERIFIER(legitimations_legitimer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_DEJA_LEGITIME && s->nombre == n,
        "Deuxieme legitimation sur la meme carte : refusee sans bloc");
    VERIFIER(legitimations_legitimer(s->legitimations, 2, carte(s, 6)) == LEGITIMATIONS_OK &&
        !legitimations_est_legitime(s->legitimations, "bruno", 5),
        "Doublon Nice/FRANCE normalise : accepte ; legitimite non automatique sur les autres cartes");
    CRYPTO_THREAD_write_lock(s->verrou);
    carte_appliquer_statut(carte(s, 6), INACTIVE);
    CRYPTO_THREAD_unlock(s->verrou);
    {
        char sceau[65];
        VERIFIER(legitimations_legitimer(s->legitimations, 2, carte(s, 3)) == LEGITIMATIONS_AUTRE_VILLE &&
            legitimations_revendiquer(s->legitimations, 2, carte(s, 6)) == LEGITIMATIONS_CARTE_INACTIVE &&
            legitimations_authentifier(s->legitimations, 2, carte(s, 6), sceau) == LEGITIMATIONS_CARTE_INACTIVE,
            "Fixture INACTIVE : compte pour la limite, revendication et authentification refusees");
    }
    CRYPTO_THREAD_write_lock(s->verrou);
    carte_appliquer_statut(carte(s, 6), ACTIVE);
    CRYPTO_THREAD_unlock(s->verrou);
    VERIFIER(legitimations_legitimer(s->legitimations, 2, carte(s, 3)) == LEGITIMATIONS_AUTRE_VILLE,
        "Deja porteur de Nice : Lyon refuse");
    s->utilisateur = 1;
    VERIFIER(creer(s, "CREATE_CARD|Nice Italie|Nice|Italie|Autre pays||") == CARTES_OK &&
        legitimations_legitimer(s->legitimations, 2, carte(s, 7)) == LEGITIMATIONS_AUTRE_VILLE,
        "Meme nom de ville mais autre pays : refuse");
    VERIFIER(creer(s, "CREATE_CARD|Doublon|  nICE  | france |Espaces et casse||") == CARTES_OK &&
        legitimations_legitimer(s->legitimations, 2, carte(s, 8)) == LEGITIMATIONS_OK,
        "Ville et pays normalises : espaces et casse ASCII ignores");
    VERIFIER(creer(s, "CREATE_CARD|Accent|Nic\303\251|France|Accents significatifs||") == CARTES_OK &&
        legitimations_legitimer(s->legitimations, 2, carte(s, 9)) == LEGITIMATIONS_AUTRE_VILLE,
        "Les accents restent significatifs : Nice et Nice accentue sont deux villes");
    VERIFIER(creer(s, "CREATE_CARD|New York|  NEW   York  | Etats   Unis |Description||") == CARTES_OK &&
        creer(s, "CREATE_CARD|Doublon NY|new york|etats unis|Description||") == CARTES_OK &&
        legitimations_legitimer(s->legitimations, 3, carte(s, 10)) == LEGITIMATIONS_OK &&
        legitimations_legitimer(s->legitimations, 3, carte(s, 11)) == LEGITIMATIONS_OK,
        "Les espaces multiples internes sont reduits dans la ville et dans le pays");
    etat_cartes(s, cartes_avant); n = s->nombre;
    VERIFIER(redemarrer(s) && s->nombre == n && legitimations_est_legitime(s->legitimations, "bruno", 8) &&
        legitimations_legitimer(s->legitimations, 2, carte(s, 3)) == LEGITIMATIONS_AUTRE_VILLE,
        "Rejeu des creations et legitimations : doublons et limite d'une ville conserves");
    etat_cartes(s, cartes_apres);
    VERIFIER(!strcmp(cartes_avant, cartes_apres), "Rejeu : toutes les cartes creees et leurs descriptions sont identiques");
    return 1;
}

/* Check immediate claims and preserved card state on a fresh fixture. */
int scenario_revendications(Simulation *s, Bilan *bilan)
{
    uint64_t id = 0;
    size_t n;
    char cartes_avant[65];
    char cartes_apres[65];
    puts("\nRM-20 : revendication immediate, sans acceptation du proprietaire");
    PREPARER();
    VERIFIER(legitimations_revendiquer(s->legitimations, 0, carte(s, 1)) == LEGITIMATIONS_NON_AUTHENTIFIE &&
        legitimations_revendiquer(s->legitimations, 2, NULL) == LEGITIMATIONS_CARTE_ABSENTE,
        "Revendiquer sans connexion ou une carte absente : refuse");
    VERIFIER(legitimations_revendiquer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_NON_LEGITIME,
        "Revendiquer sans legitimation sur cette carte : refuse");
    VERIFIER(legitimations_legitimer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_OK &&
        legitimations_legitimer(s->legitimations, 1, carte(s, 1)) == LEGITIMATIONS_OK,
        "Plusieurs porteurs peuvent etre legitimes pour la meme carte");
    VERIFIER(legitimations_revendiquer(s->legitimations, 1, carte(s, 1)) == LEGITIMATIONS_DEJA_PROPRIETAIRE,
        "Alice deja proprietaire : revendication refusee");
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &id) == BATTLES_OK &&
        legitimations_revendiquer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_BATTLE_EN_COURS,
        "Revendication d'une carte engagee en battle : refusee");
    s->heure += 60;
    VERIFIER(battles_expirer(s->battles) == BATTLES_OK, "Battle sans vote annulee : cartes liberees");
    n = s->nombre; s->echec_stockage = 1;
    VERIFIER(legitimations_revendiquer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_STOCKAGE &&
        s->nombre == n && !strcmp(carte_lire(carte(s, 1)).proprietaire, "alice"),
        "Panne stockage : aucune perte de propriete");
    s->echec_stockage = 0;
    VERIFIER(legitimations_revendiquer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_OK &&
        !strcmp(carte_lire(carte(s, 1)).proprietaire, "bruno") &&
        !strcmp(carte_lire(carte(s, 1)).createur, "alice") &&
        !strcmp(s->journal[s->nombre - 1].texte, "REVENDICATION|bruno|1"),
        "Bruno revendique immediatement ; createur conserve, ancien proprietaire absent du bloc");
    VERIFIER(recommandations_actives(s->recommandations, 1) == 1 &&
        valeur_utilisateur(s, "alice") == 0 && valeur_utilisateur(s, "bruno") == 3,
        "Recommandation conservee, valeur transferee au nouveau proprietaire");
    VERIFIER(legitimations_est_legitime(s->legitimations, "alice", 1) &&
        legitimations_est_legitime(s->legitimations, "bruno", 1) &&
        legitimations_revendiquer(s->legitimations, 1, carte(s, 1)) == LEGITIMATIONS_OK,
        "Legitimites conservees apres transfert : Alice peut revendiquer a son tour");
    etat_cartes(s, cartes_avant); n = s->nombre;
    VERIFIER(redemarrer(s) && s->nombre == n, "Rejeu des revendications successives sans nouvelle ecriture");
    etat_cartes(s, cartes_apres);
    VERIFIER(!strcmp(cartes_avant, cartes_apres), "Rejeu : proprietaires, createurs, valeurs et cartes identiques");
    /* Verify original username casing preservation for "Alice". */
    {
        char sceau[65];
        LegitimationVue vue;
        strcpy(s->comptes[0].pseudo, "Alice");
        VERIFIER(legitimations_legitimer(s->legitimations, 1, carte(s, 6)) == LEGITIMATIONS_OK &&
            !strcmp(s->journal[s->nombre - 1].texte, "LEGITIMATION|Alice|6"),
            "Casse conservee dans le bloc LEGITIMATION pour Alice");
        VERIFIER(legitimations_authentifier(s->legitimations, 1, carte(s, 6), sceau) == LEGITIMATIONS_OK &&
            !strcmp(s->journal[s->nombre - 1].texte, "AUTHENTIFICATION|Alice|6"),
            "Casse conservee dans le bloc AUTHENTIFICATION pour Alice");
        VERIFIER(legitimations_revendiquer(s->legitimations, 1, carte(s, 6)) == LEGITIMATIONS_OK &&
            !strcmp(s->journal[s->nombre - 1].texte, "REVENDICATION|Alice|6") &&
            !strcmp(carte_lire(carte(s, 6)).proprietaire, "Alice") &&
            legitimations_lire(s->legitimations, 5, &vue) && !strcmp(vue.auteur, "Alice"),
            "Revendication par Alice : OK_CLAIM, CARD (proprietaire) et LegitimationVue conservent 'Alice'");
        VERIFIER(redemarrer(s) && !strcmp(carte_lire(carte(s, 6)).proprietaire, "Alice") &&
            legitimations_lire(s->legitimations, 5, &vue) && !strcmp(vue.auteur, "Alice"),
            "Rejeu : la casse 'Alice' est conservee apres redemarrage");
    }
    return 1;
}

/* Check authentication badges and stable journal seals on a fresh fixture. */
int scenario_authentifications(Simulation *s, Bilan *bilan)
{
    uint64_t id = 0;
    size_t n;
    char cartes_avant[65];
    char cartes_apres[65];
    puts("\nRM-21 : authentification et sceau du bloc");
    PREPARER();
    {
        char sceau[65], sceau_initial[65];
        size_t index_auth;
        LegitimationVue action, action_rejouee;
        VERIFIER(legitimations_authentifier(s->legitimations, 0, carte(s, 1), sceau) == LEGITIMATIONS_NON_AUTHENTIFIE && !*sceau,
            "Authentifier sans connexion : refuse, aucun sceau");
        VERIFIER(legitimations_authentifier(s->legitimations, 2, NULL, sceau) == LEGITIMATIONS_CARTE_ABSENTE &&
            legitimations_authentifier(s->legitimations, 2, carte(s, 1), sceau) == LEGITIMATIONS_NON_LEGITIME,
            "Authentifier une carte absente ou sans legitimation : refuse");
        VERIFIER(legitimations_legitimer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_OK &&
            legitimations_legitimer(s->legitimations, 1, carte(s, 1)) == LEGITIMATIONS_OK,
            "Preparation : Alice et Bruno legitimes sur Nice");
        n = s->nombre; s->echec_stockage = 1;
        VERIFIER(legitimations_authentifier(s->legitimations, 2, carte(s, 1), sceau) == LEGITIMATIONS_STOCKAGE &&
            !*sceau && !carte_lire(carte(s, 1)).verifiee && s->nombre == n,
            "Panne stockage : aucun badge ni sceau ni bloc");
        s->echec_stockage = 0;
        VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &id) == BATTLES_OK &&
            legitimations_authentifier(s->legitimations, 2, carte(s, 1), sceau) == LEGITIMATIONS_OK &&
            carte_lire(carte(s, 1)).verifiee,
            "Authentification pendant une battle autorisee par RM-21 : badge accorde");
        strcpy(sceau_initial, sceau); index_auth = 2;
        VERIFIER(!strcmp(sceau, s->journal[s->nombre - 1].hash) && strlen(sceau) == 64 &&
            !strcmp(s->journal[s->nombre - 1].texte, "AUTHENTIFICATION|bruno|1") &&
            legitimations_lire(s->legitimations, index_auth, &action),
            "Le sceau est exactement le hash SHA-256 de l'entree d'authentification du journal simule");
        VERIFIER(legitimations_authentifier(s->legitimations, 1, carte(s, 1), sceau) == LEGITIMATIONS_DEJA_AUTHENTIFIEE && !*sceau,
            "Carte deja authentifiee : refusee, aucun nouveau sceau");
        VERIFIER(recommandations_actives(s->recommandations, 1) == 1 && valeur_utilisateur(s, "alice") == 1,
            "Le badge n'ajoute aucune valeur");
        s->heure += 60;
        VERIFIER(battles_expirer(s->battles) == BATTLES_OK &&
            legitimations_revendiquer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_OK &&
            carte_lire(carte(s, 1)).verifiee, "Apres annulation, revendication possible et badge conserve");
        etat_cartes(s, cartes_avant); n = s->nombre;
        VERIFIER(redemarrer(s) && s->nombre == n &&
            legitimations_lire(s->legitimations, index_auth, &action_rejouee) &&
            !strcmp(action_rejouee.hash, sceau_initial) && action_rejouee.type == action.type &&
            action_rejouee.carte_id == action.carte_id && !strcmp(action_rejouee.auteur, action.auteur),
            "Rejeu : meme sceau, meme historique, aucune nouvelle authentification");
        etat_cartes(s, cartes_apres);
        VERIFIER(!strcmp(cartes_avant, cartes_apres), "Rejeu : badge, proprietaire et valeur conserves");
    }
    return 1;
}

/* Check city-limit release after every legitimate duplicate is archived on a fresh fixture. */
int scenario_archivage(Simulation *s, Bilan *bilan)
{
    uint64_t id = 0;
    size_t n;
    puts("\nRM-19/21 et RM-17 : archivage de tous les doublons d'une ville");
    PREPARER();
    VERIFIER(legitimations_legitimer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_OK &&
        legitimations_legitimer(s->legitimations, 2, carte(s, 6)) == LEGITIMATIONS_OK &&
        battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &id) == BATTLES_OK &&
        battles_voter(s->battles, 3, id, 2) == BATTLES_OK,
        "Preparation : Bruno legitime sur deux Nice, battle perdue par le premier doublon");
    s->heure += 60;
    VERIFIER(battles_expirer(s->battles) == BATTLES_OK &&
        carte_lire(carte(s, 1)).statut == ARCHIVEE &&
        legitimations_legitimer(s->legitimations, 2, carte(s, 3)) == LEGITIMATIONS_AUTRE_VILLE,
        "Un doublon archive : le second Nice actif bloque toujours Lyon");
    VERIFIER(legitimations_legitimer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_CARTE_ARCHIVEE &&
        legitimations_revendiquer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_CARTE_ARCHIVEE,
        "Carte archivee : legitimation et revendication refusees");
    {
        char sceau[65];
        VERIFIER(legitimations_authentifier(s->legitimations, 2, carte(s, 1), sceau) == LEGITIMATIONS_CARTE_ARCHIVEE && !*sceau,
            "Carte archivee : authentification refusee, aucun sceau");
    }
    VERIFIER(battles_lancer(s->battles, 2, carte(s, 6), carte(s, 3), &id) == BATTLES_OK &&
        battles_voter(s->battles, 3, id, 3) == BATTLES_OK, "Deuxieme battle : le dernier Nice legitime va perdre");
    s->heure += 60;
    VERIFIER(battles_expirer(s->battles) == BATTLES_OK &&
        legitimations_legitimer(s->legitimations, 2, carte(s, 3)) == LEGITIMATIONS_OK,
        "Tous les Nice legitimes archives : Bruno peut devenir porteur de Lyon");
    n = s->nombre;
    VERIFIER(redemarrer(s) && s->nombre == n &&
        legitimations_est_legitime(s->legitimations, "bruno", 1) &&
        legitimations_est_legitime(s->legitimations, "bruno", 6) &&
        legitimations_est_legitime(s->legitimations, "bruno", 3),
        "Rejeu entrelace des battles et legitimations : historique et changement de ville conserves");
    return 1;
}
