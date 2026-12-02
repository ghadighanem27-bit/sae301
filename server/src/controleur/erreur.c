#include "controleur/erreur.h"

#define ERREUR_INTERNE "ERROR|500|Erreur interne"
#define CONNEXION_REQUISE "ERROR|401|Connexion requise"
#define ACTION_REFUSEE "ERROR|403|Action refus\303\251e"
#define CARTE_INTROUVABLE "ERROR|404|Carte introuvable"
#define CARTE_NON_ACTIVE "ERROR|422|Carte non active"
#define CARTE_ARCHIVEE "ERROR|422|Carte archiv\303\251e"
#define NON_LEGITIME "ERROR|403|Non l\303\251gitim\303\251 pour cette carte"
#define BATTLE_DEJA_EN_COURS "ERROR|409|Battle d\303\251j\303\240 en cours"

/**
 * Maps the result of a card operation to a protocol error
 *
 * @param r card operation result
 * @return RM-31 error payload without TCP framing, or NULL on success
 */
const char *cartes_erreur(CartesResultat r)
{
    switch (r) {
    case CARTES_OK: return NULL;
    case CARTES_SYNTAXE: return "ERROR|400|Syntaxe invalide";
    case CARTES_ARGUMENTS_INCORRECTS: return "ERROR|400|Arguments incorrects";
    case CARTES_NON_AUTHENTIFIE: return CONNEXION_REQUISE;
    case CARTES_INVALIDES: return CARTES_ERREUR_INVALIDES;
    default: return ERREUR_INTERNE;
    }
}

/**
 * Maps the result of an account operation to a protocol error
 *
 * @param r account operation result
 * @return RM-31 error payload without TCP framing, or NULL on success
 */
const char *comptes_erreur(ComptesResultat r)
{
    switch (r) {
    case COMPTES_OK: return NULL;
    case COMPTES_INVALIDES: return CARTES_ERREUR_INVALIDES;
    case COMPTES_DOUBLON: return "ERROR|409|Pseudo d\303\251j\303\240 utilis\303\251";
    case COMPTES_IDENTIFIANTS: return "ERROR|401|Identifiants invalides";
    case COMPTES_COMPLET: return COMPTES_ERREUR_COMPLET;
    case COMPTES_EXPIRE: return COMPTES_ERREUR_EXPIRE;
    case COMPTES_DEJA_CONNECTE: return COMPTES_ERREUR_CONNECTE;
    case COMPTES_CONNEXION_INCONNUE: return CONNEXION_REQUISE;
    default: return ERREUR_INTERNE;
    }
}

/**
 * Maps the result of a recommendation operation to a protocol error
 *
 * @param r detailed recommendation operation result
 * @return RM-31 error payload without TCP framing, or NULL on success
 */
const char *recommandations_erreur(RecommandationsResultat r)
{
    switch (r) {
    case RECOMMANDATIONS_OK: return NULL;
    case RECOMMANDATIONS_NON_AUTHENTIFIE: return CONNEXION_REQUISE;
    case RECOMMANDATIONS_INVALIDES: return CARTES_ERREUR_INVALIDES;
    case RECOMMANDATIONS_CARTE_ABSENTE: return CARTE_INTROUVABLE;
    case RECOMMANDATIONS_CARTE_INACTIVE:
    case RECOMMANDATIONS_STATUT_INTERDIT: return CARTE_NON_ACTIVE;
    case RECOMMANDATIONS_CARTE_ARCHIVEE: return CARTE_ARCHIVEE;
    case RECOMMANDATIONS_DEJA_ACTIVE: return "ERROR|409|D\303\251j\303\240 recommand\303\251e";
    case RECOMMANDATIONS_ACTIVE_ABSENTE: return "ERROR|409|Aucune recommandation \303\240 r\303\251pudier";
    default: return ERREUR_INTERNE;
    }
}

/**
 * Maps the result of a battle operation to a protocol error
 *
 * @param r detailed battle operation result
 * @return RM-31 error payload without TCP framing, or NULL on success
 */
