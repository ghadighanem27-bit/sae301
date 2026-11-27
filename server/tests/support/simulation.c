#include "simulation.h"

static const char *const utilisateurs[] = {"deconnecte", "alice", "bruno", "chloe", "david"};
static unsigned tirages;

/* Read the canonical identity selected by the simulated session; no sockets. */
int comptes_session(Comptes *sessions, Connexion id, char pseudo[33])
{
    Simulation *s = (Simulation *)sessions;
    if (!s || !id || id > s->nombre_comptes) return 0;
    comptes_cle_pseudo(s->comptes[id - 1].pseudo, pseudo);
    return 1;
}

/* Find an account by its canonical key in the fixture store. */
int trouver_compte(void *ctx, const char *cle, Compte *sortie)
{
    Simulation *s = ctx;
    size_t i;
    char canonique[33];
    for (i = 0; i < s->nombre_comptes; ++i) {
        comptes_cle_pseudo(s->comptes[i].pseudo, canonique);
        if (!strcmp(cle, canonique)) { *sortie = s->comptes[i]; return 1; }
    }
    return 0;
}

/* Insert a unique account into the bounded in-memory fixture store. */
static int inserer_compte(void *ctx, const char *cle, const Compte *compte)
{
    Simulation *s = ctx;
    Compte deja;
    if (trouver_compte(s, cle, &deja)) return 0;
    if (s->nombre_comptes == 64) return -1;
    s->comptes[s->nombre_comptes++] = *compte;
    return 1;
}

/* Register through the real account controller with in-memory persistence. */
ComptesResultat inscrire(Simulation *s, const char *pseudo, const char *mdp)
{
    ComptesStockage stockage = {s, trouver_compte, inserer_compte};
    return comptes_inscrire(stockage, pseudo, mdp);
}

/* Find the simulated session token for an existing account. */
Connexion connexion(Simulation *s, const char *pseudo)
{
    char cle[33], autre[33];
    size_t i;
    if (!comptes_pseudo_valide(pseudo)) return 0;
    comptes_cle_pseudo(pseudo, cle);
    for (i = 0; i < s->nombre_comptes; ++i) {
        comptes_cle_pseudo(s->comptes[i].pseudo, autre);
        if (!strcmp(cle, autre)) return i + 1;
    }
    return 0;
}

/* Provide demonstration randomness; production uses OpenSSL instead. */
int RAND_bytes(unsigned char *buf, int n)
{
    int i;
    ++tirages;
    for (i = 0; i < n; ++i) buf[i] = (unsigned char)(rand() & 255);
    return 1;
}

static int64_t horloge(void *ctx) { return ((Simulation *)ctx)->heure; }

/* Hash previous hash plus text for this simulation journal, without production mining. */
static void hacher_entree(const char *precedent, const char *texte, char hash[65])
{
    SHA256_CTX sha;
    unsigned char octets[32];
    size_t i;
    sha256_init(&sha);
    sha256_update(&sha, (const unsigned char *)precedent, strlen(precedent));
    sha256_update(&sha, (const unsigned char *)texte, strlen(texte));
    sha256_final(&sha, octets);
    for (i = 0; i < 32; ++i) snprintf(hash + 2 * i, 3, "%02x", octets[i]);
}

/* Assign a hash to the most recently appended journal entry. */
static void hacher_derniere(Simulation *s)
{
    Entree *e = &s->journal[s->nombre - 1];
    hacher_entree(s->nombre > 1 ? s->journal[s->nombre - 2].hash : "",
        e->texte, e->hash);
}

/* Append a card or battle action unless simulated storage is unavailable. */
static int enregistrer_battle(void *ctx, const char *texte, size_t n)
{
    Simulation *s = ctx;
    Entree *e;
    if (s->echec_stockage || s->nombre == MAX_BLOCS || n >= sizeof s->journal[0].texte) return 0;
    e = &s->journal[s->nombre++];
    e->type = !strncmp(texte, "CREATE_CARTE|", 13) ? JOURNAL_CREATION : JOURNAL_BATTLE;
    if (!strncmp(texte, "DESACTIVER_CARTE|", 17) || !strncmp(texte, "REACTIVER_CARTE|", 16))
        e->type = JOURNAL_STATUT;
    memcpy(e->texte, texte, n + 1);
    hacher_derniere(s);
    if (!s->silencieux) printf("[Bloc] %s\n", texte);
    return 1;
}

