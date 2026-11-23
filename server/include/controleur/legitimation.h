#ifndef LEGITIMATION_H
#define LEGITIMATION_H
#include "controleur/carte.h"
#include "reseau.h"
#include <openssl/crypto.h>

/* RM-19, RM-20, RM-21 : controleur metier, sans traitement de sockets. */
typedef struct Legitimations Legitimations;
typedef enum { LEGITIMATION, REVENDICATION, AUTHENTIFICATION } LegitimationType;
typedef enum {
    LEGITIMATIONS_OK, LEGITIMATIONS_INVALIDES, LEGITIMATIONS_NON_AUTHENTIFIE,
    LEGITIMATIONS_CARTE_ABSENTE, LEGITIMATIONS_NON_LEGITIME,
    LEGITIMATIONS_CARTE_INACTIVE, LEGITIMATIONS_CARTE_ARCHIVEE,
    LEGITIMATIONS_DEJA_LEGITIME, LEGITIMATIONS_AUTRE_VILLE,
    LEGITIMATIONS_DEJA_PROPRIETAIRE, LEGITIMATIONS_BATTLE_EN_COURS,
    LEGITIMATIONS_DEJA_AUTHENTIFIEE, LEGITIMATIONS_STOCKAGE,
    LEGITIMATIONS_MEMOIRE
} LegitimationsResultat;

/* Inscrit durablement UN bloc dont les donnees sont exactement action.
 * 1 = succes, hash recoit les 64 chiffres hexadecimaux du hash REEL du bloc
 * suivi de NUL. 0 = aucun bloc ajoute. Le controleur ne fabrique aucun sceau.
 * Callback synchrone sous verrou : ne pas reentrer ni modifier les cartes. */
typedef int (*LegitimationsEnregistrer)(void *contexte, const char *action,
    size_t octets, char hash[65]);

typedef struct {
    LegitimationType type;
    char auteur[33];
    uint64_t carte_id;
    char hash[65];
} LegitimationVue;

/* Une instance par chaine. Meme verrou partage que recommandations/battles.
 * Les cartes empruntees doivent survivre au controleur. Toute modification
 * externe des cartes utilise ce verrou. Les operations publiques le prennent
 * elles-memes ; ne pas les appeler en le detenant deja. Lifecycle sans clients.
 * sessions sert uniquement a lire l'identite authentifiee, jamais les sockets. */
Legitimations *legitimations_creer(Comptes *sessions, CRYPTO_RWLOCK *verrou,
    LegitimationsEnregistrer enregistrer, void *contexte);
void legitimations_detruire(Legitimations *);
LegitimationsResultat legitimations_legitimer(Legitimations *, Connexion, Carte *);
LegitimationsResultat legitimations_revendiquer(Legitimations *, Connexion, Carte *);
/* sceau obligatoire ; vide en cas de refus. */
LegitimationsResultat legitimations_authentifier(Legitimations *, Connexion,
    Carte *, char sceau[65]);
int legitimations_est_legitime(Legitimations *, const char *pseudo, uint64_t carte);
/* Lecture destinee aux autres controleurs (notamment RM-22), SOUS le verrou
 * partage deja detenu. La legitimite reste attachee a la carte archivee. */
int legitimations_est_legitime_verrouillees(const Legitimations *,
    const char *pseudo, uint64_t carte);
/* Historique chronologique des actions, sans pointeur emprunte en sortie. */
int legitimations_lire(Legitimations *, size_t index, LegitimationVue *);
/* Rejeu uniquement apres verification de la chaine, dans son ordre global,
 * cartes et battles deja rejouees jusqu'au bloc precedent. Aucun stockage
 * ni session ni hasard. hash est celui du bloc verifie, termine par NUL. */
LegitimationsResultat legitimations_rejouer(Legitimations *, const char *action,
    const char *hash, Carte *);
#endif
