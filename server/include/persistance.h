/**
 * @file persistance.h
 * @brief Persistence module: the only part of the server that talks to PostgreSQL.
 */
#ifndef PERSISTANCE_H
#define PERSISTANCE_H
 
#include "blockchain.h"
#include "controleur/compte.h"
 
/**All functions that can fail return either DB_OK or DB_ERR.
This is more readable than writing 0 and -1 everywhere.*/
#define DB_OK   0   
#define DB_ERR -1


/** Returns the connection string ($SAE_DB_CONNINFO or a local default). */
const char *bd_chaine_connexion_defaut(void);
 
/** Connects to PostgreSQL. On failure the server runs without database (memory-only mode). */
int  bd_connecter(const char *chaine_connexion);
 
/** Closes the connection. */
void bd_fermer(void);

/** Returns 1 if the server runs without database. */
int  bd_est_en_memoire_seule(void); 

#endif 