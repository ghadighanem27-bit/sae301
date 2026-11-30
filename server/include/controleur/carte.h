#ifndef CARTE_H
#define CARTE_H
#include <stddef.h>
#include <stdint.h>

#define CARTES_ACTION_MAX 1023
#define CARTES_ERREUR_INVALIDES "ERROR|422|Donn\303\251es invalides"

typedef enum { ACTIVE, INACTIVE, ARCHIVEE } CarteStatut;
typedef enum {
    CARTE_RECOMMANDER, CARTE_REPUDIER, CARTE_BATTLE, CARTE_VOTER,
    CARTE_LEGITIMER, CARTE_REVENDIQUER, CARTE_AUTHENTIFIER,
    CARTE_DESACTIVER, CARTE_REACTIVER
} CarteAction;
typedef enum {
    CARTES_OK = 0, CARTES_INVALIDES = 422, CARTES_NON_AUTHENTIFIE = 401,
    CARTES_ENREGISTREMENT_ECHOUE = 500, CARTES_MEMOIRE = 503,
    CARTES_IDENTIFIANTS_EPUISES = 507,
    CARTES_SYNTAXE = -1, CARTES_ARGUMENTS_INCORRECTS = -2
} CartesResultat;

typedef struct Carte Carte;
typedef struct { uint64_t prochain_id; } CartesCompteur;
typedef struct {
    const char *titre, *ville, *pays, *description, *image_url, *credit_image;
} CarteChamps;
typedef struct {
    uint64_t id;
    const char *createur, *proprietaire;
    CarteStatut statut;
    CarteChamps champs;
    int verifiee;
} CarteVue;

/* Return nonzero ONLY after actual mining/persistence has succeeded.
 * Called synchronously. Do not retain the action pointer or reenter this module.
 * No card is published and no ID consumed on failure. */
typedef int (*CartesEnregistrer)(void *contexte, const char *action, size_t octets);

/* Caller owns synchronization: hold the future chain_mutex across creation,
 * replay/restore and counter access. Restore with max recorded card ID + 1;
 * zero marks exhaustion. The session layer supplies the authenticated pseudo.
 * No authentication, storage, mining, recommendation or badge logic is supplied.
 */
CartesResultat cartes_valider(const CarteChamps *champs);
CartesResultat cartes_serialiser(const CarteChamps *champs, const char *auteur,
    uint64_t id, char action[CARTES_ACTION_MAX + 1], size_t *octets);
CartesResultat cartes_creer(CartesCompteur *compteur, const char *auteur,
    const CarteChamps *champs, CartesEnregistrer enregistrer, void *contexte,
    Carte **sortie);
/* Exact command bytes, excluding TCP line framing; rejects embedded NUL.
 * Optional fields must be present (empty strings when absent). */
CartesResultat cartes_traiter_creation(CartesCompteur *compteur,
    const char *auteur, const char *commande, size_t taille,
    CartesEnregistrer enregistrer, void *contexte, Carte **sortie);
/* Apply a verified CREATE_CARTE block in chronological order without storing it
 * again. Caller owns synchronization, as for cartes_creer. */
CartesResultat cartes_rejouer_creation(CartesCompteur *, const char *bloc, Carte **sortie);
CarteVue carte_lire(const Carte *carte);
void carte_detruire(Carte *carte);
int carte_action_autorisee(CarteStatut statut, CarteAction action);
/* Projection only, after an externally validated and recorded action.
 * Authorization and RM-22/battle rules remain the caller's responsibility.
 * ARCHIVEE cannot leave its final state. No descriptive setters exist. */
int carte_appliquer_statut(Carte *carte, CarteStatut statut);
/* Projection du proprietaire apres une action validee et enregistree ailleurs.
 * Sous le verrou d'etat partage. Ne realise ni transfert ni autorisation. */
int carte_appliquer_proprietaire(Carte *carte, const char *proprietaire);
/* Projection sous le verrou partage ; reserve la carte pendant une battle. */
void carte_reserver_battle(Carte *carte, int reservee);
int carte_en_battle(const Carte *carte);
int carte_appliquer_verification(Carte *carte, int verifiee);
const char *carte_nom_statut(CarteStatut statut);
/* RM-12: voir controleur/valeur.h. RM-21 reste externe a ce module. */
#endif
