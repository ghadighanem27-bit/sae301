/**
 * @file persistance.h
 * @brief Persistence module: the only part of the server that talks to PostgreSQL.
 */
#ifndef PERSISTANCE_H
#define PERSISTANCE_H
 
#include "blockchain.h"
#include "controleur/compte.h"

/* Access PostgreSQL from the startup/shutdown thread or while holding the
 * controller's chain lock. Account-cache lookups use their own synchronization. */
 
/**All functions that can fail return either DB_OK or DB_ERR.
This is more readable than writing 0 and -1 everywhere.*/

#define PERSISTANCE_OK       0
#define PERSISTANCE_ERREUR  -1
#define PERSISTANCE_INDISPONIBLE -2
 
/**
 * Connects to PostgreSQL. NULL means "use $SAE_DB_CONNINFO, else a local default".
 * On failure the server runs without database (memory-only mode).
 */
int  persistance_connecter(const char *chaine_connexion);
void persistance_fermer(void);

/** Performs a periodic health check and reconnects a lost PostgreSQL session. */
void persistance_entretenir(void);
 
/** Returns 1 if the server runs without database. */
int  persistance_sans_base(void);
 
/** Saves a mined block and its effects in one transaction. Call it before adding the block in RAM. */
int  persistance_sauvegarder_bloc(const Bloc *bloc);
 
/**
 * Loads all blocks into bc (premier, dernier, taille). bc->difficulte is not touched.
 * Returns the block count (0 if empty), PERSISTANCE_INDISPONIBLE on a SQL
 * read failure or PERSISTANCE_ERREUR on allocation failure. Release with bc_liberer().
 */
int  persistance_charger_chaine(Blockchain *bc);
 
/**
 * Verifies the stored chain and compares its SQL replay with the derived tables
 * in one transaction. If necessary, or if forcer is set, replaces the tables.
 * The stored chain must match the controller's chain. On an integrity error,
 * verification contains the first anomaly. On success, reconstruit reports
 * whether the tables were replaced.
 */
int persistance_synchroniser_etat(const Blockchain *bc, int forcer,
                                ResultatVerif *verification, int *reconstruit);
 
/** Loads saved account records into memory before serving requests. */
int persistance_charger_comptes(void);

/** Adapter for account lookup in memory and registration in the active storage mode. */
ComptesStockage persistance_stockage_comptes(void);

/** Visits a snapshot of registered names outside the account lock. */
int persistance_lister_comptes(int (*visiter)(void *, const char *), void *contexte);
 
#ifdef SAE_TESTING
/** TESTS ONLY: empties every table. */
int  persistance_tout_vider(void);
#endif
 
#endif /* PERSISTANCE_H */