/* Append a legitimacy action and return its simulation journal hash. */
static int enregistrer_legitimation(void *ctx, const char *texte, size_t n, char hash[65])
{
    Simulation *s = ctx;
    if (!enregistrer_battle(s, texte, n)) return 0;
    s->journal[s->nombre - 1].type = JOURNAL_LEGITIMATION;
    memcpy(hash, s->journal[s->nombre - 1].hash, 65);
    return 1;
}

/* Record a recommendation, or suppress writes during chronological replay. */
static int enregistrer_recommandation(void *ctx, const RecommandationAction *a)
{
    Simulation *s = ctx;
    Entree *e;
    if (s->rejeu) return 1;
    if (s->echec_stockage || s->nombre == MAX_BLOCS) return 0;
    e = &s->journal[s->nombre++];
    e->type = JOURNAL_RECOMMANDATION; e->action = *a;
    snprintf(e->texte, sizeof e->texte, "%s|%s|%" PRIu64,
        a->type == RECOMMANDER ? "RECOMMANDER" : "REPUDIER", a->auteur, a->carte_id);
    hacher_derniere(s);
    if (!s->silencieux) printf("[Bloc] %s\n", e->texte);
    return 1;
}

/* Display a battle notification unless automated scenarios mute output. */
static void informer(void *ctx, const char *pseudo, uint64_t id)
{
    Simulation *s = ctx;
    if (s->silencieux) return;
    printf("[Notification pour %s%s] Battle %" PRIu64 " lancee.\n", pseudo,
        connexion(s, pseudo) != s->utilisateur ? " a consulter a sa connexion" : "", id);
}

/* Accept fixture card creation without writing a journal entry. */
static int enregistrer_carte(void *ctx, const char *texte, size_t n)
{ (void)ctx; return texte && n; }

/* Find a borrowed card by its server-assigned identifier. */
Carte *carte(Simulation *s, uint64_t id)
{ return id >= 1 && id <= s->nombre_cartes ? s->cartes[id - 1] : NULL; }

/* Destroy controllers before their borrowed cards; keep accounts and journal for replay. */
void liberer(Simulation *s)
{
    size_t i;
    battles_detruire(s->battles); s->battles = NULL;
    inactivations_detruire(s->inactivations); s->inactivations = NULL;
    legitimations_detruire(s->legitimations); s->legitimations = NULL;
    recommandations_detruire(s->recommandations); s->recommandations = NULL;
    for (i = 0; i < s->nombre_cartes; ++i) { carte_detruire(s->cartes[i]); s->cartes[i] = NULL; }
    s->nombre_cartes = 0;
}

/* Create controllers and the six fixed cards on the shared fixture lock. */
int initialiser(Simulation *s)
{
    static const char *const villes[] = {"Nice", "Paris", "Lyon", "Rome", "Nice", "Nice"};
    static const char *const auteurs[] = {"alice", "bruno", "alice", "bruno", "bruno", "bruno"};
    CarteChamps champs = {"", "", "France", "Carte de demonstration", "", ""};
    BattlesServices services = {s, horloge, enregistrer_battle, informer};
    size_t i;
    if (!s->nombre_comptes) for (i = 1; i <= 4; ++i)
        if (inscrire(s, utilisateurs[i], "motdepasse") != COMPTES_OK) return 0;
    s->compteur.prochain_id = 1;
    s->recommandations = recommandations_creer((Comptes *)s, s->verrou,
        enregistrer_recommandation, s);
    if (!s->recommandations) return 0;
    s->battles = battles_creer((Comptes *)s, s->verrou, s->recommandations, services);
    if (!s->battles) return 0;
    s->legitimations = legitimations_creer((Comptes *)s, s->verrou, enregistrer_legitimation, s);
    if (!s->legitimations) return 0;
    s->inactivations = inactivations_creer((Comptes *)s, s->verrou,
        s->legitimations, enregistrer_battle, s);
    if (!s->inactivations) return 0;
    for (i = 0; i < NB_CARTES; ++i) {
        champs.titre = villes[i]; champs.ville = villes[i];
        champs.pays = i == 3 ? "Italie" : i == 5 ? "  FRANCE  " : "France";
        if (cartes_creer(&s->compteur, auteurs[i], &champs, enregistrer_carte, NULL,
                &s->cartes[i]) != CARTES_OK) return 0;
        ++s->nombre_cartes;
    }
    carte_appliquer_statut(s->cartes[4], INACTIVE);
    return 1;
}

