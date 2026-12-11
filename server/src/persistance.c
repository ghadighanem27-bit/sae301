/**
 * @file persistance.c
 * @brief Saves blocks and accounts in PostgreSQL and loads them back 
*/
#include "persistance.h"
 
#include <inttypes.h>
#include <libpq-fe.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
 
#define MAX_CHAMPS 16   /* maximum number of '|' separated fields in a block */
#define OID_TEXTE  25   /* PostgreSQL type "text": every parameter is sent as text */
 
static PGconn *g_connexion = NULL;                         /* the single connection */
static int g_sans_base = 1;                                /* 1 = no database */
static pthread_mutex_t g_verrou = PTHREAD_MUTEX_INITIALIZER;   /* one request at a time */

/* --------------------------------------- Connection --------------------------------------- */

int persistance_connecter(const char *chaine_connexion)
{
    if (chaine_connexion == NULL) {
        chaine_connexion = getenv("SAE_DB_CONNINFO");   /* the password comes from $PGPASSWORD */
    }
    if (chaine_connexion == NULL) {
        chaine_connexion = "host=localhost port=5432 dbname=sae_db user=sae301 connect_timeout=5";
    }
    g_connexion = PQconnectdb(chaine_connexion);
    g_sans_base = (PQstatus(g_connexion) != CONNECTION_OK);
    if (g_sans_base) {
        fprintf(stderr, "[bdd] pas de base de donnees, mode memoire seule : %s",
                PQerrorMessage(g_connexion));
        PQfinish(g_connexion);
        g_connexion = NULL;
        return PERSISTANCE_ERREUR;
    }
    return PERSISTANCE_OK;
}
 
void persistance_fermer(void)
{
    if (g_connexion != NULL) {
        PQfinish(g_connexion);
    }
    g_connexion = NULL;
    g_sans_base = 1;
}
 
int persistance_sans_base(void)
{
    return g_sans_base;
}
 
/** Returns 1 if the connection works (tries to reconnect if it was lost). */
static int connexion_prete(void)
{
    if (g_sans_base) {
        return 0;
    }
    if (PQstatus(g_connexion) != CONNECTION_OK) {
        PQreset(g_connexion);
    }
    return PQstatus(g_connexion) == CONNECTION_OK;
}


/* ----------------------------Helpers------------------------------------ */
 
/**
 * Runs one SQL command. The values are sent apart from the text and used as
 * $1, $2... in the query: they are never pasted in it (no SQL injection).
 */
static int executer_sql(const char *sql, int nombre, const char *const *parametres)
{
    Oid types[MAX_CHAMPS];
    PGresult *resultat;
    int reussi;
 
    for (int i = 0; i < nombre; i++) {
        types[i] = OID_TEXTE;   /* with explicit types, a query may ignore some parameters */
    }
    resultat = PQexecParams(g_connexion, sql, nombre, types, parametres, NULL, NULL, 0);
    reussi = (PQresultStatus(resultat) == PGRES_COMMAND_OK);
    if (!reussi) {
        fprintf(stderr, "[bdd] erreur SQL : %s", PQerrorMessage(g_connexion));
    }
    PQclear(resultat);
    return reussi ? PERSISTANCE_OK : PERSISTANCE_ERREUR;
}
 
/** Adds the user in the table `utilisateur` if it is not there yet. */
static int assurer_utilisateur(const char *pseudo)
{
    const char *parametres[] = { pseudo };
 
    return executer_sql("INSERT INTO utilisateur(pseudo) VALUES($1) ON CONFLICT DO NOTHING",
                        1, parametres);
}
 
/** Splits "A|B||C" in place. Empty fields are kept (strtok would skip them); missing fields are "". */
static void separer_champs(char *ligne, char **champs)
{
    int nombre = 0;
 
    for (int i = 0; i < MAX_CHAMPS; i++) {
        champs[i] = "";
    }
    champs[nombre++] = ligne;
    for (char *car = ligne; *car != '\0' && nombre < MAX_CHAMPS; car++) {
        if (*car == '|') {
            *car = '\0';
            champs[nombre++] = car + 1;
        }
    }
}


