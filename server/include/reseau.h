#ifndef RESEAU_H
#define RESEAU_H
#include "controleur/compte.h"
typedef struct Comptes Comptes;
typedef uint64_t Connexion;
/* Transport adapter: synchronously send the complete error frame (including
 * transport framing) then close, even if sending fails. Socket ownership
 * transfers to this module on accepter; all closes go through deconnecter.
 * On peer EOF call deconnecter too. Do not close/reuse sockets independently.
 * Callback is serialized under the lock; must not reenter or block indefinitely.
 */
typedef void (*ComptesFermer)(void *, uintptr_t socket, const char *erreur);
Comptes *comptes_creer(ComptesStockage stockage, ComptesFermer fermer, void *transport);
/* Destroy only after stopping workers; closes remaining connections. */
void comptes_detruire(Comptes *c);
/* maintenant: monotonic seconds, same clock for every call. Call expirer from
 * the event loop at least once per second, even without incoming traffic.
 * Tokens never reuse a slot identity. All public state operations are locked.
 */
ComptesResultat comptes_accepter(Comptes *c, uintptr_t socket, uint64_t maintenant, Connexion *id);
void comptes_expirer(Comptes *c, uint64_t maintenant);
ComptesResultat comptes_authentifier(Comptes *c, Connexion id,
    const char *pseudo, const char *mot_de_passe, uint64_t maintenant);
/* COMPTES_DEJA_CONNECTE: caller sends COMPTES_ERREUR_CONNECTE via parser,
 * without closing the socket; it still occupies a connection slot.
 * Use ONE shared Comptes instance for the whole TCP server.
 */
void comptes_deconnecter(Comptes *c, Connexion id);
size_t comptes_connexions(Comptes *c);
/* Copies session identity only; never exposes credentials to client modules. */
int comptes_session(Comptes *c, Connexion id, char pseudo[33]);
/* RM-08 parameters: simultaneous connections and authentication delay (s). */
#define COMPTES_MAX_CONNEXIONS 20
#define COMPTES_DELAI_AUTHENTIFICATION 60
#define COMPTES_ERREUR_COMPLET "ERROR|503|Serveur complet"
#define COMPTES_ERREUR_EXPIRE "ERROR|408|D\303\251lai d\303\251pass\303\251"
#define COMPTES_ERREUR_CONNECTE "ERROR|409|Utilisateur d\303\251j\303\240 connect\303\251"
#endif
