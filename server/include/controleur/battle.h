#ifndef BATTLE_H
#define BATTLE_H
#include "controleur/recommandation.h"

#define BATTLES_DUREE 60
#define BATTLES_LIMITE_EGALITES 5
#define BATTLES_DELAI_RETRY_BDD 5
#define BATTLES_ERREUR_TERMINEE "ERROR|409|Battle termin\303\251e"
typedef struct Battles Battles;
typedef enum { BATTLE_EN_COURS, BATTLE_ANNULATION, BATTLE_VICTOIRE,
    BATTLE_EGALITE, BATTLE_TIRAGE_AU_SORT } BattleFin;
typedef enum { BATTLES_OK, BATTLES_INVALIDES, BATTLES_NON_AUTHENTIFIE,
    BATTLES_INTERDIT, BATTLES_CONFLIT, BATTLES_TERMINEE,
    BATTLES_STOCKAGE, BATTLES_MEMOIRE, BATTLES_CRYPTO,
    BATTLES_CARTE_ABSENTE, BATTLES_ABSENTE, BATTLES_CARTE_HORS_BATTLE,
    BATTLES_CARTES_NON_ELIGIBLES, BATTLES_CARTE_INACTIVE, BATTLES_CARTE_ARCHIVEE,
    BATTLES_EN_COURS, BATTLES_VOTE_INTERDIT, BATTLES_VOTE_DEJA_ENREGISTRE } BattlesResultat;
typedef struct {
    uint64_t id, id_battle_precedente, carte_a, carte_b, gagnante;
    char createur[33];
    int64_t fin_prevue;
    unsigned limite_egalites;
    size_t votes_a, votes_b, egalites;
    BattleFin type_fin;
} BattleVue;
typedef struct {
    uint64_t id_battle;
    uint64_t id_carte;
} BattleVoteVue;
typedef struct {
    void *contexte;
    /* Read UTC seconds under the chain mutex. NULL uses the system clock. */
    int64_t (*maintenant)(void *);
    /* Commit one block in the format documented in docs/architecture.md.
     * Return 1 after durable commit. Failure adds no block. Avoid modifying
     * projected state or reacquiring locks. */
    CartesEnregistrer enregistrer;
    /* Optionally notify the owner after opening the battle and releasing both
     * locks. The RM-27 context is available through battles_lire. */
    void (*informer)(void *, const char *proprietaire, uint64_t id_battle);
    /* Notify after closing the battle and releasing all locks. Pass the closed
     * battle view and affected losing-card recommendations for the pushes
     * documented in docs/socket.md. */
    void (*informer_fin)(void *, const BattleVue *battle,
        const RecommandationTransfert *transferts, size_t nb_transferts);
    /* Optional periodic maintenance, called under the chain lock only. */
    void (*entretien_periodique)(void);
} BattlesServices;
/**
 * Creates one battle controller per chain with distinct chain and state locks. Keep borrowed
 * cards and dependencies alive through destruction. The timer starts separately after verified
 * replay
 *
 * @param s borrowed session registry
 * @param verrou_chaine chain lock for validation and persistence
 * @param verrou_etat distinct shared state lock
 * @param r borrowed recommendation controller
 * @param services clock, persistence and notification callbacks
 * @return new battle controller, or NULL on invalid input or allocation failure
 */
Battles *battles_creer(Comptes *, CRYPTO_RWLOCK *verrou_chaine,
    CRYPTO_RWLOCK *verrou_etat, Recommandations *, BattlesServices);
/**
 * Stops the timer, releases reservations and frees battles and votes. Borrowed cards,
 * sessions, recommendations and the lock must remain alive until destruction completes
 *
 * @param b battle controller to destroy
 */
void battles_detruire(Battles *);
/**
 * Opens a battle using the legacy refusal groups. Use battles_lancer_detail for exact RM-31
 * errors
 *
 * @param b battle controller
 * @param connexion requester's connection
 * @param a first card
 * @param c second card
 * @param id required output for the new battle ID, set to zero on refusal
 * @return BATTLES_OK on success, or a battle error that groups several refusal causes
 */
BattlesResultat battles_lancer(Battles *, Connexion, Carte *, Carte *, uint64_t *id);
/**
 * Casts a vote using the legacy refusal groups. Use battles_voter_detail for exact RM-31
 * errors
 *
 * @param b battle controller
 * @param connexion voter's connection
 * @param battle battle ID
 * @param carte ID of the card receiving the vote
 * @return BATTLES_OK on success, or a vote error that groups several refusal causes
 */