/* Create a card using the selected identity and the real validation controller. */
CartesResultat creer(Simulation *s, const char *commande)
{
    Carte *nouvelle = NULL;
    char auteur[33];
    CartesResultat r;
    if (!comptes_session((Comptes *)s, s->utilisateur, auteur)) return CARTES_NON_AUTHENTIFIE;
    if (s->nombre_cartes == NB_CARTES + MAX_BLOCS) return CARTES_MEMOIRE;
    CRYPTO_THREAD_write_lock(s->verrou);
    r = cartes_traiter_creation(&s->compteur, auteur, commande, strlen(commande),
        enregistrer_battle, s, &nouvelle);
    if (r == CARTES_OK) s->cartes[s->nombre_cartes++] = nouvelle;
    CRYPTO_THREAD_unlock(s->verrou);
    return r;
}

/* Restore one card creation without appending it to the journal again. */
static int rejouer_creation(Simulation *s, const char *texte)
{
    char copie[CARTES_ACTION_MAX + 1], *c[9], *p;
    size_t n = 1;
    uint64_t id;
    CarteChamps champs;
    Carte *nouvelle;
    strcpy(copie, texte); c[0] = copie;
    for (p = copie; *p; ++p) if (*p == '|') {
        if (n == 9) return 0;
        *p = 0; c[n++] = p + 1;
    }
    if (n != 9 || strcmp(c[0], "CREATE_CARTE") || !nombre(c[2], &id) || id != s->compteur.prochain_id ||
        s->nombre_cartes == NB_CARTES + MAX_BLOCS) return 0;
    champs.titre = c[3]; champs.ville = c[4]; champs.pays = c[5];
    champs.description = c[6]; champs.image_url = c[7]; champs.credit_image = c[8];
    if (cartes_creer(&s->compteur, c[1], &champs, enregistrer_carte, NULL, &nouvelle) != CARTES_OK) return 0;
    s->cartes[s->nombre_cartes++] = nouvelle;
    return 1;
}

/* Fingerprint all card descriptions and current states for before/after comparisons. */
void etat_cartes(Simulation *s, char texte[65])
{
    size_t i, j;
    SHA256_CTX sha;
    unsigned char hash[32];
    char nombres[160];
    sha256_init(&sha);
    CRYPTO_THREAD_read_lock(s->verrou);
    snprintf(nombres, sizeof nombres, "%zu|%" PRIu64, s->nombre_cartes, s->compteur.prochain_id);
    sha256_update(&sha, (const unsigned char *)nombres, strlen(nombres) + 1);
    for (i = 0; i < s->nombre_cartes; ++i) {
        CarteVue v = carte_lire(s->cartes[i]);
        const char *champs[] = {v.champs.titre, v.champs.ville, v.champs.pays,
            v.champs.description, v.champs.image_url, v.champs.credit_image, v.createur, v.proprietaire};
        size_t valeur = 0;
        valeurs_calculer_carte(s->recommandations, s->cartes[i], &valeur);
        snprintf(nombres, sizeof nombres, "%" PRIu64 "|%d|%zu|%d|%d", v.id,
            (int)v.statut, valeur, v.verifiee, carte_en_battle(s->cartes[i]));
        sha256_update(&sha, (const unsigned char *)nombres, strlen(nombres) + 1);
        for (j = 0; j < sizeof champs / sizeof *champs; ++j)
            sha256_update(&sha, (const unsigned char *)champs[j], strlen(champs[j]) + 1);
    }
    CRYPTO_THREAD_unlock(s->verrou);
    sha256_final(&sha, hash);
    for (i = 0; i < 32; ++i) snprintf(texte + 2 * i, 3, "%02x", hash[i]);
}

