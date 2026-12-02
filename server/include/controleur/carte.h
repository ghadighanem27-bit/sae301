#ifndef CARTE_H
#define CARTE_H
#include <openssl/crypto.h>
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
typedef struct {
    uint64_t prochain_id;
    /* Supply both distinct locks or synchronize externally. Creation and replay
     * use verrou_chaine for validation and persistence, and take verrou_etat
     * briefly in write mode to publish the in-memory state. */
    CRYPTO_RWLOCK *verrou_chaine;
    CRYPTO_RWLOCK *verrou_etat;
} CartesCompteur;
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

/**
 * Commits a mined card action synchronously. Finish using the action before returning and
 * avoid reentering the card controller. Failure leaves the card unpublished and its ID
 * available.
 *
 * @param contexte context supplied by the caller
 * @param action block payload to commit
 * @param octets payload byte length excluding the terminator
 * @return nonzero only after successful mining and persistence, zero on failure
 */
typedef int (*CartesEnregistrer)(void *contexte, const char *action, size_t octets);

/**
 * Validates the descriptive fields under RM-01, including the image URL and credit dependency
 *
 * @param champs descriptive fields to validate
 * @return CARTES_OK if the fields are valid, CARTES_INVALIDES otherwise
 */
CartesResultat cartes_valider(const CarteChamps *champs);
/**
 * Builds the CREATE_CARTE block payload after validation. Enforce the UTF-8 byte limit without
 * truncating the action
 *
 * @param champs descriptive fields to encode
 * @param auteur authenticated author's username
 * @param id card ID
 * @param action output buffer for the NUL-terminated action
 * @param octets output byte length excluding the terminator
 * @return CARTES_OK on success, CARTES_INVALIDES on invalid input or an oversized action
 */
CartesResultat cartes_serialiser(const CarteChamps *champs, const char *auteur,
    uint64_t id, char action[CARTES_ACTION_MAX + 1], size_t *octets);
/**
 * Persists the creation before publishing its card or consuming its identifier. Use the chain
 * and state locks in the counter, or serialize creation, replay and counter access externally.
 * Restore the next ID from the maximum recorded ID plus one, with zero marking exhaustion. The
 * session layer supplies the authenticated username
 *
 * @param compteur card ID counter and optional locks
 * @param auteur authenticated author's username
 * @param champs descriptive fields for the new card
 * @param enregistrer durable persistence callback
 * @param contexte context passed to the callback
 * @param sortie output pointer for the new card
 * @return CARTES_OK on success, or a card creation error
 */
CartesResultat cartes_creer(CartesCompteur *compteur, const char *auteur,
    const CarteChamps *champs, CartesEnregistrer enregistrer, void *contexte,
    Carte **sortie);
/**
 * Parses CREATE_CARD and delegates to card creation. The command excludes TCP line framing and
 * cannot contain embedded NUL bytes. Supply all six fields, using empty strings for absent
 * optional values
 *
 * @param compteur card ID counter and optional locks
 * @param auteur authenticated author's username
 * @param commande command bytes without line framing
 * @param taille command length in bytes
 * @param enregistrer durable persistence callback
 * @param contexte context passed to the callback
 * @param sortie output pointer for the new card
 * @return CARTES_OK on success, or a command or creation error
 */
CartesResultat cartes_traiter_creation(CartesCompteur *compteur,
    const char *auteur, const char *commande, size_t taille,
    CartesEnregistrer enregistrer, void *contexte, Carte **sortie);
/**
 * Applies a verified CREATE_CARTE block with its recorded ID in global chain order. Use the
 * same synchronization as cartes_creer. Replay performs no persistence
 *
 * @param compteur card ID counter and optional locks
 * @param bloc verified block payload
 * @param sortie output pointer for the restored card
 * @return CARTES_OK on success, or a replay error
 */
CartesResultat cartes_rejouer_creation(CartesCompteur *, const char *bloc, Carte **sortie);
/**
 * Returns a view whose strings belong to the card. Keep the card alive and hold the state lock
 * while using the view
 *
 * @param carte card to read
 * @return card view with borrowed strings, or an empty view if the card is NULL
 */
CarteVue carte_lire(const Carte *carte);
/**
 * Releases the card once no controller or borrowed view still references it
 *
 * @param carte card to free
 */
void carte_detruire(Carte *carte);
/**
 * Returns whether a status permits the requested action. Ownership and other business
 * conditions are checked by the relevant controller
 *
 * @param statut current card status
 * @param action proposed action
 * @return 1 if the status permits the action, 0 otherwise
 */
int carte_action_autorisee(CarteStatut statut, CarteAction action);
/**
 * Applies a status change after validation and persistence under the shared write lock. The
 * caller handles authorization and RM-22 or battle checks. ARCHIVEE is final and clears the
 * badge
 *
 * @param carte card to update
 * @param statut new status
 * @return 1 on success, 0 if the transition is rejected
 */
int carte_appliquer_statut(Carte *carte, CarteStatut statut);
/**
 * Projects a previously validated ownership change under the shared write lock. Reject changes
 * while the card is reserved for a battle
 *
 * @param carte card to update
 * @param proprietaire new owner's validated username
 * @return 1 on success, 0 if the update is rejected
 */
int carte_appliquer_proprietaire(Carte *carte, const char *proprietaire);
/**
 * Updates the battle reservation under the shared write lock after a validated opening or
 * result
 *
 * @param carte card to update
 * @param reservee nonzero to reserve the card, zero to release it
 */
void carte_reserver_battle(Carte *carte, int reservee);
/**
 * Reads the battle reservation while the caller holds the shared state lock
 *
 * @param carte card to check
 * @return 1 if the card is reserved, 0 otherwise
 */
int carte_en_battle(const Carte *carte);
/**
 * Projects the verification badge under the shared write lock. Archived cards cannot receive
 * or update a badge
 *
 * @param carte card to update
 * @param verifiee nonzero to set the badge, zero to clear it
 * @return 1 on success, 0 if the card is missing or archived
 */
int carte_appliquer_verification(Carte *carte, int verifiee);
/**
 * Returns the protocol name of a known status, or NULL for an invalid value
 *
 * @param statut card status
 * @return protocol status name, or NULL for an unknown status
 */
const char *carte_nom_statut(CarteStatut statut);
/**
 * Normalizes a validated city or country name for RM-14 and RM-19. Trim ASCII and Unicode
 * whitespace, collapse internal whitespace to one ASCII space, and lowercase ASCII letters
 * while preserving other UTF-8 sequences
 *
 * @param entree validated city or country name
 * @param sortie output buffer for normalized text (241 chars)
 */
void carte_normaliser_texte(const char *entree, char sortie[241]);
/* See controleur/valeur.h for RM-12 and the legitimation controller for RM-21 */
#endif
