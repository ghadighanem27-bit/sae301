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
    /* UTC seconds. NULL uses time(NULL). Called under chain mutex. */
    int64_t (*maintenant)(void *);
    /* Durable append of ONE block matching docs/architecture.md.
     * Return 1 only after commit; failure adds no block.
     * Callback must not mutate projections or reacquire locks. */
    CartesEnregistrer enregistrer;
    /* Post-opening notification invoked outside all locks (after releasing
     * verrou_chaine and verrou_etat). Optional: RM-27 context is read via battles_lire. */
    void (*informer)(void *, const char *proprietaire, uint64_t id_battle);
    /* Post-closing notification invoked outside all locks, providing the closed
     * battle view and the affected loser recommendations for docs/socket.md pushes. */
    void (*informer_fin)(void *, const BattleVue *battle,
        const RecommandationTransfert *transferts, size_t nb_transferts);
} BattlesServices;
/* One instance per chain, with distinct verrou_chaine (validation/mining/SQL)
 * and verrou_etat (brief RAM projection writes and concurrent reads).
 * Borrowed cards must outlive the controller. Lifecycle is quiescent.
 * Constructor starts no thread: replay the verified chain first. */
Battles *battles_creer(Comptes *, CRYPTO_RWLOCK *verrou_chaine,
    CRYPTO_RWLOCK *verrou_etat, Recommandations *, BattlesServices);
void battles_detruire(Battles *);
/* Historical wrappers that group several refusal causes into BATTLES_CONFLIT /
 * BATTLES_INVALIDES. For exact RM-31 protocol errors, callers and the parser MUST
 * use battles_lancer_detail and battles_voter_detail below. */
BattlesResultat battles_lancer(Battles *, Connexion, Carte *, Carte *, uint64_t *id);
BattlesResultat battles_voter(Battles *, Connexion, uint64_t battle, uint64_t carte);
/* Detailed results for protocol command handling (exact RM-31 error mapping).
 * Card pointers may be NULL after lookup. */
BattlesResultat battles_lancer_detail(Battles *, Connexion, Carte *, Carte *, uint64_t *id);
BattlesResultat battles_voter_detail(Battles *, Connexion, uint64_t battle, uint64_t carte);
int battles_lire(Battles *, uint64_t id, BattleVue *);
/* Enumerate all battles under verrou_etat (read) for GET_CONTEXT.
 * Copies up to capacite entries into sortie (when non-NULL) and returns total count. */
size_t battles_lister(Battles *, BattleVue *sortie, size_t capacite);
/* Enumerate votes cast by pseudo (case-insensitive) under verrou_etat (read) for GET_CONTEXT.
 * Copies up to capacite entries into sortie (when non-NULL) and returns total count. */
size_t battles_lister_votes(Battles *, const char *pseudo, BattleVoteVue *sortie, size_t capacite);
/* Parameters for future openings; does not alter existing deadlines or limits. */
int battles_parametrer(Battles *, unsigned duree, unsigned limite);
/* Configure RM-26 database retry interval in seconds (default BATTLES_DELAI_RETRY_BDD = 5). */
int battles_parametrer_retry(Battles *, unsigned delai_retry_bdd);
/* Tick sous le meme verrou que les clients. Reessaie aussi une relance dont
 * l'ecriture a echoue apres un resultat EGALITE durable. */
BattlesResultat battles_expirer(Battles *);
/* Appeler APRES verification et rejeu complet RM-25. Clot d'abord les battles
 * expirees, puis lance le thread (tick chaque seconde). Arret avant destruction. */
int battles_demarrer_timer(Battles *);
void battles_arreter_timer(Battles *);
/* Rejeu chronologique des quatre formats de blocs battle documentes.
 * Pas d'ecriture, notification ou hasard. a/b requis seulement pour LANCER.
 * Les autres actions (cartes, recommandations...) sont rejouees par leur module
 * dans le meme ordre global. Appeler sans clients ni timer. */
BattlesResultat battles_rejouer(Battles *, const char *bloc, Carte *a, Carte *b);
#endif