/* ----------------------------------- Effect of each action on the state tables -----------------------------------*/

 
/*
 * Parameters of every statement: $1 = block number, $2 = author, then the other
 * fields of the block: $3 = first argument of the action, $4 = second, and so on.
 * The value of a card is its number of active recommendations.
 */
#define RECALCULER_VALEUR(carte) \
    "UPDATE carte SET nb_recommandations = (SELECT count(*) FROM recommandation " \
    "WHERE id_carte=" carte "::int AND bloc_fin IS NULL) WHERE id_carte=" carte "::int"
 
static const struct {
    const char *action;
    const char *sql[7];   /* statements run in this order, ended by NULL */
} EFFETS[] = {
    { "GENESIS", { NULL } },
 
    /* CREATE_CARTE | author | card | title | city | country | description | image_url | image_credit */
    { "CREATE_CARTE", {
        "INSERT INTO carte(id_carte,createur,proprietaire,titre,ville,pays,description,image_url,"
        "credit_image,bloc_creation) "
        "VALUES($3::int,$2,$2,$4,$5,$6,$7,NULLIF($8,''),NULLIF($9,''),$1::int)", NULL } },
 
    /* RECOMMANDER | author | card */
    { "RECOMMANDER", {
        "INSERT INTO recommandation(bloc_creation,pseudo,id_carte) VALUES($1::int,$2,$3::int)",
        RECALCULER_VALEUR("$3"), NULL } },
 
    /* REPUDIER | author | card (the recommendation is ended, not deleted) */
    { "REPUDIER", {
        "UPDATE recommandation SET bloc_fin=$1::int "
        "WHERE pseudo=$2 AND id_carte=$3::int AND bloc_fin IS NULL",
        RECALCULER_VALEUR("$3"), NULL } },
 
    /* LANCER_BATTLE | author | battle | card_a | card_b | end_time | max_ties */
    { "LANCER_BATTLE", {
        "INSERT INTO battle(id_battle,createur_battle,carte_a,carte_b,fin_prevue,limite_egalites,"
        "bloc_debut) VALUES($3::int,$2,$4::int,$5::int,$6::bigint,$7::int,$1::int)", NULL } },
 
    /* RELANCER_BATTLE | author | battle | previous_battle | end_time (same cards as the previous one) */
    { "RELANCER_BATTLE", {
        "INSERT INTO battle(id_battle,createur_battle,carte_a,carte_b,id_battle_precedente,"
        "limite_egalites,fin_prevue,bloc_debut) "
        "SELECT $3::int, createur_battle, carte_a, carte_b, $4::int, limite_egalites, $5::bigint, $1::int "
        "FROM battle WHERE id_battle=$4::int", NULL } },
 
    /* VOTER_BATTLE | voter | battle | voted_card */
    { "VOTER_BATTLE", {
        "INSERT INTO vote(id_battle,pseudo,id_carte,bloc) VALUES($3::int,$2,$4::int,$1::int)", NULL } },
 
    /* RESULTAT_BATTLE | author | battle | end_type | winner_card | loser_card */
    { "RESULTAT_BATTLE", {
        /* 1. close the battle */
        "UPDATE battle SET statut='TERMINEE', type_fin=$4::type_fin, gagnant=$5::int, "
        "bloc_resultat=$1::int WHERE id_battle=$3::int",
        /* 2. the winner takes the active recommendations of the loser (no duplicates) */
        "INSERT INTO recommandation(bloc_creation,pseudo,id_carte) "
        "SELECT $1::int, r.pseudo, $5::int FROM recommandation r "
        "WHERE r.id_carte=$6::int AND r.bloc_fin IS NULL AND NOT EXISTS "
        "(SELECT 1 FROM recommandation g WHERE g.id_carte=$5::int AND g.pseudo=r.pseudo AND g.bloc_fin IS NULL)",
        /* 3. the loser's recommendations end, 4. the loser is archived, 5. it loses its badge */
        "UPDATE recommandation SET bloc_fin=$1::int WHERE id_carte=$6::int AND bloc_fin IS NULL",
        "UPDATE carte SET statut='ARCHIVEE', nb_recommandations=0 WHERE id_carte=$6::int",
        "UPDATE authentification SET bloc_fin=$1::int WHERE id_carte=$6::int AND bloc_fin IS NULL",
        RECALCULER_VALEUR("$5") } },
 
    /* Tie or cancelled battle (chosen in appliquer_bloc): the battle is closed, no card changes. */
    { "RESULTAT_SANS_GAGNANT", {
        "UPDATE battle SET statut='TERMINEE', type_fin=$4::type_fin, bloc_resultat=$1::int "
        "WHERE id_battle=$3::int", NULL } },
 
    /* LEGITIMATION | author | card */
    { "LEGITIMATION", {
        "INSERT INTO legitimation(pseudo,id_carte,bloc) VALUES($2,$3::int,$1::int)", NULL } },
 
    /* REVENDICATION | new_owner | card */
    { "REVENDICATION", {
        "INSERT INTO revendication(bloc,pseudo,id_carte) VALUES($1::int,$2,$3::int)",
        "UPDATE carte SET proprietaire=$2 WHERE id_carte=$3::int", NULL } },
 
    /* AUTHENTIFICATION | author | card */
    { "AUTHENTIFICATION", {
        "INSERT INTO authentification(id_carte,pseudo,bloc) VALUES($3::int,$2,$1::int)", NULL } },
 
    /* DESACTIVER_CARTE | author | card, and REACTIVER_CARTE | author | card */
    { "DESACTIVER_CARTE", { "UPDATE carte SET statut='INACTIVE' WHERE id_carte=$3::int", NULL } },
    { "REACTIVER_CARTE",  { "UPDATE carte SET statut='ACTIVE' WHERE id_carte=$3::int", NULL } },
};


