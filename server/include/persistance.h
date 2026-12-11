/**
 * @file persistance.h
 * @brief Persistence module: the only part of the server that talks to PostgreSQL.
 */
#ifndef PERSISTANCE_H
#define PERSISTANCE_H
 
#include "blockchain.h"
#include "controleur/carte.h"
#include "controleur/compte.h"
 
/**All functions that can fail return either DB_OK or DB_ERR.
This is more readable than writing 0 and -1 everywhere.*/

#define PERSISTANCE_OK       0
#define PERSISTANCE_ERREUR  -1
 
/**
 * Connects to PostgreSQL. NULL means "use $SAE_DB_CONNINFO, else a local default".
 * On failure the server runs without database (memory-only mode).
 */
int  persistance_connecter(const char *chaine_connexion);
void persistance_fermer(void);
 
/** Returns 1 if the server runs without database. */
int  persistance_sans_base(void);
 
/** Saves a mined block and its effects in one transaction. Call it before adding the block in RAM. */
int  persistance_sauvegarder_bloc(const Bloc *bloc);
 
/**
 * Loads all blocks into bc (premier, dernier, taille). bc->difficulte is not touched.
 * Returns the block count (0 if empty) or PERSISTANCE_ERREUR. Release with bc_liberer().
 */
int  persistance_charger_chaine(Blockchain *bc);
 
/** Recomputes the state tables from the chain. */
int  persistance_reconstruire_etat(const Blockchain *bc);
 
/** Adapter for the accounts module: find / insert an account in PostgreSQL. */
ComptesStockage persistance_stockage_comptes(void);

/** Visits the current cards. The card strings are valid only during the callback.
 * The callback returns 1 to continue, or 0 to stop with an error. */
int persistance_lister_cartes(int (*visiter)(void *, const CarteVue *, size_t), void *contexte);
 
#ifdef SAE_TESTING
/** TESTS ONLY: empties every table. */
int  persistance_tout_vider(void);
#endif
 
#endif /* PERSISTANCE_H */
