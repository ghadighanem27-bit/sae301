#include "scenarios.h"

/* Check battle eligibility and voting permissions on a fresh fixture. */
int scenario_lancement_votes(Simulation *s, Bilan *bilan)
{
    unsigned i;
    uint64_t id = 0;
    uint64_t autre = 0;
    size_t n;
    BattleVue v;
    PREPARER();
    puts("\nRM-14 : conditions de lancement");
    VERIFIER(battles_lancer(s->battles, 0, carte(s, 1), carte(s, 2), &id) == BATTLES_NON_AUTHENTIFIE,
        "Sans connexion : lancer 1 2 refuse");
    VERIFIER(battles_lancer(s->battles, 3, carte(s, 1), carte(s, 2), &id) == BATTLES_INTERDIT,
        "Chloe : lancer 1 2 refuse (aucune carte possedee)");
    {
        const unsigned refusees[] = {3, 4, 5, 1};
        const char *const raisons[] = {"1 3 refuse : meme proprietaire", "1 4 refuse : pays differents",
            "1 5 refuse : carte inactive", "1 1 refuse : cartes identiques"};
        for (i = 0; i < 4; ++i)
            VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, refusees[i]), &id) == BATTLES_CONFLIT,
                raisons[i]);
    }
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &id) == BATTLES_OK && id == 1,
        "Alice : lancer 1 2 accepte");
    n = s->nombre;
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &autre) == BATTLES_CONFLIT && s->nombre == n,
        "Relancer 1 2 refuse : carte deja engagee, aucun bloc ajoute");
    PREPARER();
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 6), &id) == BATTLES_OK,
        "1 6 accepte : meme ville et pays normalise");

    puts("\nRM-15 : droit de vote");
    PREPARER();
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &id) == BATTLES_OK,
        "Preparation : battle 1 ouverte");
    VERIFIER(battles_voter(s->battles, 1, id, 2) == BATTLES_INTERDIT &&
        battles_voter(s->battles, 2, id, 1) == BATTLES_INTERDIT, "Alice et Bruno : votes refuses");
    s->utilisateur = 3;
    VERIFIER(battles_voter(s->battles, s->utilisateur, id, 1) == BATTLES_OK, "Chloe vote pour 1 : accepte");
    n = s->nombre;
    VERIFIER(battles_voter(s->battles, s->utilisateur, id, 2) == BATTLES_CONFLIT && s->nombre == n &&
        battles_lire(s->battles, id, &v) && v.votes_a == 1 && v.votes_b == 0,
        "Deuxieme vote refuse : premier choix inchange");
    s->utilisateur = 0;
    VERIFIER(battles_lire(s->battles, id, &v) && v.votes_a == 1,
        "deconnecter : le vote de Chloe reste valide");
    s->heure += 60;
    VERIFIER(battles_expirer(s->battles) == BATTLES_OK && battles_lire(s->battles, id, &v) &&
        v.type_fin == BATTLE_VICTOIRE && v.gagnante == 1, "Une seule voix suffit : VICTOIRE de 1");
    VERIFIER(battles_voter(s->battles, 4, id, 2) == BATTLES_TERMINEE,
        "Apres avancer 60 : " BATTLES_ERREUR_TERMINEE);
    return 1;
}

