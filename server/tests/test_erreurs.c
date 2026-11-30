#include "controleur/erreur.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

/* Verify all RM-31 error mappings against docs/regles-metier.md section 10. */
static void test_erreurs(void)
{
    assert(cartes_erreur(CARTES_OK) == NULL);
    assert(!strcmp(cartes_erreur(CARTES_SYNTAXE), "ERROR|400|Syntaxe invalide"));
    assert(!strcmp(cartes_erreur(CARTES_ARGUMENTS_INCORRECTS), "ERROR|400|Arguments incorrects"));
    assert(!strcmp(cartes_erreur(CARTES_NON_AUTHENTIFIE), "ERROR|401|Connexion requise"));
    assert(!strcmp(cartes_erreur(CARTES_INVALIDES), "ERROR|422|Donn\303\251es invalides"));
    assert(!strcmp(cartes_erreur(CARTES_ENREGISTREMENT_ECHOUE), "ERROR|500|Erreur interne"));

    assert(comptes_erreur(COMPTES_OK) == NULL);
    assert(!strcmp(comptes_erreur(COMPTES_INVALIDES), "ERROR|422|Donn\303\251es invalides"));
    assert(!strcmp(comptes_erreur(COMPTES_DOUBLON), "ERROR|409|Pseudo d\303\251j\303\240 utilis\303\251"));
    assert(!strcmp(comptes_erreur(COMPTES_IDENTIFIANTS), "ERROR|401|Identifiants invalides"));
    assert(!strcmp(comptes_erreur(COMPTES_COMPLET), "ERROR|503|Serveur complet"));
    assert(!strcmp(comptes_erreur(COMPTES_EXPIRE), "ERROR|408|D\303\251lai d\303\251pass\303\251"));
    assert(!strcmp(comptes_erreur(COMPTES_DEJA_CONNECTE), "ERROR|409|Utilisateur d\303\251j\303\240 connect\303\251"));
    assert(!strcmp(comptes_erreur(COMPTES_CONNEXION_INCONNUE), "ERROR|401|Connexion requise"));
    assert(!strcmp(comptes_erreur(COMPTES_STOCKAGE), "ERROR|500|Erreur interne"));

    assert(recommandations_erreur(RECOMMANDATIONS_OK) == NULL);
    assert(!strcmp(recommandations_erreur(RECOMMANDATIONS_NON_AUTHENTIFIE), "ERROR|401|Connexion requise"));
    assert(!strcmp(recommandations_erreur(RECOMMANDATIONS_INVALIDES), "ERROR|422|Donn\303\251es invalides"));
    assert(!strcmp(recommandations_erreur(RECOMMANDATIONS_CARTE_ABSENTE), "ERROR|404|Carte introuvable"));
    assert(!strcmp(recommandations_erreur(RECOMMANDATIONS_CARTE_INACTIVE), "ERROR|422|Carte non active"));
    assert(!strcmp(recommandations_erreur(RECOMMANDATIONS_STATUT_INTERDIT), "ERROR|422|Carte non active"));
    assert(!strcmp(recommandations_erreur(RECOMMANDATIONS_CARTE_ARCHIVEE), "ERROR|422|Carte archiv\303\251e"));
    assert(!strcmp(recommandations_erreur(RECOMMANDATIONS_DEJA_ACTIVE), "ERROR|409|D\303\251j\303\240 recommand\303\251e"));
    assert(!strcmp(recommandations_erreur(RECOMMANDATIONS_ACTIVE_ABSENTE), "ERROR|409|Aucune recommandation \303\240 r\303\251pudier"));
    assert(!strcmp(recommandations_erreur(RECOMMANDATIONS_ENREGISTREMENT_ECHOUE), "ERROR|500|Erreur interne"));

    assert(battles_erreur(BATTLES_OK) == NULL);
    assert(!strcmp(battles_erreur(BATTLES_NON_AUTHENTIFIE), "ERROR|401|Connexion requise"));
    assert(!strcmp(battles_erreur(BATTLES_INVALIDES), "ERROR|422|Donn\303\251es invalides"));
    assert(!strcmp(battles_erreur(BATTLES_INTERDIT), "ERROR|403|Action refus\303\251e"));
    assert(!strcmp(battles_erreur(BATTLES_CARTE_ABSENTE), "ERROR|404|Carte introuvable"));
    assert(!strcmp(battles_erreur(BATTLES_ABSENTE), "ERROR|404|Battle introuvable"));
    assert(!strcmp(battles_erreur(BATTLES_CARTE_HORS_BATTLE), "ERROR|422|Carte hors battle"));
    assert(!strcmp(battles_erreur(BATTLES_CARTES_NON_ELIGIBLES), "ERROR|422|Cartes non \303\251ligibles"));
    assert(!strcmp(battles_erreur(BATTLES_CARTE_INACTIVE), "ERROR|422|Carte non active"));
    assert(!strcmp(battles_erreur(BATTLES_CARTE_ARCHIVEE), "ERROR|422|Carte archiv\303\251e"));
    assert(!strcmp(battles_erreur(BATTLES_EN_COURS), "ERROR|409|Battle d\303\251j\303\240 en cours"));
    assert(!strcmp(battles_erreur(BATTLES_CONFLIT), "ERROR|409|Battle d\303\251j\303\240 en cours"));
    assert(!strcmp(battles_erreur(BATTLES_VOTE_INTERDIT), "ERROR|403|Vote interdit"));
    assert(!strcmp(battles_erreur(BATTLES_VOTE_DEJA_ENREGISTRE), "ERROR|409|Vote d\303\251j\303\240 enregistr\303\251"));
    assert(!strcmp(battles_erreur(BATTLES_TERMINEE), "ERROR|409|Battle termin\303\251e"));
    assert(!strcmp(battles_erreur(BATTLES_STOCKAGE), "ERROR|500|Erreur interne"));

    assert(legitimations_erreur(LEGITIMATIONS_OK) == NULL);
    assert(!strcmp(legitimations_erreur(LEGITIMATIONS_NON_LEGITIME), "ERROR|403|Non l\303\251gitim\303\251 pour cette carte"));
    assert(!strcmp(legitimations_erreur(LEGITIMATIONS_DEJA_LEGITIME), "ERROR|409|D\303\251j\303\240 l\303\251gitim\303\251"));
    assert(!strcmp(legitimations_erreur(LEGITIMATIONS_AUTRE_VILLE), "ERROR|409|L\303\251gitim\303\251 pour une autre ville"));
    assert(!strcmp(legitimations_erreur(LEGITIMATIONS_DEJA_PROPRIETAIRE), "ERROR|409|D\303\251j\303\240 propri\303\251taire"));
    assert(!strcmp(legitimations_erreur(LEGITIMATIONS_BATTLE_EN_COURS), "ERROR|409|Battle d\303\251j\303\240 en cours"));
    assert(!strcmp(legitimations_erreur(LEGITIMATIONS_DEJA_AUTHENTIFIEE), "ERROR|409|D\303\251j\303\240 authentifi\303\251e"));
    assert(!strcmp(legitimations_erreur(LEGITIMATIONS_STOCKAGE), "ERROR|500|Erreur interne"));

    assert(inactivations_erreur(INACTIVATIONS_OK) == NULL);
    assert(!strcmp(inactivations_erreur(INACTIVATIONS_NON_PROPRIETAIRE), "ERROR|403|Action refus\303\251e"));
    assert(!strcmp(inactivations_erreur(INACTIVATIONS_NON_LEGITIME), "ERROR|403|Non l\303\251gitim\303\251 pour cette carte"));
    assert(!strcmp(inactivations_erreur(INACTIVATIONS_CARTE_INACTIVE), "ERROR|422|Carte non active"));
    assert(!strcmp(inactivations_erreur(INACTIVATIONS_CARTE_ARCHIVEE), "ERROR|422|Carte archiv\303\251e"));
    assert(!strcmp(inactivations_erreur(INACTIVATIONS_DEJA_ACTIVE), "ERROR|409|Carte d\303\251j\303\240 active"));
    assert(!strcmp(inactivations_erreur(INACTIVATIONS_BATTLE_EN_COURS), "ERROR|409|Battle d\303\251j\303\240 en cours"));
    assert(!strcmp(inactivations_erreur(INACTIVATIONS_STOCKAGE), "ERROR|500|Erreur interne"));
    puts("OK RM-31 : toutes les correspondances d'erreurs verifiees");
}

int main(void)
{
    test_erreurs();
    return 0;
}
