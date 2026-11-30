#include "scenarios.h"

/* Check RM-22 authorization and preserve all card data except status across replay. */
int scenario_inactivation(Simulation *s, Bilan *bilan)
{
    char apres[65], sceau[65];
    size_t n;
    uint64_t battle;
    PREPARER();
    puts("\nRM-22 : desactivation, reactivation et conservation des donnees");
    VERIFIER(inactivations_desactiver(NULL, 1, carte(s, 1)) == INACTIVATIONS_INVALIDES,
             "Controleur absent : appel refuse");
    VERIFIER(inactivations_desactiver(s->inactivations, 0, carte(s, 1)) ==
                     INACTIVATIONS_NON_AUTHENTIFIE &&
                 inactivations_reactiver(s->inactivations, 0, carte(s, 5)) ==
                     INACTIVATIONS_NON_AUTHENTIFIE,
             "Desactivation et reactivation sans connexion : refusees");
    VERIFIER(inactivations_desactiver(s->inactivations, 1, NULL) == INACTIVATIONS_CARTE_ABSENTE &&
                 inactivations_reactiver(s->inactivations, 1, NULL) == INACTIVATIONS_CARTE_ABSENTE,
             "Carte absente : desactivation et reactivation refusees");
    n = s->nombre;
    VERIFIER(inactivations_desactiver(s->inactivations, 2, carte(s, 1)) ==
                     INACTIVATIONS_NON_PROPRIETAIRE &&
                 inactivations_desactiver(s->inactivations, 1, carte(s, 1)) ==
                     INACTIVATIONS_NON_LEGITIME &&
                 s->nombre == n,
             "Desactivation : propriete et legitimation sur la carte requises, refus sans bloc");
    VERIFIER(legitimations_legitimer(s->legitimations, 1, carte(s, 1)) == LEGITIMATIONS_OK &&
                 legitimations_authentifier(s->legitimations, 1, carte(s, 1), sceau) ==
                     LEGITIMATIONS_OK,
             "Preparation : Alice legitime et authentifie sa carte 1");
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 6), &battle) == BATTLES_OK &&
                 inactivations_desactiver(s->inactivations, 1, carte(s, 1)) ==
                     INACTIVATIONS_BATTLE_EN_COURS,
             "Carte engagee dans une battle : desactivation refusee");
    s->heure += 60;
    VERIFIER(battles_expirer(s->battles) == BATTLES_OK,
             "Preparation : battle sans vote annulee, cartes liberees");
    n = s->nombre;
    s->echec_stockage = 1;
    VERIFIER(inactivations_desactiver(s->inactivations, 1, carte(s, 1)) == INACTIVATIONS_STOCKAGE &&
                 carte_lire(carte(s, 1)).statut == ACTIVE && s->nombre == n,
             "Panne stockage : pas de desactivation ni de bloc");
    s->echec_stockage = 0;
    VERIFIER(inactivations_desactiver(s->inactivations, 1, carte(s, 1)) == INACTIVATIONS_OK &&
                 s->nombre == n + 1 && !strcmp(s->journal[n].texte, "DESACTIVER_CARTE|alice|1"),
             "Desactivation acceptee : un seul bloc DESACTIVER_CARTE|alice|1");
    VERIFIER(carte_lire(carte(s, 1)).statut == INACTIVE && carte_lire(carte(s, 1)).verifiee &&
                 recommandations_actives(s->recommandations, 1) == 1 &&
                 valeur_utilisateur(s, "alice") == 1 &&
                 legitimations_est_legitime(s->legitimations, "alice", 1),
             "INACTIVE : valeur, recommandation, badge et legitimation conserves");
    n = s->nombre;
    VERIFIER(inactivations_desactiver(s->inactivations, 1, carte(s, 1)) ==
                     INACTIVATIONS_CARTE_INACTIVE &&
                 inactivations_reactiver(s->inactivations, 2, carte(s, 1)) ==
                     INACTIVATIONS_NON_PROPRIETAIRE &&
                 s->nombre == n,
             "Deja inactive ou reactivation par un tiers : refusees sans nouveau bloc");
    VERIFIER(recommandations_recommander(s->recommandations, 4, carte(s, 1)) ==
                     RECOMMANDATIONS_STATUT_INTERDIT &&
                 battles_lancer(s->battles, 1, carte(s, 1), carte(s, 6), &battle) ==
                     BATTLES_CONFLIT &&
                 legitimations_legitimer(s->legitimations, 3, carte(s, 1)) ==
                     LEGITIMATIONS_CARTE_INACTIVE &&
                 legitimations_authentifier(s->legitimations, 1, carte(s, 1), sceau) ==
                     LEGITIMATIONS_CARTE_INACTIVE,
             "INACTIVE : recommandation, battle, legitimation et authentification interdites");
    VERIFIER(legitimations_legitimer(s->legitimations, 2, carte(s, 6)) == LEGITIMATIONS_OK &&
                 inactivations_reactiver(s->inactivations, 2, carte(s, 5)) == INACTIVATIONS_OK &&
                 legitimations_legitimer(s->legitimations, 2, carte(s, 1)) ==
                     LEGITIMATIONS_CARTE_INACTIVE,
             "Legitimation d'une carte inactive refusee meme dans une ville deja legitimee");
    VERIFIER(inactivations_reactiver(s->inactivations, 1, carte(s, 1)) == INACTIVATIONS_OK,
             "Proprietaire : reactivation acceptee");
    VERIFIER(
        legitimations_legitimer(s->legitimations, 2, carte(s, 1)) == LEGITIMATIONS_OK &&
            inactivations_desactiver(s->inactivations, 1, carte(s, 1)) == INACTIVATIONS_OK &&
            legitimations_revendiquer(s->legitimations, 2, carte(s, 1)) ==
                LEGITIMATIONS_CARTE_INACTIVE &&
            !strcmp(carte_lire(carte(s, 1)).proprietaire, "alice"),
        "INACTIVE : revendication refusee meme par un utilisateur legitime, propriete inchangee");
    etat_cartes(s, apres);
    VERIFIER(redemarrer(s), "Rejeu chronologique des legitimations et changements de statut");
    {
        char restaure[65];
        etat_cartes(s, restaure);
        VERIFIER(!strcmp(apres, restaure),
                 "Apres redemarrage : cartes, proprietaires, badges et valeurs identiques");
    }
    n = s->nombre;
    s->echec_stockage = 1;
    VERIFIER(inactivations_reactiver(s->inactivations, 1, carte(s, 1)) == INACTIVATIONS_STOCKAGE &&
                 carte_lire(carte(s, 1)).statut == INACTIVE && s->nombre == n,
             "Panne stockage : pas de reactivation ni de bloc");
    s->echec_stockage = 0;
    VERIFIER(inactivations_reactiver(s->inactivations, 1, carte(s, 1)) == INACTIVATIONS_OK &&
                 !strcmp(s->journal[n].texte, "REACTIVER_CARTE|alice|1"),
             "Reactivation inscrite dans REACTIVER_CARTE|alice|1");
    n = s->nombre;
    VERIFIER(inactivations_reactiver(s->inactivations, 1, carte(s, 1)) ==
                     INACTIVATIONS_DEJA_ACTIVE &&
                 s->nombre == n,
             "Carte deja ACTIVE : reactivation refusee sans bloc");
    VERIFIER(recommandations_repudier(s->recommandations, 3, carte(s, 1)) == RECOMMANDATIONS_OK &&
                 carte_lire(carte(s, 1)).statut == ACTIVE,
             "Repudiation de la derniere recommandation : la carte reste ACTIVE");
    VERIFIER(
        recommandations_recommander(s->recommandations, 3, carte(s, 1)) == RECOMMANDATIONS_OK &&
            inactivations_desactiver(s->inactivations, 1, carte(s, 1)) == INACTIVATIONS_OK &&
            recommandations_repudier(s->recommandations, 3, carte(s, 1)) == RECOMMANDATIONS_OK &&
            carte_lire(carte(s, 1)).statut == INACTIVE && valeur_utilisateur(s, "alice") == 0,
        "Repudiation sur INACTIVE autorisee : valeur recalculee, statut toujours INACTIVE");
    VERIFIER(
        redemarrer(s) && carte_lire(carte(s, 1)).statut == INACTIVE &&
            recommandations_actives(s->recommandations, 1) == 0,
        "Rejeu de la repudiation entre changements de statut : aucun transfert ni double comptage");
    /* Preserve original username casing for DESACTIVER_CARTE and REACTIVER_CARTE. */
    strcpy(s->comptes[0].pseudo, "Alice");
    n = s->nombre;
    VERIFIER(inactivations_reactiver(s->inactivations, 1, carte(s, 1)) == INACTIVATIONS_OK &&
                 !strcmp(s->journal[n].texte, "REACTIVER_CARTE|Alice|1") &&
                 inactivations_desactiver(s->inactivations, 1, carte(s, 1)) == INACTIVATIONS_OK &&
                 !strcmp(s->journal[n + 1].texte, "DESACTIVER_CARTE|Alice|1") &&
                 redemarrer(s) && carte_lire(carte(s, 1)).statut == INACTIVE,
             "Casse conservee dans REACTIVER_CARTE|Alice|1 et DESACTIVER_CARTE|Alice|1");
    return 1;
}