/* Check battle deadlines, ties, relaunches and random results on a fresh fixture. */
int scenario_resultats(Simulation *s, Bilan *bilan)
{
    unsigned i;
    unsigned hasard_avant;
    uint64_t id = 0;
    uint64_t gagnante;
    size_t n;
    BattleVue v;
    BattleVue avant;
    char cartes_avant[65];
    char cartes_apres[65];
    puts("\nRM-16 : fins de battle (priorite du tableau)");
    PREPARER();
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &id) == BATTLES_OK,
        "Preparation : battle sans vote");
    s->heure += 60;
    VERIFIER(battles_expirer(s->battles) == BATTLES_OK && battles_lire(s->battles, id, &v) &&
        v.type_fin == BATTLE_ANNULATION, "Aucun vote : ANNULATION");
    etat_cartes(s, cartes_apres);
    PREPARER(); etat_cartes(s, cartes_avant);
    VERIFIER(!strcmp(cartes_avant, cartes_apres), "Apres annulation : cartes ACTIVE, valeurs et badges inchanges");
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &id) == BATTLES_OK &&
        battles_voter(s->battles, 3, id, 2) == BATTLES_OK && battles_voter(s->battles, 4, id, 2) == BATTLES_OK,
        "Preparation : deux votes pour 2");
    s->heure += 60;
    VERIFIER(battles_expirer(s->battles) == BATTLES_OK && battles_lire(s->battles, id, &v) &&
        v.type_fin == BATTLE_VICTOIRE && v.gagnante == 2, "Majorite stricte : VICTOIRE de 2");
    PREPARER();
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &id) == BATTLES_OK,
        "Preparation : chaine de battles pour les egalites");
    hasard_avant = simulation_tirages();
    for (i = 0; i < 6; ++i) {
        VERIFIER(battles_voter(s->battles, 3, id, 1) == BATTLES_OK &&
            battles_voter(s->battles, 4, id, 2) == BATTLES_OK && battles_lire(s->battles, id, &avant),
            "Chloe sur 1, David sur 2 : egalite non nulle");
        s->heure += 60;
        VERIFIER(battles_expirer(s->battles) == BATTLES_OK && battles_lire(s->battles, id, &v) && v.egalites == i,
            "Nombre d'egalites anterieures conforme a la chaine");
        if (i < 5) {
            VERIFIER(v.type_fin == BATTLE_EGALITE && simulation_tirages() == hasard_avant,
                "Egalites 1 a 5 : EGALITE, aucun tirage premature");
            VERIFIER(battles_lire(s->battles, id + 1, &v) && v.id_battle_precedente == id &&
                v.fin_prevue == s->heure + 60 && v.fin_prevue > avant.fin_prevue &&
                v.votes_a == 0 && v.votes_b == 0 && v.type_fin == BATTLE_EN_COURS &&
                !strncmp(s->journal[s->nombre - 2].texte, "RESULTAT_BATTLE|", 16) &&
                !strncmp(s->journal[s->nombre - 1].texte, "RELANCER_BATTLE|", 15),
                "RELANCER_BATTLE : nouvel id, nouvelle echeance, zero vote herite");
            ++id;
        } else VERIFIER(v.type_fin == BATTLE_TIRAGE_AU_SORT && simulation_tirages() == hasard_avant + 1 &&
            nombre_blocs(s, "RELANCER_BATTLE|") == 5,
            "Sixieme egalite : TIRAGE_AU_SORT, exactement cinq relances");
    }
    gagnante = v.gagnante; n = s->nombre; hasard_avant = simulation_tirages();
    etat_cartes(s, cartes_avant);
    VERIFIER(redemarrer(s) && battles_lire(s->battles, id, &v) && v.gagnante == gagnante &&
        simulation_tirages() == hasard_avant && s->nombre == n, "Redemarrage apres tirage : meme gagnante, aucun nouveau tirage ni bloc");
    etat_cartes(s, cartes_apres);
    VERIFIER(!strcmp(cartes_avant, cartes_apres), "Affichage cartes identique avant et apres restauration du tirage");
    return 1;
}