const char *battles_erreur(BattlesResultat r)
{
    switch (r) {
    case BATTLES_OK: return NULL;
    case BATTLES_NON_AUTHENTIFIE: return CONNEXION_REQUISE;
    case BATTLES_INVALIDES: return CARTES_ERREUR_INVALIDES;
    case BATTLES_INTERDIT: return ACTION_REFUSEE;
    case BATTLES_CARTE_ABSENTE: return CARTE_INTROUVABLE;
    case BATTLES_ABSENTE: return "ERROR|404|Battle introuvable";
    case BATTLES_CARTE_HORS_BATTLE: return "ERROR|422|Carte hors battle";
    case BATTLES_CARTES_NON_ELIGIBLES: return "ERROR|422|Cartes non \303\251ligibles";
    case BATTLES_CARTE_INACTIVE: return CARTE_NON_ACTIVE;
    case BATTLES_CARTE_ARCHIVEE: return CARTE_ARCHIVEE;
    case BATTLES_EN_COURS:
    case BATTLES_CONFLIT: return BATTLE_DEJA_EN_COURS;
    case BATTLES_VOTE_INTERDIT: return "ERROR|403|Vote interdit";
    case BATTLES_VOTE_DEJA_ENREGISTRE: return "ERROR|409|Vote d\303\251j\303\240 enregistr\303\251";
    case BATTLES_TERMINEE: return BATTLES_ERREUR_TERMINEE;
    default: return ERREUR_INTERNE;
    }
}

/**
 * Maps the result of a legitimation operation to a protocol error
 *
 * @param r legitimation operation result
 * @return RM-31 error payload without TCP framing, or NULL on success
 */
const char *legitimations_erreur(LegitimationsResultat r)
{
    switch (r) {
    case LEGITIMATIONS_OK: return NULL;
    case LEGITIMATIONS_INVALIDES: return CARTES_ERREUR_INVALIDES;
    case LEGITIMATIONS_NON_AUTHENTIFIE: return CONNEXION_REQUISE;
    case LEGITIMATIONS_CARTE_ABSENTE: return CARTE_INTROUVABLE;
    case LEGITIMATIONS_NON_LEGITIME: return NON_LEGITIME;
    case LEGITIMATIONS_CARTE_INACTIVE: return CARTE_NON_ACTIVE;
    case LEGITIMATIONS_CARTE_ARCHIVEE: return CARTE_ARCHIVEE;
    case LEGITIMATIONS_DEJA_LEGITIME: return "ERROR|409|D\303\251j\303\240 l\303\251gitim\303\251";
    case LEGITIMATIONS_AUTRE_VILLE: return "ERROR|409|L\303\251gitim\303\251 pour une autre ville";
    case LEGITIMATIONS_DEJA_PROPRIETAIRE: return "ERROR|409|D\303\251j\303\240 propri\303\251taire";
    case LEGITIMATIONS_BATTLE_EN_COURS: return BATTLE_DEJA_EN_COURS;
    case LEGITIMATIONS_DEJA_AUTHENTIFIEE: return "ERROR|409|D\303\251j\303\240 authentifi\303\251e";
    default: return ERREUR_INTERNE;
    }
}

/**
 * Maps the result of an activation or deactivation to a protocol error
 *
 * @param r activation or deactivation result
 * @return RM-31 error payload without TCP framing, or NULL on success
 */
const char *inactivations_erreur(InactivationsResultat r)
{
    switch (r) {
    case INACTIVATIONS_OK: return NULL;
    case INACTIVATIONS_INVALIDES: return CARTES_ERREUR_INVALIDES;
    case INACTIVATIONS_NON_AUTHENTIFIE: return CONNEXION_REQUISE;
    case INACTIVATIONS_CARTE_ABSENTE: return CARTE_INTROUVABLE;
    case INACTIVATIONS_NON_PROPRIETAIRE: return ACTION_REFUSEE;
    case INACTIVATIONS_NON_LEGITIME: return NON_LEGITIME;
    case INACTIVATIONS_CARTE_INACTIVE: return CARTE_NON_ACTIVE;
    case INACTIVATIONS_CARTE_ARCHIVEE: return CARTE_ARCHIVEE;
    case INACTIVATIONS_DEJA_ACTIVE: return "ERROR|409|Carte d\303\251j\303\240 active";
    case INACTIVATIONS_BATTLE_EN_COURS: return BATTLE_DEJA_EN_COURS;
    default: return ERREUR_INTERNE;
    }
}