/**
 * Applies one block to the state tables. Used when a block is saved AND when the
 * tables are rebuilt, so both always give the same result.
 */
static int appliquer_bloc(const Bloc *bloc)
{
    char ligne[TAILLE_DATA], numero_bloc[24];
    char *champs[MAX_CHAMPS];              /* champs[0] = action, champs[1] = author, champs[2...] = arguments */
    const char *parametres[MAX_CHAMPS];    /* $1 = block number, then champs[1], champs[2]... */
    const char *action;
 
    snprintf(ligne, sizeof ligne, "%s", bloc->data);   /* separer_champs() modifies its input */
    snprintf(numero_bloc, sizeof numero_bloc, "%" PRId64, bloc->id_bloc);
    separer_champs(ligne, champs);
    parametres[0] = numero_bloc;
    for (int i = 1; i < MAX_CHAMPS; i++) {
        parametres[i] = champs[i];
    }
 
    action = champs[0];
    if (strcmp(action, "RESULTAT_BATTLE") == 0 &&
        (strcmp(champs[3], "EGALITE") == 0 || strcmp(champs[3], "ANNULATION") == 0)) {
        action = "RESULTAT_SANS_GAGNANT";
    }
    if (strcmp(champs[1], "SERVEUR") != 0 && assurer_utilisateur(champs[1]) != PERSISTANCE_OK) {
        return PERSISTANCE_ERREUR;
    }
    for (size_t i = 0; i < sizeof EFFETS / sizeof EFFETS[0]; i++) {
        if (strcmp(action, EFFETS[i].action) == 0) {
            for (int s = 0; EFFETS[i].sql[s] != NULL; s++) {
                if (executer_sql(EFFETS[i].sql[s], MAX_CHAMPS, parametres) != PERSISTANCE_OK) {
                    return PERSISTANCE_ERREUR;
                }
            }
            return PERSISTANCE_OK;
        }
    }
    fprintf(stderr, "[bdd] action inconnue '%s' dans le bloc %s\n", action, numero_bloc);
    return PERSISTANCE_ERREUR;
}
 
/* ---------------------------Blocks------------------------------------ */
 
