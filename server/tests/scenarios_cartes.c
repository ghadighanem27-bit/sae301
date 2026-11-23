#include "scenarios.h"

/* Check card validation, creation, immutable fields and status rules on a fresh fixture. */
int scenario_cartes(Simulation *s, Bilan *bilan)
{
    unsigned i;
    size_t n;
    PREPARER();
    puts("\nRM-01 : contenu, UTF-8 et limites des cartes");
    {
        CarteChamps champs = {"Titre", "Nice", "France", "Description", "", ""};
        char titre[245], ville[241], pays[241], description[1605], action[CARTES_ACTION_MAX + 1];
        size_t octets = 0;
        VERIFIER(cartes_valider(&champs) == CARTES_OK, "Carte complete sans image : acceptee");
        champs.titre = "   ";
        VERIFIER(cartes_valider(&champs) == CARTES_INVALIDES, "Titre compose d'espaces : refuse");
        champs.titre = "Titre|interdit";
        VERIFIER(cartes_valider(&champs) == CARTES_INVALIDES, "Separateur dans un champ : refuse");
        champs.titre = "Titre\ninterdit";
        VERIFIER(cartes_valider(&champs) == CARTES_INVALIDES, "Controle/retour a la ligne : refuse");
        champs.titre = "\xc0\xaf";
        VERIFIER(cartes_valider(&champs) == CARTES_INVALIDES, "UTF-8 invalide : refuse");
        repeter(titre, "\xc3\xa9", 60); champs.titre = titre;
        VERIFIER(cartes_valider(&champs) == CARTES_OK, "60 caracteres accentues (120 octets) : acceptes");
        repeter(titre, "\xc3\xa9", 61);
        VERIFIER(cartes_valider(&champs) == CARTES_INVALIDES, "61 caracteres de titre : refuses");
        champs.titre = "Titre"; repeter(ville, "a", 61); champs.ville = ville;
        VERIFIER(cartes_valider(&champs) == CARTES_INVALIDES, "Ville de 61 caracteres : refusee");
        champs.ville = "Nice"; repeter(pays, "a", 61); champs.pays = pays;
        VERIFIER(cartes_valider(&champs) == CARTES_INVALIDES, "Pays de 61 caracteres : refuse");
        champs.pays = "France"; repeter(description, "a", 401); champs.description = description;
        VERIFIER(cartes_valider(&champs) == CARTES_INVALIDES, "Description de 401 caracteres : refusee");
        champs.description = "Description"; champs.image_url = "https://exemple.fr/image.png";
        VERIFIER(cartes_valider(&champs) == CARTES_INVALIDES, "Image sans credit : refusee");
        champs.credit_image = "Photographe";
        VERIFIER(cartes_valider(&champs) == CARTES_OK, "Image HTTPS avec credit : acceptee");
        champs.image_url = "ftp://exemple.fr/image.png";
        VERIFIER(cartes_valider(&champs) == CARTES_INVALIDES, "Schema image hors HTTP(S) : refuse");
        champs.image_url = "";
        VERIFIER(cartes_valider(&champs) == CARTES_INVALIDES, "Credit sans image : refuse");
        champs.credit_image = "";
        {
            char url[202], credit[102];
            strcpy(url, "https://exemple.fr/");
            repeter(url + strlen(url), "a", 200 - strlen("https://exemple.fr/"));
            repeter(credit, "a", 100);
            champs.image_url = url; champs.credit_image = credit;
            VERIFIER(cartes_valider(&champs) == CARTES_OK, "URL 200 caracteres et credit 100 : acceptes");
            url[200] = 'a'; url[201] = 0;
            VERIFIER(cartes_valider(&champs) == CARTES_INVALIDES, "URL 201 caracteres : refusee");
            url[200] = 0; credit[100] = 'a'; credit[101] = 0;
            VERIFIER(cartes_valider(&champs) == CARTES_INVALIDES, "Credit 101 caracteres : refuse");
            champs.image_url = ""; champs.credit_image = "";
        }
        repeter(titre, "a", 43); repeter(titre + 43, "\xc3\xa9", 17);
        repeter(ville, "a", 60); repeter(pays, "a", 60); repeter(description, "\xc3\xa9", 400);
        champs.titre = titre; champs.ville = ville; champs.pays = pays; champs.description = description;
        VERIFIER(cartes_serialiser(&champs, "alice", 1, action, &octets) == CARTES_OK && octets == 1023,
            "Action serialisee de 1023 octets UTF-8 : acceptee sans troncature");
        repeter(titre, "a", 42); repeter(titre + 42, "\xc3\xa9", 18);
        VERIFIER(cartes_valider(&champs) == CARTES_OK &&
            cartes_serialiser(&champs, "alice", 1, action, &octets) == CARTES_INVALIDES,
            "1024 octets avec champs individuellement valides : refuses");
    }
    puts("\nRM-02 a RM-05 : creation, immuabilite, doublons et nombre de cartes");
    {
        char commande[] = "CREATE_CARD|Test|Nice|France|Description originale||";
        VERIFIER(creer(s, commande) == CARTES_NON_AUTHENTIFIE, "Creation sans connexion : refusee");
        s->utilisateur = 1;
        n = s->nombre;
        VERIFIER(creer(s, "CREATE_CARD||||||") == CARTES_INVALIDES && s->nombre == n && s->compteur.prochain_id == 7,
            "Creation invalide : aucun bloc et aucun identifiant consomme");
        VERIFIER(creer(s, commande) == CARTES_OK && carte_lire(carte(s, 7)).id == 7 &&
            !strcmp(carte_lire(carte(s, 7)).createur, "alice") &&
            !strcmp(carte_lire(carte(s, 7)).proprietaire, "alice") &&
            carte_lire(carte(s, 7)).statut == ACTIVE && !carte_lire(carte(s, 7)).verifiee &&
            recommandations_actives(s->recommandations, 7) == 0,
            "RM-02 : id serveur, createur/proprietaire Alice, ACTIVE, valeur 0, sans badge");
        memset(commande, 'x', strlen(commande));
        VERIFIER(!strcmp(carte_lire(carte(s, 7)).champs.description, "Description originale") &&
            !strcmp(carte_lire(carte(s, 7)).champs.titre, "Test"), "RM-03 : la carte conserve sa propre copie des descriptions");
        VERIFIER(creer(s, "CREATE_CARD|Test|Nice|France|Description originale||") == CARTES_OK &&
            carte_lire(carte(s, 8)).id == 8, "RM-04 : doublon de ville accepte avec un nouvel id");
        for (i = 0; i < 40; ++i) {
            if (creer(s, "CREATE_CARD|Test|Nice|France|Description||") != CARTES_OK) break;
        }
        VERIFIER(i == 40 && s->nombre_cartes == 48, "RM-05 : 40 creations supplementaires par Alice sans quota metier");
        VERIFIER(redemarrer(s) && s->nombre_cartes == 48 && s->compteur.prochain_id == 49 &&
            !strcmp(carte_lire(carte(s, 7)).champs.description, "Description originale"),
            "Cartes creees et prochain id conserves au redemarrage");
    }
    puts("\nRM-06 : autorisations selon le statut");
    {
        int active_ok = 1, inactive_ok = 1, archive_ok = 1;
        for (i = CARTE_RECOMMANDER; i <= CARTE_REACTIVER; ++i) {
            if (carte_action_autorisee(ACTIVE, (CarteAction)i) != (i != CARTE_REACTIVER)) active_ok = 0;
            if (carte_action_autorisee(INACTIVE, (CarteAction)i) !=
                (i == CARTE_REPUDIER || i == CARTE_REACTIVER)) inactive_ok = 0;
            if (carte_action_autorisee(ARCHIVEE, (CarteAction)i)) archive_ok = 0;
        }
        VERIFIER(active_ok, "ACTIVE : actions autorisees, sauf reactiver une carte deja active");
        VERIFIER(inactive_ok, "INACTIVE : seules repudiation et reactivation autorisees");
        VERIFIER(archive_ok, "ARCHIVEE : aucune action autorisee");
        CRYPTO_THREAD_write_lock(s->verrou);
        carte_appliquer_statut(carte(s, 7), ARCHIVEE);
        i = !carte_appliquer_statut(carte(s, 7), ACTIVE) && !carte_appliquer_statut(carte(s, 7), INACTIVE);
        CRYPTO_THREAD_unlock(s->verrou);
        VERIFIER(i, "Archivage definitif : retour ACTIVE ou INACTIVE refuse");
        puts("[INFO] Les six cartes de depart, dont l'inactive, restent affichables par cartes.");
    }
    return 1;
}

