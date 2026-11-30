#include "controleur/inactivation.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Inactivations {
    Comptes *sessions;
    CRYPTO_RWLOCK *verrou_chaine;
    CRYPTO_RWLOCK *verrou_etat;
    Legitimations *legitimations;
    CartesEnregistrer enregistrer;
    void *contexte;
};

/* Create the status controller with borrowed dependencies and distinct chain/state locks. */
Inactivations *inactivations_creer(Comptes *sessions, CRYPTO_RWLOCK *verrou_chaine,
                                   CRYPTO_RWLOCK *verrou_etat, Legitimations *legitimations,
                                   CartesEnregistrer enregistrer, void *contexte)
{
    Inactivations *i;
    if (!sessions || !verrou_chaine || !verrou_etat || verrou_chaine == verrou_etat ||
        !legitimations)
        return NULL;
    i = malloc(sizeof *i);
    if (i) {
        i->sessions = sessions;
        i->verrou_chaine = verrou_chaine;
        i->verrou_etat = verrou_etat;
        i->legitimations = legitimations;
        i->enregistrer = enregistrer;
        i->contexte = contexte;
    }
    return i;
}

/* Release the controller after workers stop, leaving borrowed dependencies intact. */
void inactivations_detruire(Inactivations *i)
{
    free(i);
}

/* Return the recorded action name for the requested target status. */
static const char *nom_action(CarteStatut statut)
{
    return statut == INACTIVE ? "DESACTIVER_CARTE" : "REACTIVER_CARTE";
}

/* Check ownership, legitimacy, eligibility and conflicts under the shared state lock.
 * Reactivation requires ownership only; legitimacy is required for deactivation. */
static InactivationsResultat valider(Inactivations *i, const char *auteur, const Carte *carte,
                                     CarteStatut cible)
{
    CarteVue vue;
    char proprietaire[33], cle[33];
    if (!carte)
        return INACTIVATIONS_CARTE_ABSENTE;
    vue = carte_lire(carte);
    comptes_cle_pseudo(vue.proprietaire, proprietaire);
    comptes_cle_pseudo(auteur, cle);
    if (strcmp(proprietaire, cle))
        return INACTIVATIONS_NON_PROPRIETAIRE;
    if (cible == INACTIVE &&
        !legitimations_est_legitime_verrouillees(i->legitimations, cle, vue.id))
        return INACTIVATIONS_NON_LEGITIME;
    if (vue.statut == ARCHIVEE)
        return INACTIVATIONS_CARTE_ARCHIVEE;
    if (cible == ACTIVE && vue.statut == ACTIVE)
        return INACTIVATIONS_DEJA_ACTIVE;
    if (cible == INACTIVE && vue.statut != ACTIVE)
        return INACTIVATIONS_CARTE_INACTIVE;
    if (cible == INACTIVE && carte_en_battle(carte))
        return INACTIVATIONS_BATTLE_EN_COURS;
    return INACTIVATIONS_OK;
}

/* Project a validated status change under the shared write lock after commit or
 * during verified replay. Recommendations, ownership and the badge are untouched. */
static void appliquer(Carte *carte, CarteStatut cible)
{
    carte_appliquer_statut(carte, cible);
}

/* Authenticate and validate under the chain mutex, persist one status action, then
 * acquire the state write lock briefly to project it. */
static InactivationsResultat traiter(Inactivations *i, Connexion connexion, Carte *carte,
                                     CarteStatut cible)
{
    char auteur[33], action[96];
    InactivationsResultat resultat;
    if (!i)
        return INACTIVATIONS_INVALIDES;
    CRYPTO_THREAD_write_lock(i->verrou_chaine);
    if (!comptes_session(i->sessions, connexion, auteur)) {
        resultat = INACTIVATIONS_NON_AUTHENTIFIE;
        goto fin;
    }
    resultat = valider(i, auteur, carte, cible);
    if (resultat != INACTIVATIONS_OK)
        goto fin;
    snprintf(action, sizeof action, "%s|%s|%" PRIu64, nom_action(cible), auteur,
             carte_lire(carte).id);
    if (!i->enregistrer || i->enregistrer(i->contexte, action, strlen(action)) != 1) {
        resultat = INACTIVATIONS_STOCKAGE;
        goto fin;
    }
    CRYPTO_THREAD_write_lock(i->verrou_etat);
    appliquer(carte, cible);
    CRYPTO_THREAD_unlock(i->verrou_etat);
fin:
    CRYPTO_THREAD_unlock(i->verrou_chaine);
    return resultat;
}

/* Deactivate an ACTIVE card owned by the connected, legitimate user outside a battle. */
InactivationsResultat inactivations_desactiver(Inactivations *i, Connexion c, Carte *carte)
{
    return traiter(i, c, carte, INACTIVE);
}

/* Reactivate an INACTIVE card for its connected owner without requiring legitimacy. */
InactivationsResultat inactivations_reactiver(Inactivations *i, Connexion c, Carte *carte)
{
    return traiter(i, c, carte, ACTIVE);
}

/* Parse a canonical recorded status action and replay its validated effect under
 * the shared write lock. Reject extra fields, non-decimal IDs and overflow. */
InactivationsResultat inactivations_rejouer(Inactivations *i, const char *action, Carte *carte)
{
    char copie[96], canonique[96], *auteur, *id;
    const char *chiffre;
    uint64_t identifiant = 0;
    CarteStatut cible;
    InactivationsResultat resultat;
    if (!i || !action || strlen(action) >= sizeof copie)
        return INACTIVATIONS_INVALIDES;
    strcpy(copie, action);
    auteur = strchr(copie, '|');
    if (!auteur)
        return INACTIVATIONS_INVALIDES;
    *auteur++ = 0;
    id = strchr(auteur, '|');
    if (!id)
        return INACTIVATIONS_INVALIDES;
    *id++ = 0;
    if (!strcmp(copie, "DESACTIVER_CARTE"))
        cible = INACTIVE;
    else if (!strcmp(copie, "REACTIVER_CARTE"))
        cible = ACTIVE;
    else
        return INACTIVATIONS_INVALIDES;
    if (!comptes_pseudo_valide(auteur) || !*id)
        return INACTIVATIONS_INVALIDES;
    for (chiffre = id; *chiffre; ++chiffre) {
        unsigned d = (unsigned char)*chiffre - (unsigned)'0';
        if (d > 9 || identifiant > (UINT64_MAX - d) / 10)
            return INACTIVATIONS_INVALIDES;
        identifiant = identifiant * 10 + d;
    }
    snprintf(canonique, sizeof canonique, "%s|%s|%" PRIu64, nom_action(cible), auteur, identifiant);
    if (!identifiant || strcmp(canonique, action))
        return INACTIVATIONS_INVALIDES;
    CRYPTO_THREAD_write_lock(i->verrou_chaine);
    if (!carte || carte_lire(carte).id != identifiant) {
        resultat = INACTIVATIONS_CARTE_ABSENTE;
        goto fin;
    }
    resultat = valider(i, auteur, carte, cible);
    if (resultat == INACTIVATIONS_OK) {
        CRYPTO_THREAD_write_lock(i->verrou_etat);
        appliquer(carte, cible);
        CRYPTO_THREAD_unlock(i->verrou_etat);
    }
fin:
    CRYPTO_THREAD_unlock(i->verrou_chaine);
    return resultat;
}