static int inserer_bloc(const Bloc *bloc)
{
    char id[24], horodatage[24], nonce[24];
    const char *parametres[] = { id, horodatage, bloc->data, bloc->prev_hash, nonce, bloc->hash };
 
    snprintf(id, sizeof id, "%" PRId64, bloc->id_bloc);
    snprintf(horodatage, sizeof horodatage, "%" PRId64, bloc->horodatage);
    snprintf(nonce, sizeof nonce, "%" PRId64, bloc->nonce);
    return executer_sql("INSERT INTO blockchain(id_bloc,horodatage,data,prev_hash,nonce,hash) "
                        "VALUES($1::bigint,$2::bigint,$3,$4,$5::bigint,$6)", 6, parametres);
}
 
int persistance_sauvegarder_bloc(const Bloc *bloc)
{
    int retour = PERSISTANCE_ERREUR;
 
    if (g_sans_base) {
        return PERSISTANCE_OK;
    }
    pthread_mutex_lock(&g_verrou);
    if (connexion_prete() && executer_sql("BEGIN", 0, NULL) == PERSISTANCE_OK) {
        /* The block goes first: the state tables point to it. */
        if (inserer_bloc(bloc) == PERSISTANCE_OK && appliquer_bloc(bloc) == PERSISTANCE_OK &&
            executer_sql("COMMIT", 0, NULL) == PERSISTANCE_OK) {
            retour = PERSISTANCE_OK;
        } else {
            executer_sql("ROLLBACK", 0, NULL);   /* nothing is saved */
        }
    }
    pthread_mutex_unlock(&g_verrou);
    return retour;
}
 
/** Frees a list of blocks (used when the loading fails half-way). */
static void liberer_blocs(Bloc *premier)
{
    while (premier != NULL) {
        Bloc *suivant = premier->suivant;   /* read it before the free() */
        free(premier);
        premier = suivant;
    }
}
 
int persistance_charger_chaine(Blockchain *bc)
{
    PGresult *resultat = NULL;
    int nombre_blocs = PERSISTANCE_ERREUR;
 
    bc->premier = NULL;
    bc->dernier = NULL;
    bc->taille = 0;
    if (g_sans_base) {
        return PERSISTANCE_ERREUR;
    }
    pthread_mutex_lock(&g_verrou);
    if (connexion_prete()) {
        resultat = PQexec(g_connexion, "SELECT id_bloc,horodatage,data,prev_hash,nonce,hash "
                                       "FROM blockchain ORDER BY id_bloc");
    }
    if (resultat != NULL && PQresultStatus(resultat) == PGRES_TUPLES_OK) {
        nombre_blocs = PQntuples(resultat);
        for (int ligne = 0; ligne < nombre_blocs; ligne++) {
            Bloc *bloc = calloc(1, sizeof(Bloc));   /* calloc: suivant is NULL */
 
            if (bloc == NULL) {
                liberer_blocs(bc->premier);
                bc->premier = bc->dernier = NULL;
                nombre_blocs = PERSISTANCE_ERREUR;
                break;
            }
            /* Columns, in order: id_bloc, horodatage, data, prev_hash, nonce, hash. */
            bloc->id_bloc = strtoimax(PQgetvalue(resultat, ligne, 0), NULL, 10);
            bloc->horodatage = strtoimax(PQgetvalue(resultat, ligne, 1), NULL, 10);
            snprintf(bloc->data, sizeof bloc->data, "%s", PQgetvalue(resultat, ligne, 2));
            snprintf(bloc->prev_hash, sizeof bloc->prev_hash, "%s", PQgetvalue(resultat, ligne, 3));
            bloc->nonce = strtoimax(PQgetvalue(resultat, ligne, 4), NULL, 10);
            snprintf(bloc->hash, sizeof bloc->hash, "%s", PQgetvalue(resultat, ligne, 5));
            if (bc->dernier == NULL) {
                bc->premier = bloc;
            } else {
                bc->dernier->suivant = bloc;
            }
            bc->dernier = bloc;
        }
        if (nombre_blocs != PERSISTANCE_ERREUR) {
            bc->taille = nombre_blocs;
        }
    }
    PQclear(resultat);   /* safe even if resultat is NULL */
    pthread_mutex_unlock(&g_verrou);
    return nombre_blocs;
}
 
