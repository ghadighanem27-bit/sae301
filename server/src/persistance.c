/**
 * @file persistance.c
 * @brief Saves blocks and accounts in PostgreSQL and loads them back 
*/
#include "persistance.h"
 
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
 
 
const char *bd_chaine_connexion_defaut(void) {
    const char *valeur_env = getenv("SAE_DB_CONNINFO");
 
    if (valeur_env != NULL && valeur_env[0] != '\0') {
        return valeur_env;
    }
    /* The password is read from the environment variable PGPASSWORD. */
    return "host=localhost port=5432 dbname=sae_db user=sae301 connect_timeout=5";

}
 
int bd_connecter(const char *chaine_connexion) {
    g_connexion = PQconnectdb(chaine_connexion);
    if (PQstatus(g_connexion) != CONNECTION_OK) {
        fprintf(stderr, "[db] connection failed: %s", PQerrorMessage(g_connexion));
        PQfinish(g_connexion);
        g_connexion = NULL;
        g_memoire_seule = 1;
        return DB_ERR;
    }
    g_memoire_seule = 0;
    return DB_OK;

}
 
void bd_fermer(void) {
    if (g_connexion != NULL) {
        PQfinish(g_connexion);
        g_connexion = NULL;
    }
    g_memoire_seule = 1;

}
 
int bd_est_en_memoire_seule(void) {
    return g_memoire_seule;

}


/** Returns 1 if the connection works (tries to reconnect if it was lost). */
static int connexion_est_prete(void) {
    if (g_memoire_seule) {
        return 0;
    }
    if (PQstatus(g_connexion) != CONNECTION_OK) {
        PQreset(g_connexion);
    }
    return PQstatus(g_connexion) == CONNECTION_OK;

}

/** Adds the user in the table `utilisateur` if it is not there yet. */
static int assurer_utilisateur(const char *pseudo) {
    const char *parametres[] = { pseudo };
    return executer_sql("INSERT INTO utilisateur(pseudo) VALUES($1) ON CONFLICT DO NOTHING", 1, params);

}