/* Check account validation, password hashing and account persistence on a fresh fixture. */
int scenario_comptes(Simulation *s, Bilan *bilan)
{
    size_t n;
    PREPARER();
    puts("\nRM-07 et RM-09 : vrais controleurs de comptes, stockage en memoire");
    {
        Compte compte, autre_compte;
        char cle[33], mdp[261];
        unsigned char hash[32];
        SHA256_CTX sha;
        static const unsigned char attendu[32] = {
            0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
            0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
        sha256_init(&sha); sha256_update(&sha, (const unsigned char *)"abc", 3); sha256_final(&sha, hash);
        VERIFIER(!memcmp(hash, attendu, 32), "SHA-256 local : vecteur de reference abc correct");
        VERIFIER(comptes_pseudo_valide("abc") && comptes_pseudo_valide("Abc_12.-") &&
            !comptes_pseudo_valide("ab") && !comptes_pseudo_valide("a b") &&
            !comptes_pseudo_valide("SERVEUR") && !comptes_pseudo_valide("SeRvEuR"),
            "Pseudos : caracteres autorises, minimum 3, SERVEUR reserve sans distinction de casse");
        repeter(cle, "a", 32); repeter(mdp, "a", 33);
        VERIFIER(comptes_pseudo_valide(cle) && !comptes_pseudo_valide(mdp), "Pseudo : 32 caracteres acceptes, 33 refuses");
        repeter(mdp, "\xc3\xa9", 64);
        VERIFIER(comptes_mot_de_passe_valide(mdp), "Mot de passe : 64 caracteres accentues acceptes");
        repeter(mdp, "\xc3\xa9", 65);
        VERIFIER(!comptes_mot_de_passe_valide(mdp) && !comptes_mot_de_passe_valide("1234567") &&
            !comptes_mot_de_passe_valide("1234567|") && !comptes_mot_de_passe_valide("1234567\n") &&
            !comptes_mot_de_passe_valide("1234567\xc0\xaf"),
            "Mot de passe : longueur hors 8..64, separateur, controle et UTF-8 invalide refuses");
        VERIFIER(comptes_mot_de_passe_valide("12345678"), "Mot de passe de 8 caracteres : accepte");
        n = s->nombre;
        VERIFIER(inscrire(s, "Emma", "motdepasse") == COMPTES_OK && inscrire(s, "EMMA", "motdepasse") == COMPTES_DOUBLON,
            "Inscription Emma acceptee, EMMA refuse : unicite insensible a la casse");
        VERIFIER(trouver_compte(s, "emma", &compte) && comptes_verifier(&compte, "motdepasse") &&
            !comptes_verifier(&compte, "mauvais_mdp"), "Bon mot de passe accepte, mauvais refuse");
        sha256_init(&sha); sha256_update(&sha, compte.sel, sizeof compte.sel);
        sha256_update(&sha, (const unsigned char *)"motdepasse", 10); sha256_final(&sha, hash);
        VERIFIER(!memcmp(hash, compte.hash, 32), "Stockage : SHA-256(sel de 16 octets + mot de passe), aucun mot de passe en clair");
        VERIFIER(comptes_hacher("motdepasse", &autre_compte) == COMPTES_OK &&
            memcmp(compte.sel, autre_compte.sel, 16), "Deux hachages : sels distincts dans la simulation");
        VERIFIER(s->nombre == n, "RM-09 : inscription sans ajout de bloc au journal metier");
        VERIFIER(redemarrer(s) && trouver_compte(s, "emma", &compte) && comptes_verifier(&compte, "motdepasse"),
            "Compte conserve hors du journal metier pendant le redemarrage simule");
    }
    puts("\nRM-08 : connexions");
    puts("[NON TESTABLE] Limite 20 sockets, expiration a 60s et session unique : implementation reseau absente.\n"
        "Le choix d'utilisateur du terminal est une session fictive, pas un test de RM-08.");
    return 1;
}

/* Check recommendation history and ownership-based values on a fresh fixture. */
int scenario_recommandations(Simulation *s, Bilan *bilan)
{
    size_t n;
    puts("\nRM-10 a RM-13 : recommandations et valeurs");
    PREPARER();
    VERIFIER(recommandations_recommander(s->recommandations, 0, carte(s, 3)) == RECOMMANDATIONS_NON_AUTHENTIFIE,
        "RM-10 : recommander sans connexion refuse");
    VERIFIER(recommandations_recommander(s->recommandations, 1, carte(s, 3)) == RECOMMANDATIONS_OK,
        "RM-10 : Alice recommande sa propre carte active");
    n = s->nombre;
    VERIFIER(recommandations_recommander(s->recommandations, 1, carte(s, 3)) == RECOMMANDATIONS_DEJA_ACTIVE && s->nombre == n,
        "RM-10 : double recommandation refusee sans ajout de bloc");
    VERIFIER(recommandations_recommander(s->recommandations, 3, carte(s, 5)) == RECOMMANDATIONS_STATUT_INTERDIT,
        "RM-10 : recommandation sur carte inactive refusee");
    VERIFIER(recommandations_repudier(s->recommandations, 2, carte(s, 3)) == RECOMMANDATIONS_ACTIVE_ABSENTE &&
        recommandations_repudier(s->recommandations, 0, carte(s, 3)) == RECOMMANDATIONS_NON_AUTHENTIFIE,
        "RM-11 : seul l'auteur connecte peut repudier sa recommandation");
    VERIFIER(recommandations_repudier(s->recommandations, 1, carte(s, 3)) == RECOMMANDATIONS_OK &&
        recommandations_recommander(s->recommandations, 1, carte(s, 3)) == RECOMMANDATIONS_OK,
        "RM-10/11 : repudiation puis nouvelle recommandation acceptees et historisees");
    VERIFIER(recommandations_recommander(s->recommandations, 3, carte(s, 3)) == RECOMMANDATIONS_OK &&
        recommandations_actives(s->recommandations, 3) == 2, "RM-12 : deux auteurs distincts donnent une valeur de 2");
    VERIFIER(valeur_utilisateur(s, "alice") == 3 && valeur_utilisateur(s, "bruno") == 2 &&
        valeur_utilisateur(s, "chloe") == 0, "RM-13 : somme des cartes possedees, recommandations donnees exclues");
    CRYPTO_THREAD_write_lock(s->verrou);
    carte_appliquer_statut(carte(s, 3), INACTIVE);
    CRYPTO_THREAD_unlock(s->verrou);
    VERIFIER(valeur_utilisateur(s, "ALICE") == 3, "Carte inactive : valeur conservee dans le total du proprietaire");
    VERIFIER(recommandations_repudier(s->recommandations, 3, carte(s, 3)) == RECOMMANDATIONS_OK &&
        recommandations_actives(s->recommandations, 3) == 1 && valeur_utilisateur(s, "alice") == 2,
        "RM-11/12/13 : repudiation sur INACTIVE autorisee, valeurs immediatement recalculees");
    CRYPTO_THREAD_write_lock(s->verrou);
    carte_appliquer_statut(carte(s, 3), ACTIVE);
    CRYPTO_THREAD_unlock(s->verrou);
    VERIFIER(legitimations_legitimer(s->legitimations, 2, carte(s, 3)) == LEGITIMATIONS_OK &&
        legitimations_revendiquer(s->legitimations, 2, carte(s, 3)) == LEGITIMATIONS_OK &&
        valeur_utilisateur(s, "alice") == 1 && valeur_utilisateur(s, "bruno") == 3 &&
        !strcmp(carte_lire(carte(s, 3)).createur, "alice"),
        "RM-13/20 : vraie revendication, createur conserve et totaux des proprietaires recalcules");
    return 1;
}