int persistance_reconstruire_etat(const Blockchain *bc)
{
    int retour = PERSISTANCE_ERREUR;
 
    if (g_sans_base) {
        return PERSISTANCE_OK;
    }
    pthread_mutex_lock(&g_verrou);
    if (connexion_prete() && executer_sql("BEGIN", 0, NULL) == PERSISTANCE_OK) {
        /* Empty the state tables, never blockchain, utilisateur or compte. */
        retour = executer_sql("TRUNCATE vote, recommandation, authentification, revendication, "
                              "legitimation, battle, carte", 0, NULL);
        for (const Bloc *bloc = bc->premier; retour == PERSISTANCE_OK && bloc != NULL;
             bloc = bloc->suivant) {
            retour = appliquer_bloc(bloc);
        }
        if (retour == PERSISTANCE_OK) {
            retour = executer_sql("COMMIT", 0, NULL);
        }
        if (retour != PERSISTANCE_OK) {
            executer_sql("ROLLBACK", 0, NULL);   /* the old tables stay as they were */
        }
    }
    pthread_mutex_unlock(&g_verrou);
    return retour;
}


/* ---------------------------------------------------------------- */
/* Accounts (adapter expected by controleur/compte.h)                */
/* The salt and the password hash are stored as hexadecimal text.    */
/* ---------------------------------------------------------------- */
 
static void vers_hex(const unsigned char *octets, size_t nombre, char *hex)
{
    for (size_t i = 0; i < nombre; i++) {
        sprintf(hex + 2 * i, "%02x", octets[i]);
    }
}
 
static int depuis_hex(const char *hex, unsigned char *octets, size_t nombre)
{
    for (size_t i = 0; i < nombre; i++) {
        unsigned int valeur;
 
        if (sscanf(hex + 2 * i, "%2x", &valeur) != 1) {
            return PERSISTANCE_ERREUR;
        }
        octets[i] = (unsigned char)valeur;
    }
    return PERSISTANCE_OK;
}
 
/** Callback "trouver": 1 found, 0 absent, -1 failure. The key is the lowercase pseudo. */
static int trouver_compte(void *contexte_inutilise, const char *cle, Compte *trouve)
{
    const char *parametres[] = { cle };
    PGresult *resultat = NULL;
    int retour = -1;
 
    (void)contexte_inutilise;
    if (g_sans_base) {
        return -1;
    }
    pthread_mutex_lock(&g_verrou);
    if (connexion_prete()) {
        resultat = PQexecParams(g_connexion,
                                "SELECT pseudo, sel, hash_mdp FROM compte "
                                "WHERE lower(pseudo COLLATE \"C\")=$1",
                                1, NULL, parametres, NULL, NULL, 0);
    }
    if (resultat != NULL && PQresultStatus(resultat) == PGRES_TUPLES_OK) {
        if (PQntuples(resultat) == 0) {
            retour = 0;
        } else {
            snprintf(trouve->pseudo, sizeof trouve->pseudo, "%s", PQgetvalue(resultat, 0, 0));
            if (depuis_hex(PQgetvalue(resultat, 0, 1), trouve->sel, sizeof trouve->sel) == PERSISTANCE_OK &&
                depuis_hex(PQgetvalue(resultat, 0, 2), trouve->hash, sizeof trouve->hash) == PERSISTANCE_OK) {
                retour = 1;
            }
        }
    }
    PQclear(resultat);
    pthread_mutex_unlock(&g_verrou);
    return retour;
}
 