/* Check recommendation transfers, archived badges and retained legitimacy on a fresh fixture. */
int scenario_transferts(Simulation *s, Bilan *bilan)
{
    uint64_t id = 0;
    char cartes_avant[65];
    char cartes_apres[65];
    puts("\nRM-17 : resultat et recommandations");
    PREPARER();
    {
        char sceau[65];
        VERIFIER(legitimations_legitimer(s->legitimations, 4, carte(s, 2)) == LEGITIMATIONS_OK &&
            legitimations_authentifier(s->legitimations, 4, carte(s, 2), sceau) == LEGITIMATIONS_OK &&
            carte_lire(carte(s, 2)).verifiee,
            "Preparation : David legitime Paris et authentifie reellement la carte 2");
    }
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &id) == BATTLES_OK &&
        battles_voter(s->battles, 3, id, 1) == BATTLES_OK, "Preparation : un vote pour la carte 1");
    s->heure += 60;
    VERIFIER(battles_expirer(s->battles) == BATTLES_OK && recommandations_actives(s->recommandations, 1) == 2,
        "Carte 1 gagnante : Chloe comptee une fois et David transfere, valeur 2");
    VERIFIER(carte_lire(carte(s, 2)).statut == ARCHIVEE && !carte_lire(carte(s, 2)).verifiee &&
        recommandations_actives(s->recommandations, 2) == 0, "Carte 2 : ARCHIVEE, valeur 0, sans badge Verifie");
    VERIFIER(legitimations_est_legitime(s->legitimations, "david", 2) &&
        !legitimations_est_legitime(s->legitimations, "david", 1),
        "La legitimite de David reste sur la perdante archivee, jamais sur la gagnante");
    VERIFIER(legitimations_legitimer(s->legitimations, 4, carte(s, 1)) == LEGITIMATIONS_OK,
        "La carte Paris archivee ne bloque plus la legitimation de David sur Nice");
    VERIFIER(recommandations_recommander(s->recommandations, 3, carte(s, 2)) == RECOMMANDATIONS_STATUT_INTERDIT &&
        recommandations_repudier(s->recommandations, 3, carte(s, 2)) == RECOMMANDATIONS_STATUT_INTERDIT,
        "Carte archivee : recommandation et repudiation refusees");
    VERIFIER(recommandations_repudier(s->recommandations, 3, carte(s, 1)) == RECOMMANDATIONS_OK &&
        recommandations_actives(s->recommandations, 1) == 1 &&
        recommandations_repudier(s->recommandations, 3, carte(s, 1)) == RECOMMANDATIONS_ACTIVE_ABSENTE,
        "Chloe repudie sur la gagnante : son unique recommandation prend fin");
    etat_cartes(s, cartes_avant);
    VERIFIER(redemarrer(s), "Rejeu chronologique des transferts et de la repudiation");
    VERIFIER(legitimations_est_legitime(s->legitimations, "david", 1) &&
        legitimations_est_legitime(s->legitimations, "david", 2) && !carte_lire(carte(s, 2)).verifiee,
        "Rejeu : legitimites historiques conservees, badge de la perdante toujours supprime");
    etat_cartes(s, cartes_apres);
    VERIFIER(!strcmp(cartes_avant, cartes_apres), "Affichage cartes et valeurs identique apres rejeu du resultat et de la repudiation");
    return 1;
}

/* Check battle restoration with pending votes and expired deadlines on a fresh fixture. */
int scenario_reprise(Simulation *s, Bilan *bilan)
{
    uint64_t id = 0;
    size_t n;
    BattleVue v;
    BattleVue avant;
    char cartes_avant[65];
    char cartes_apres[65];
    puts("\nRM-18 : redemarrage en pleine battle");
    PREPARER();
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &id) == BATTLES_OK &&
        battles_voter(s->battles, 3, id, 1) == BATTLES_OK, "Preparation : battle en cours avec un vote");
    s->heure += 20;
    battles_lire(s->battles, id, &avant); etat_cartes(s, cartes_avant); n = s->nombre;
    VERIFIER(redemarrer(s) && battles_lire(s->battles, id, &v) && v.id == avant.id &&
        v.fin_prevue == avant.fin_prevue && v.fin_prevue - s->heure == 40 &&
        v.votes_a == 1 && v.votes_b == 0 && v.type_fin == BATTLE_EN_COURS && s->nombre == n,
        "redemarrer 0 : meme id, meme vote, encore 40 secondes, aucun nouveau bloc");
    etat_cartes(s, cartes_apres);
    VERIFIER(!strcmp(cartes_avant, cartes_apres), "Affichage cartes identique pendant la battle restauree");
    s->heure += 120;
    VERIFIER(redemarrer(s) && nombre_blocs(s, "RESULTAT_BATTLE|") == 1 &&
        redemarrer(s) && nombre_blocs(s, "RESULTAT_BATTLE|") == 1,
        "redemarrer 120 : battle close une seule fois, meme apres un second redemarrage");
    PREPARER();
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &id) == BATTLES_OK &&
        battles_voter(s->battles, 3, id, 1) == BATTLES_OK && battles_voter(s->battles, 4, id, 2) == BATTLES_OK,
        "Preparation : battle en egalite pendant l'arret");
    s->heure += 120;
    VERIFIER(redemarrer(s) && battles_lire(s->battles, 2, &v) && v.fin_prevue == 1180 &&
        v.type_fin == BATTLE_EN_COURS && !v.votes_a && !v.votes_b &&
        nombre_blocs(s, "RESULTAT_BATTLE|") == 1, "Arret avec egalite : seule la precedente est close, relance ouverte pour 60 secondes");
    n = s->nombre;
    VERIFIER(redemarrer(s) && s->nombre == n && battles_lire(s->battles, 2, &v) &&
        v.type_fin == BATTLE_EN_COURS && v.fin_prevue == 1180, "Rejeu de la relance : echeance et id conserves, aucune cloture supplementaire");
    return 1;
}

