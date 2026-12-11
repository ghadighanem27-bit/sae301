/**
 * @file persistance.c
 * @brief Saves blocks and accounts in PostgreSQL and loads them back 
*/
#define _POSIX_C_SOURCE 200809L
#include "persistance.h"
 
#include <inttypes.h>
#include <libpq-fe.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
 
#define MAX_CHAMPS 16   /* maximum number of '|' separated fields in a block */
#define OID_TEXTE  25   /* PostgreSQL type "text": every parameter is sent as text */
#define INTERVALLE_RECONNEXION 5
 
static PGconn *g_connexion = NULL;                         /* the single connection */
static int g_sans_base = 1;                                /* 1 = no database */
static pthread_mutex_t g_verrou = PTHREAD_MUTEX_INITIALIZER;   /* one request at a time */
static time_t g_prochain_controle;
static int g_panne_signalee;

typedef struct CompteMemorise {
    Compte compte;
    char cle[33];
    struct CompteMemorise *suivant;
} CompteMemorise;

static CompteMemorise *g_comptes;
static pthread_mutex_t g_verrou_comptes = PTHREAD_MUTEX_INITIALIZER;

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
        fprintf(stderr, "[bdd] Connexion PostgreSQL impossible : %s",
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
    g_prochain_controle = 0;
    g_panne_signalee = 0;
    while (g_comptes) {
        CompteMemorise *suivant = g_comptes->suivant;
        free(g_comptes);
        g_comptes = suivant;
    }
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

/** Detects an idle disconnect and retries on the existing server timer (RM-26). */
void persistance_entretenir(void)
{
    struct timespec maintenant;
    if (g_sans_base || clock_gettime(CLOCK_MONOTONIC, &maintenant) != 0 ||
        maintenant.tv_sec < g_prochain_controle || pthread_mutex_trylock(&g_verrou) != 0)
        return;

    g_prochain_controle = maintenant.tv_sec + INTERVALLE_RECONNEXION;
    int ok;
    if (PQstatus(g_connexion) == CONNECTION_OK) {
        /* libpq can retain CONNECTION_OK until the first I/O after a disconnect. */
        PGresult *resultat = PQexec(g_connexion, "SELECT 1");
        ok = PQresultStatus(resultat) == PGRES_TUPLES_OK;
        PQclear(resultat);
        if (!ok && PQstatus(g_connexion) == CONNECTION_BAD)
            ok = connexion_prete();
    } else {
        ok = connexion_prete();
    }

    if (!ok && !g_panne_signalee)
        fprintf(stderr, "[bdd] PostgreSQL indisponible. Nouvelle tentative toutes les %d s.\n",
                INTERVALLE_RECONNEXION);
    if (ok && g_panne_signalee)
        fprintf(stderr, "[bdd] Connexion PostgreSQL retablie.\n");
    g_panne_signalee = !ok;
    pthread_mutex_unlock(&g_verrou);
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
 
/** Reads the stored chain while the connection lock is held. */
static int charger_chaine_verrouillee(Blockchain *bc)
{
    PGresult *resultat = PQexec(g_connexion, "SELECT id_bloc,horodatage,data,prev_hash,nonce,hash "
                                          "FROM blockchain ORDER BY id_bloc");
    int nombre_blocs = PERSISTANCE_INDISPONIBLE;

    if (resultat != NULL && PQresultStatus(resultat) == PGRES_TUPLES_OK) {
        nombre_blocs = PQntuples(resultat);
        for (int ligne = 0; ligne < nombre_blocs; ligne++) {
            Bloc *bloc = calloc(1, sizeof(Bloc));   /* calloc: suivant is NULL */
 
            if (bloc == NULL) {
                bc_liberer(bc);
                nombre_blocs = PERSISTANCE_ERREUR;
                break;
            }
            /* Columns, in order: id_bloc, horodatage, data, prev_hash, nonce, hash. */
            bloc->id_bloc = strtoimax(PQgetvalue(resultat, ligne, 0), NULL, 10);
            bloc->horodatage = strtoimax(PQgetvalue(resultat, ligne, 1), NULL, 10);
            int longueur = PQgetlength(resultat, ligne, 2);
            if ((size_t)longueur >= sizeof bloc->data)
                memset(bloc->data, ' ', sizeof bloc->data);
            else
                memcpy(bloc->data, PQgetvalue(resultat, ligne, 2), (size_t)longueur + 1);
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
    } else if (resultat) {
        fprintf(stderr, "[bdd] Lecture des blocs : %s", PQresultErrorMessage(resultat));
    }
    PQclear(resultat);   /* safe even if resultat is NULL */
    return nombre_blocs;
}

/** Loads a fresh snapshot of the blocks from PostgreSQL. */
int persistance_charger_chaine(Blockchain *bc)
{
    pthread_mutex_lock(&g_verrou);
    int retour = connexion_prete() ? charger_chaine_verrouillee(bc) : PERSISTANCE_INDISPONIBLE;
    pthread_mutex_unlock(&g_verrou);
    return retour;
}

/* Parent tables precede tables that reference them. */
static const char *const TABLES_DERIVEES[] = {
    "carte", "battle", "recommandation", "vote", "legitimation", "revendication", "authentification"
};

/** Reads the active schema as a safely quoted SQL identifier. */
static int lire_schema(char schema[132])
{
    PGresult *resultat = PQexec(g_connexion, "SELECT quote_ident(current_schema())");
    int ok = PQresultStatus(resultat) == PGRES_TUPLES_OK &&
             PQntuples(resultat) == 1 && !PQgetisnull(resultat, 0, 0) &&
             PQgetlength(resultat, 0, 0) < 132;
    if (ok)
        strcpy(schema, PQgetvalue(resultat, 0, 0));
    PQclear(resultat);
    return ok;
}

/** Executes a lock or truncate statement on the complete set of derived tables. */
static int modifier_ensemble_tables(const char *debut, const char *schema, const char *fin)
{
    char sql[1200];
    size_t longueur = (size_t)snprintf(sql, sizeof sql, "%s", debut);
    for (size_t i = 0; i < sizeof TABLES_DERIVEES / sizeof *TABLES_DERIVEES; ++i) {
        int n = snprintf(sql + longueur, sizeof sql - longueur, "%s%s.%s",
                         i ? ", " : "", schema, TABLES_DERIVEES[i]);
        if (n < 0 || (size_t)n >= sizeof sql - longueur)
            return PERSISTANCE_ERREUR;
        longueur += (size_t)n;
    }
    if (strlen(fin) >= sizeof sql - longueur)
        return PERSISTANCE_ERREUR;
    strcpy(sql + longueur, fin);
    return executer_sql(sql, 0, NULL);
}

/** Replays into temporary copies using the same SQL as normal block commits. */
static int rejouer_dans_tables_temporaires(const Blockchain *bc, const char *schema)
{
    char sql[256];
    snprintf(sql, sizeof sql, "SET LOCAL search_path TO pg_temp, %s", schema);
    if (executer_sql(sql, 0, NULL) != PERSISTANCE_OK)
        return PERSISTANCE_ERREUR;

    for (size_t i = 0; i < sizeof TABLES_DERIVEES / sizeof *TABLES_DERIVEES; ++i) {
        const char *table = TABLES_DERIVEES[i];
        snprintf(sql, sizeof sql, "CREATE TEMP TABLE %s (LIKE %s.%s INCLUDING DEFAULTS) ON COMMIT DROP",
                 table, schema, table);
        if (executer_sql(sql, 0, NULL) != PERSISTANCE_OK)
            return PERSISTANCE_ERREUR;
    }
    for (const Bloc *bloc = bc->premier; bloc; bloc = bloc->suivant) {
        if (appliquer_bloc(bloc) != PERSISTANCE_OK)
            return PERSISTANCE_ERREUR;
    }
    return PERSISTANCE_OK;
}

/** Compares complete rows in both directions, including inactive history. */
static int tables_differentes(const char *schema)
{
    for (size_t i = 0; i < sizeof TABLES_DERIVEES / sizeof *TABLES_DERIVEES; ++i) {
        const char *table = TABLES_DERIVEES[i];
        char sql[550];
        snprintf(sql, sizeof sql, "SELECT EXISTS ((SELECT * FROM %s.%s EXCEPT ALL SELECT * FROM pg_temp.%s) "
                 "UNION ALL (SELECT * FROM pg_temp.%s EXCEPT ALL SELECT * FROM %s.%s))",
                 schema, table, table, table, schema, table);
        PGresult *resultat = PQexec(g_connexion, sql);
        int difference = PQresultStatus(resultat) == PGRES_TUPLES_OK && PQntuples(resultat) == 1 ?
            PQgetvalue(resultat, 0, 0)[0] == 't' : PERSISTANCE_ERREUR;
        PQclear(resultat);
        if (difference)
            return difference;
    }
    return 0;
}

/** Installs the replayed rows in foreign-key order inside the current transaction. */
static int installer_tables_rejouees(const char *schema)
{
    if (modifier_ensemble_tables("TRUNCATE ", schema, "") != PERSISTANCE_OK)
        return PERSISTANCE_ERREUR;
    for (size_t i = 0; i < sizeof TABLES_DERIVEES / sizeof *TABLES_DERIVEES; ++i) {
        const char *table = TABLES_DERIVEES[i];
        char sql[256];
        snprintf(sql, sizeof sql, "INSERT INTO %s.%s SELECT * FROM pg_temp.%s", schema, table, table);
        if (executer_sql(sql, 0, NULL) != PERSISTANCE_OK)
            return PERSISTANCE_ERREUR;
    }
    return PERSISTANCE_OK;
}

/** Checks that the locked database still contains the chain replayed by the server. */
static int verifier_chaine_stockee(const Blockchain *bc, ResultatVerif *verification)
{
    Blockchain copie = {0};
    int ok = charger_chaine_verrouillee(&copie) >= 0;
    if (ok) {
        *verification = bc_verifier(&copie);
        ok = verification->valide && bc->dernier && copie.taille == bc->taille &&
             strcmp(copie.dernier->hash, bc->dernier->hash) == 0;
        if (!ok && verification->valide)
            fprintf(stderr, "[bdd] Chaine sauvegardee differente de la memoire. Redemarrage requis.\n");
    }
    bc_liberer(&copie);
    return ok;
}

/** Compares or rebuilds projections without changing the saved blocks. */
int persistance_synchroniser_etat(const Blockchain *bc, int forcer,
                                ResultatVerif *verification, int *reconstruit)
{
    char schema[132];
    int resultat = PERSISTANCE_ERREUR;
    *reconstruit = 0;
    *verification = (ResultatVerif){.id_invalide = -1};

    pthread_mutex_lock(&g_verrou);
    if (connexion_prete() && executer_sql("BEGIN", 0, NULL) == PERSISTANCE_OK) {
        if (executer_sql("LOCK TABLE blockchain IN SHARE MODE", 0, NULL) == PERSISTANCE_OK &&
            verifier_chaine_stockee(bc, verification) && lire_schema(schema) &&
            modifier_ensemble_tables("LOCK TABLE ", schema, " IN SHARE ROW EXCLUSIVE MODE") == PERSISTANCE_OK &&
            rejouer_dans_tables_temporaires(bc, schema) == PERSISTANCE_OK) {
            int difference = forcer ? 1 : tables_differentes(schema);
            if (difference >= 0 && (!difference || installer_tables_rejouees(schema) == PERSISTANCE_OK) &&
                executer_sql("COMMIT", 0, NULL) == PERSISTANCE_OK) {
                *reconstruit = difference;
                resultat = PERSISTANCE_OK;
            }
        }
        if (resultat != PERSISTANCE_OK)
            executer_sql("ROLLBACK", 0, NULL);
    }
    pthread_mutex_unlock(&g_verrou);
    return resultat;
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
 
/** Looks up a canonical account key with the account lock held. */
static CompteMemorise *chercher_compte(const char *cle)
{
    for (CompteMemorise *p = g_comptes; p; p = p->suivant) {
        if (strcmp(p->cle, cle) == 0)
            return p;
    }
    return NULL;
}

/** Publishes a fully initialized account under the account lock, in key order. */
static void memoriser_compte(CompteMemorise *compte)
{
    CompteMemorise **position = &g_comptes;
    while (*position && strcmp((*position)->cle, compte->cle) < 0)
        position = &(*position)->suivant;
    compte->suivant = *position;
    *position = compte;
}

/** Loads and validates one persisted account record before publishing it. */
static int charger_compte(PGresult *resultat, int ligne)
{
    CompteMemorise *entree = calloc(1, sizeof *entree);
    if (!entree)
        return 0;
    const char *pseudo = PQgetvalue(resultat, ligne, 0);
    int ok = comptes_pseudo_valide(pseudo) &&
             PQgetlength(resultat, ligne, 1) == 2 * sizeof entree->compte.sel &&
             PQgetlength(resultat, ligne, 2) == 2 * sizeof entree->compte.hash &&
             depuis_hex(PQgetvalue(resultat, ligne, 1), entree->compte.sel,
                        sizeof entree->compte.sel) == PERSISTANCE_OK &&
             depuis_hex(PQgetvalue(resultat, ligne, 2), entree->compte.hash,
                        sizeof entree->compte.hash) == PERSISTANCE_OK;
    if (ok) {
        strcpy(entree->compte.pseudo, pseudo);
        comptes_cle_pseudo(pseudo, entree->cle);
        ok = !chercher_compte(entree->cle);
    }
    if (ok)
        memoriser_compte(entree);
    else
        free(entree);
    return ok;
}

/** Loads the account registry once, before the server starts accepting connections. */
int persistance_charger_comptes(void)
{
    if (g_sans_base)
        return PERSISTANCE_OK;
    PGresult *resultat = PQexec(g_connexion, "SELECT pseudo, sel, hash_mdp FROM compte");
    int retour = PERSISTANCE_INDISPONIBLE;
    if (PQresultStatus(resultat) == PGRES_TUPLES_OK) {
        retour = PERSISTANCE_OK;
        for (int i = 0; i < PQntuples(resultat); ++i) {
            if (!charger_compte(resultat, i)) {
                retour = PERSISTANCE_ERREUR;
                break;
            }
        }
    }
    PQclear(resultat);
    return retour;
}

/** Reads credentials from RAM even when a write or reconnect is pending. */
static int trouver_compte(void *contexte, const char *cle, Compte *trouve)
{
    (void)contexte;
    pthread_mutex_lock(&g_verrou_comptes);
    CompteMemorise *entree = chercher_compte(cle);
    if (entree)
        *trouve = entree->compte;
    pthread_mutex_unlock(&g_verrou_comptes);
    return entree != NULL;
}

/** Stores a durable account atomically, returning 0 for an existing key. */
static int sauvegarder_compte(const char *cle, const Compte *compte)
{
    char sel_hex[2 * sizeof compte->sel + 1], hash_hex[2 * sizeof compte->hash + 1];
    const char *parametres[] = { cle, compte->pseudo, hash_hex, sel_hex };
    int retour = -1;
 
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

/** Registers an account and publishes it only after the selected storage accepts it. */
static int inserer_compte(void *contexte, const char *cle, const Compte *compte)
{
    (void)contexte;
    CompteMemorise *entree = malloc(sizeof *entree);
    if (!entree)
        return -1;
    entree->compte = *compte;
    strcpy(entree->cle, cle);

    int resultat = g_sans_base ? 1 : sauvegarder_compte(cle, compte);
    pthread_mutex_lock(&g_verrou_comptes);
    if (resultat == 1 && g_sans_base && chercher_compte(cle))
        resultat = 0;
    if (resultat == 1)
        memoriser_compte(entree);
    pthread_mutex_unlock(&g_verrou_comptes);
    if (resultat != 1)
        free(entree);
    return resultat;
}

ComptesStockage persistance_stockage_comptes(void)
{
    ComptesStockage stockage = { NULL, trouver_compte, inserer_compte };
 
    return stockage;
}

/** Copies registered usernames before invoking callbacks that may do network I/O. */
int persistance_lister_comptes(int (*visiter)(void *, const char *), void *contexte)
{
    size_t nombre = 0;
    pthread_mutex_lock(&g_verrou_comptes);
    for (const CompteMemorise *p = g_comptes; p; p = p->suivant)
        ++nombre;
    char (*pseudos)[sizeof ((Compte){0}).pseudo] = nombre ? calloc(nombre, sizeof *pseudos) : NULL;
    if (pseudos) {
        size_t i = 0;
        for (const CompteMemorise *p = g_comptes; p; p = p->suivant)
            strcpy(pseudos[i++], p->compte.pseudo);
    }
    pthread_mutex_unlock(&g_verrou_comptes);
    int ok = !nombre || pseudos;
    for (size_t i = 0; ok && i < nombre; ++i)
        ok = visiter(contexte, pseudos[i]);
    free(pseudos);
    return ok;
}