/* Check reactivation without legitimacy, final archival and invalid replay input. */
int scenario_inactivation_rejeu(Simulation *s, Bilan *bilan)
{
    static const char *const invalides[] = {"",
                                            "DESACTIVER_CARTE",
                                            "DESACTIVER_CARTE|alice",
                                            "DESACTIVER_CARTE|alice|",
                                            "DESACTIVER_CARTE|alice|0",
                                            "DESACTIVER_CARTE|alice|01",
                                            "DESACTIVER_CARTE|alice|-1",
                                            "DESACTIVER_CARTE|alice|18446744073709551616",
                                            "DESACTIVER_CARTE|alice|1|extra",
                                            "DESACTIVER_CARTE|al|1",
                                            "INACTIVE|alice|1",
                                            "REACTIVER_CARTE|alice|+1"};
    size_t j, n;
    uint64_t id;
    char avant[65], apres[65];
    PREPARER();
    VERIFIER(!legitimations_est_legitime(s->legitimations, "bruno", 5) &&
                 inactivations_reactiver(s->inactivations, 2, carte(s, 5)) == INACTIVATIONS_OK,
             "Reactivation sans legitimation : autorisee pour le proprietaire de la carte 5");
    VERIFIER(inactivations_desactiver(s->inactivations, 2, carte(s, 5)) ==
                 INACTIVATIONS_NON_LEGITIME,
             "La meme carte ne peut pas etre desactivee sans legitimation");
    n = s->nombre;
    etat_cartes(s, avant);
    for (j = 0; j < sizeof invalides / sizeof *invalides; ++j)
        VERIFIER(inactivations_rejouer(s->inactivations, invalides[j], carte(s, 1)) ==
                     INACTIVATIONS_INVALIDES,
                 "Rejeu mal forme ou non canonique : refuse");
    VERIFIER(inactivations_rejouer(s->inactivations, NULL, carte(s, 1)) ==
                     INACTIVATIONS_INVALIDES &&
                 inactivations_rejouer(s->inactivations, "DESACTIVER_CARTE|alice|2", carte(s, 1)) ==
                     INACTIVATIONS_CARTE_ABSENTE &&
                 inactivations_rejouer(s->inactivations, "DESACTIVER_CARTE|alice|1", NULL) ==
                     INACTIVATIONS_CARTE_ABSENTE,
             "Rejeu sans action, sans carte ou avec mauvais id : refuse");
    VERIFIER(inactivations_rejouer(s->inactivations, "DESACTIVER_CARTE|bruno|1", carte(s, 1)) ==
                     INACTIVATIONS_NON_PROPRIETAIRE &&
                 inactivations_rejouer(s->inactivations, "DESACTIVER_CARTE|alice|1", carte(s, 1)) ==
                     INACTIVATIONS_NON_LEGITIME,
             "Rejeu : propriete et legitimation revalidees");
    etat_cartes(s, apres);
    VERIFIER(s->nombre == n && !strcmp(avant, apres), "Rejeux refuses : etat et journal inchanges");
    VERIFIER(legitimations_legitimer(s->legitimations, 1, carte(s, 1)) == LEGITIMATIONS_OK,
             "Preparation : Alice legitime sa carte pour le rejeu");
    n = s->nombre;
    VERIFIER(inactivations_rejouer(s->inactivations, "DESACTIVER_CARTE|ALICE|1", carte(s, 1)) ==
                     INACTIVATIONS_OK &&
                 inactivations_rejouer(s->inactivations, "REACTIVER_CARTE|alice|1", carte(s, 1)) ==
                     INACTIVATIONS_OK &&
                 s->nombre == n,
             "Rejeu valide : comparaison des pseudos sans casse, aucune nouvelle ecriture");
    VERIFIER(battles_lancer(s->battles, 1, carte(s, 1), carte(s, 6), &id) == BATTLES_OK &&
                 battles_voter(s->battles, 3, id, 6) == BATTLES_OK,
             "Preparation : carte 1 perdante d'une battle");
    s->heure += 60;
    VERIFIER(battles_expirer(s->battles) == BATTLES_OK &&
                 carte_lire(carte(s, 1)).statut == ARCHIVEE,
             "Carte perdante : ARCHIVEE");
    n = s->nombre;
    VERIFIER(inactivations_desactiver(s->inactivations, 1, carte(s, 1)) ==
                     INACTIVATIONS_CARTE_ARCHIVEE &&
                 inactivations_reactiver(s->inactivations, 1, carte(s, 1)) ==
                     INACTIVATIONS_CARTE_ARCHIVEE &&
                 s->nombre == n,
             "ARCHIVEE : desactivation et reactivation definitivement interdites");
    return 1;
}