/* Check the journal, rebuild projections in order, then process expired battles. */
int redemarrer(Simulation *s)
{
    size_t i, nombre_entrees = s->nombre;
    /* Reject an altered simulation journal before destroying the state. */
    for (i = 0; i < nombre_entrees; ++i) {
        char hash[65];
        hacher_entree(i ? s->journal[i - 1].hash : "", s->journal[i].texte, hash);
        if (strcmp(hash, s->journal[i].hash)) return 0;
    }
    liberer(s);
    if (!initialiser(s)) return 0;
    s->rejeu = 1;
    for (i = 0; i < nombre_entrees; ++i) {
        Entree *e = &s->journal[i];
        if (e->type == JOURNAL_CREATION) {
            if (!rejouer_creation(s, e->texte)) return 0;
        } else if (e->type == JOURNAL_STATUT) {
            const char *dernier = strrchr(e->texte, '|');
            uint64_t id;
            if (!dernier || !nombre(dernier + 1, &id) ||
                inactivations_rejouer(s->inactivations, e->texte, carte(s, id)) != INACTIVATIONS_OK)
                return 0;
        } else if (e->type == JOURNAL_LEGITIMATION) {
            const char *dernier = strrchr(e->texte, '|');
            uint64_t id;
            if (!dernier || !nombre(dernier + 1, &id) ||
                legitimations_rejouer(s->legitimations, e->texte, e->hash, carte(s, id)) != LEGITIMATIONS_OK)
                return 0;
        } else if (e->type == JOURNAL_RECOMMANDATION) {
            RecommandationAction *a = &e->action;
            RecommandationsResultat r = a->type == RECOMMANDER ?
                recommandations_recommander(s->recommandations, connexion(s, a->auteur), carte(s, a->carte_id)) :
                recommandations_repudier(s->recommandations, connexion(s, a->auteur), carte(s, a->carte_id));
            if (r != RECOMMANDATIONS_OK) return 0;
        } else {
            uint64_t battle_id, a, b;
            Carte *ca = NULL, *cb = NULL;
            if (!strncmp(e->texte, "LANCER_BATTLE|", 14)) {
                char auteur[33];
                if (sscanf(e->texte, "LANCER_BATTLE|%32[^|]|%" SCNu64 "|%" SCNu64 "|%" SCNu64,
                        auteur, &battle_id, &a, &b) != 4) return 0;
                ca = carte(s, a); cb = carte(s, b);
            }
            if (battles_rejouer(s->battles, e->texte, ca, cb) != BATTLES_OK) return 0;
        }
    }
    s->rejeu = 0;
    if (!s->silencieux) puts("Etat detruit puis reconstruit depuis le journal et les cartes de depart.");
    {
        BattlesResultat r = battles_expirer(s->battles);
        return r == BATTLES_OK;
    }
}

/* Reset state and seed the same three recommendations for each scenario group. */
int preparer_scenario(Simulation *s)
{
    liberer(s);
    s->heure = 1000; s->nombre = 0; s->utilisateur = 0; s->rejeu = 0;
    s->nombre_comptes = 0; s->echec_stockage = 0;
    return initialiser(s) &&
        recommandations_recommander(s->recommandations, 3, carte(s, 1)) == RECOMMANDATIONS_OK &&
        recommandations_recommander(s->recommandations, 3, carte(s, 2)) == RECOMMANDATIONS_OK &&
        recommandations_recommander(s->recommandations, 4, carte(s, 2)) == RECOMMANDATIONS_OK;
}

/* Count recorded actions whose text starts with the requested prefix. */
size_t nombre_blocs(Simulation *s, const char *prefixe)
{
    size_t i, n = 0;
    for (i = 0; i < s->nombre; ++i)
        if (!strncmp(s->journal[i].texte, prefixe, strlen(prefixe))) ++n;
    return n;
}

/* Build a repeated UTF-8 string for field-length boundary checks. */
void repeter(char *sortie, const char *caractere, size_t nombre_caracteres)
{
    size_t i, n = strlen(caractere);
    for (i = 0; i < nombre_caracteres; ++i) memcpy(sortie + i * n, caractere, n);
    sortie[nombre_caracteres * n] = 0;
}

/* Compute an owner total using all fixture cards under the shared lock. */
size_t valeur_utilisateur(Simulation *s, const char *pseudo)
{
    const Carte *cartes[NB_CARTES + MAX_BLOCS];
    size_t i, valeur = 0;
    for (i = 0; i < s->nombre_cartes; ++i) cartes[i] = s->cartes[i];
    CRYPTO_THREAD_read_lock(s->verrou);
    valeurs_calculer_utilisateur(s->recommandations, cartes, s->nombre_cartes, pseudo, &valeur);
    CRYPTO_THREAD_unlock(s->verrou);
    return valeur;
}

/* Parse an unsigned decimal integer and reject invalid text or overflow. */
int nombre(const char *texte, uint64_t *v)
{
    uint64_t n = 0;
    if (!*texte) return 0;
    for (; *texte; ++texte) {
        unsigned chiffre = (unsigned char)*texte - '0';
        if (chiffre > 9 || n > (UINT64_MAX - chiffre) / 10) return 0;
        n = n * 10 + chiffre;
    }
    *v = n; return 1;
}

/* Return the random draw count without exposing mutable state. */
unsigned simulation_tirages(void)
{ return tirages; }