/* Check storage failures and recovery without partial state changes on a fresh fixture. */
int scenario_pannes(Simulation *s, Bilan *bilan)
{
    uint64_t id = 0;
    size_t n;
    BattleVue v;
    puts("\nPannes du stockage simule depuis RM-01");
    PREPARER(); s->utilisateur = 1; s->echec_stockage = 1; n = s->nombre;
    VERIFIER(creer(s, "CREATE_CARD|Panne|Nice|France|Description||") == CARTES_ENREGISTREMENT_ECHOUE &&
        s->nombre_cartes == NB_CARTES && s->compteur.prochain_id == 7 && s->nombre == n,
        "Creation en panne : ni carte, ni identifiant consomme, ni bloc");
    VERIFIER(recommandations_recommander(s->recommandations, 1, carte(s, 3)) == RECOMMANDATIONS_ENREGISTREMENT_ECHOUE &&
        recommandations_actives(s->recommandations, 3) == 0 && s->nombre == n,
        "Recommandation en panne : aucune recommandation ajoutee");
    VERIFIER(recommandations_repudier(s->recommandations, 3, carte(s, 1)) == RECOMMANDATIONS_ENREGISTREMENT_ECHOUE &&
        recommandations_actives(s->recommandations, 1) == 1 && s->nombre == n,
        "Repudiation en panne : recommandation toujours active");
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &id) == BATTLES_STOCKAGE &&
        !carte_en_battle(carte(s, 1)) && s->nombre == n, "Lancement en panne : aucune reservation de carte");
    s->echec_stockage = 0;
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 2), &id) == BATTLES_OK && id == 1,
        "Stockage retabli : lancement possible avec le premier identifiant");
    s->echec_stockage = 1; n = s->nombre;
    VERIFIER(battles_voter(s->battles, 3, id, 1) == BATTLES_STOCKAGE &&
        battles_lire(s->battles, id, &v) && !v.votes_a && s->nombre == n,
        "Vote en panne : aucun vote ajoute");
    s->heure += 60;
    VERIFIER(battles_expirer(s->battles) == BATTLES_STOCKAGE &&
        battles_lire(s->battles, id, &v) && v.type_fin == BATTLE_EN_COURS,
        "Cloture en panne : aucun resultat applique sans enregistrement");
    s->echec_stockage = 0;
    s->heure += 4;
    VERIFIER(battles_expirer(s->battles) == BATTLES_STOCKAGE,
        "RM-26 : pas de nouvelle tentative avant le delai de 5 secondes");
    s->heure += 1;
    VERIFIER(battles_expirer(s->battles) == BATTLES_OK && nombre_blocs(s, "RESULTAT_BATTLE|") == 1 &&
        redemarrer(s) && nombre_blocs(s, "RESULTAT_BATTLE|") == 1,
        "Reprise : une seule cloture durable apres 5 secondes, conservee au redemarrage");
    return 1;
}
