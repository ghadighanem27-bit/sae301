/**
 * @file persistance.h
 * @brief Persistence module: the only part of the server that talks to PostgreSQL.
 */
#ifndef PERSISTANCE_H
#define PERSISTANCE_H
 
#include "blockchain.h"
#include "controleur/compte.h"
 
#define DB_OK   0   /*All functions that can fail return either DB_OK or DB_ERR. This is more readable than writing 0 and -1 everywhere.*/
#define DB_ERR -1

const char *db_default_conninfo(void);
 
int  db_connect(const char *conninfo);
 
void db_close(void);