BattlesResultat battles_voter(Battles *, Connexion, uint64_t battle, uint64_t carte);
/**
 * Validates and opens a battle with detailed results for RM-31 protocol errors
 *
 * @param b battle controller
 * @param connexion requester's connection
 * @param a first card, or NULL if missing
 * @param c second card, or NULL if missing
 * @param id required output for the new battle ID, set to zero on refusal
 * @return BATTLES_OK on success, or a detailed battle error
 */
BattlesResultat battles_lancer_detail(Battles *, Connexion, Carte *, Carte *, uint64_t *id);
/**
 * Records a vote with detailed results for RM-31 protocol errors
 *
 * @param b battle controller
 * @param connexion voter's connection
 * @param battle battle ID
 * @param carte ID of the card receiving the vote
 * @return BATTLES_OK on success, or a detailed vote error
 */
BattlesResultat battles_voter_detail(Battles *, Connexion, uint64_t battle, uint64_t carte);
/**
 * Copies a battle view under the state read lock and derives its tie count from the
 * predecessor chain
 *
 * @param b battle controller
 * @param id battle ID
 * @param vue output view
 * @return 1 if the view was copied, 0 otherwise
 */
int battles_lire(Battles *, uint64_t id, BattleVue *);
/**
 * Enumerates all battles under the state read lock for GET_CONTEXT
 *
 * @param b battle controller
 * @param sortie optional output array of battle views
 * @param capacite capacity of the output array
 * @return total number of battles
 */
size_t battles_lister(Battles *, BattleVue *sortie, size_t capacite);
/**
 * Lists a user's votes under the state read lock and matches the username case-insensitively
 *
 * @param b battle controller
 * @param pseudo voter's username
 * @param sortie optional output array of votes
 * @param capacite capacity of the output array
 * @return total number of votes cast by the user
 */
size_t battles_lister_votes(Battles *, const char *pseudo, BattleVoteVue *sortie, size_t capacite);
/** Lists battles while the caller holds the state lock. */
size_t battles_lister_verrouillees(Battles *, BattleVue *sortie, size_t capacite);
/** Lists the user's votes while the caller holds the state lock. */
size_t battles_lister_votes_verrouilles(Battles *, const char *pseudo, BattleVoteVue *sortie,
                                        size_t capacite);
/**
 * Updates parameters for future openings without changing existing recorded deadlines or tie
 * limits
 *
 * @param b battle controller
 * @param duree duration of new battles in seconds
 * @param limite tie limit for new battles
 * @return 1 on success, 0 if the controller is missing or the duration is zero
 */
int battles_parametrer(Battles *, unsigned duree, unsigned limite);
/**
 * Configures the RM-26 database retry delay. The default is BATTLES_DELAI_RETRY_BDD (5
 * seconds)
 *
 * @param b battle controller
 * @param delai_retry_bdd retry delay in seconds
 * @return 1 on success, 0 if the controller is missing or the delay is zero
 */
int battles_parametrer_retry(Battles *, unsigned delai_retry_bdd);
/**
 * Rechecks deadlines under the chain mutex and retries pending tie relaunches. Respect the
 * RM-26 database retry interval after a storage failure, and dispatch notifications after
 * releasing all locks
 *
 * @param b battle controller
 * @return BATTLES_OK when processing succeeds, or a battle error
 */
BattlesResultat battles_expirer(Battles *);
/**
 * Closes overdue restored battles before starting the timer worker. Call only after successful
 * blockchain verification and complete replay. If the first pass returns BATTLES_STOCKAGE, the
 * worker still starts and retries under RM-26
 *
 * @param b battle controller
 * @return 1 if the worker starts, 0 otherwise
 */
int battles_demarrer_timer(Battles *);
/**
 * Requests timer shutdown under the state lock and joins the worker before releasing its
 * resources
 *
 * @param b battle controller
 */
void battles_arreter_timer(Battles *);
/**
 * Replays the four documented battle block formats in global chain order. Replay other actions
 * through their own controllers in the same order. Call after chain verification and before
 * clients or the timer start. No persistence, notification or fresh randomness occurs
 *
 * @param b battle controller
 * @param bloc verified block payload
 * @param a first card for a battle opening
 * @param b second card for a battle opening
 * @return BATTLES_OK on success, or a replay error
 */
BattlesResultat battles_rejouer(Battles *, const char *bloc, Carte *a, Carte *b);
#endif