/** Callback "inserer": 1 saved, 0 duplicate, -1 failure. */
static int inserer_compte(void *contexte_inutilise, const char *cle, const Compte *compte)
{
    char sel_hex[2 * sizeof compte->sel + 1], hash_hex[2 * sizeof compte->hash + 1];
    const char *parametres[] = { cle, compte->pseudo, hash_hex, sel_hex };
    int retour = -1;
 
    (void)contexte_inutilise;
    if (g_sans_base) {
        return -1;
    }
    vers_hex(compte->sel, sizeof compte->sel, sel_hex);
    vers_hex(compte->hash, sizeof compte->hash, hash_hex);
 
    pthread_mutex_lock(&g_verrou);
    if (connexion_prete() && executer_sql("BEGIN", 0, NULL) == PERSISTANCE_OK) {
        /* Serialize the case-insensitive check and insert without a schema change. */
        if (executer_sql("LOCK TABLE compte IN SHARE ROW EXCLUSIVE MODE", 0, NULL) == PERSISTANCE_OK &&
            assurer_utilisateur(compte->pseudo) == PERSISTANCE_OK) {
            /* ON CONFLICT DO NOTHING: 0 inserted row means that the account already exists. */
            PGresult *resultat = PQexecParams(g_connexion,
                "INSERT INTO compte(pseudo,hash_mdp,sel) SELECT $2,$3,$4 "
                "WHERE NOT EXISTS (SELECT 1 FROM compte WHERE lower(pseudo COLLATE \"C\")=$1) "
                "ON CONFLICT DO NOTHING",
                4, NULL, parametres, NULL, NULL, 0);
 
            if (PQresultStatus(resultat) == PGRES_COMMAND_OK) {
                retour = (atoi(PQcmdTuples(resultat)) > 0) ? 1 : 0;
            }
            PQclear(resultat);
        }
        if (retour == 1 && executer_sql("COMMIT", 0, NULL) != PERSISTANCE_OK) {
            retour = -1;
        }
        if (retour != 1) {
            executer_sql("ROLLBACK", 0, NULL);
        }
    }
    pthread_mutex_unlock(&g_verrou);
    return retour;
}
 
ComptesStockage persistance_stockage_comptes(void)
{
    ComptesStockage stockage = { NULL, trouver_compte, inserer_compte };
 
    return stockage;
}

int persistance_lister_cartes(int (*visiter)(void *, const CarteVue *, size_t), void *contexte)
{
    PGresult *resultat = NULL;
    int retour = PERSISTANCE_OK;

    pthread_mutex_lock(&g_verrou);
    if (connexion_prete()) {
        resultat = PQexec(g_connexion,
            "SELECT c.id_carte, c.titre, c.ville, c.pays, c.description, "
            "c.image_url, c.credit_image, c.proprietaire, c.createur, "
            "c.statut, c.nb_recommandations, (a.id_carte IS NOT NULL) "
            "FROM carte c LEFT JOIN authentification a "
            "ON a.id_carte=c.id_carte AND a.bloc_fin IS NULL ORDER BY c.id_carte");
    }
    pthread_mutex_unlock(&g_verrou);

    if (!resultat || PQresultStatus(resultat) != PGRES_TUPLES_OK) {
        if (resultat)
            fprintf(stderr, "[bdd] lecture des cartes : %s", PQresultErrorMessage(resultat));
        PQclear(resultat);
        return PERSISTANCE_ERREUR;
    }
    /* PGresult owns the rows, so sending over TCP need not hold the database lock. */
    for (int i = 0; i < PQntuples(resultat); i++) {
        const char *statut = PQgetvalue(resultat, i, 9);
        CarteVue carte = {
            .id = strtoumax(PQgetvalue(resultat, i, 0), NULL, 10),
            .createur = PQgetvalue(resultat, i, 8),
            .proprietaire = PQgetvalue(resultat, i, 7),
            .statut = strcmp(statut, "ACTIVE") == 0 ? ACTIVE :
                      strcmp(statut, "INACTIVE") == 0 ? INACTIVE : ARCHIVEE,
            .champs = {
                .titre = PQgetvalue(resultat, i, 1),
                .ville = PQgetvalue(resultat, i, 2),
                .pays = PQgetvalue(resultat, i, 3),
                .description = PQgetvalue(resultat, i, 4),
                .image_url = PQgetvalue(resultat, i, 5),
                .credit_image = PQgetvalue(resultat, i, 6)
            },
            .verifiee = PQgetvalue(resultat, i, 11)[0] == 't'
        };
        size_t valeur = strtoumax(PQgetvalue(resultat, i, 10), NULL, 10);
        if (!visiter(contexte, &carte, valeur)) {
            retour = PERSISTANCE_ERREUR;
            break;
        }
    }
    PQclear(resultat);
    return retour;
}
