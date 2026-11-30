#ifndef BATTLE_H
#define BATTLE_H
#include "controleur/recommandation.h"

#define BATTLES_DUREE 60
#define BATTLES_LIMITE_EGALITES 5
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
    int64_t fin_prevue;
    unsigned limite_egalites;
    size_t votes_a, votes_b, egalites;
    BattleFin type_fin;
} BattleVue;
typedef struct {
    void *contexte;
    /* UTC secondes. NULL utilise time(NULL). Appele SOUS verrou. */
    int64_t (*maintenant)(void *);
    /* Append durable d'UN bloc au format docs/architecture.md.
     * Retour 1 seulement apres commit ; echec = aucun bloc ajoute.
     * Le callback ne modifie pas les projections et ne reprend pas le verrou. */
    CartesEnregistrer enregistrer;
    /* Notification apres ouverture, sous verrou, sans reentrance.
     * Facultatif : le contexte RM-27 se lit via battles_lire. */
    void (*informer)(void *, const char *proprietaire, uint64_t id_battle);
} BattlesServices;
/* Une instance, meme verrou et memes recommandations que les autres modules.
 * Les cartes empruntees doivent survivre au controleur. Lifecycle sans clients.
 * Le constructeur n'ouvre aucun thread : rejouer d'abord la chaine verifiee. */
Battles *battles_creer(Comptes *, CRYPTO_RWLOCK *, Recommandations *, BattlesServices);
void battles_detruire(Battles *);
BattlesResultat battles_lancer(Battles *, Connexion, Carte *, Carte *, uint64_t *id);
BattlesResultat battles_voter(Battles *, Connexion, uint64_t battle, uint64_t carte);
/* Detailed results for command handling. Card pointers may be NULL after lookup. */
BattlesResultat battles_lancer_detail(Battles *, Connexion, Carte *, Carte *, uint64_t *id);
BattlesResultat battles_voter_detail(Battles *, Connexion, uint64_t battle, uint64_t carte);
int battles_lire(Battles *, uint64_t id, BattleVue *);
/* Parametres des futures ouvertures ; ne touche pas aux echeances existantes. */
int battles_parametrer(Battles *, unsigned duree, unsigned limite);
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
