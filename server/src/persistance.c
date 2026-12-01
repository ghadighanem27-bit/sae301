/**
 * @file persistance.c
 * @brief Saves blocks and accounts in PostgreSQL and loads them back 
*/
#include "persistance.h"
 
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
 
 
const char *db_default_conninfo(void)
{
    const char *env_value = getenv("SAE_DB_CONNINFO");
 
    if (env_value != NULL && env_value[0] != '\0') {
        return env_value;
    }
    /* The password is read from the environment variable PGPASSWORD. */
    return "host=localhost port=5432 dbname=sae_db user=sae301 connect_timeout=5";
}
 
int db_connect(const char *connection_string)
{
    g_connection = PQconnectdb(connection_string);
    if (PQstatus(g_connection) != CONNECTION_OK) {
        fprintf(stderr, "[db] connection failed: %s", PQerrorMessage(g_connection));
        PQfinish(g_connection);
        g_connection = NULL;
        g_memory_only = 1;
        return DB_ERR;
    }
    g_memory_only = 0;
    return DB_OK;
}
 
void db_close(void)
{
    if (g_connection != NULL) {
        PQfinish(g_connection);
        g_connection = NULL;
    }
    g_memory_only = 1;
}
 
