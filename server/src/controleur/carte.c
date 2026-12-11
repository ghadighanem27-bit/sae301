#include "controleur/carte.h"
#include "controleur/compte.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Carte {
    uint64_t id;
    CarteStatut statut;
    int en_battle, verifiee;
    char auteur[33];
    char proprietaire[33];
    char titre[241], ville[241], pays[241], description[1601];
    char image_url[801], credit_image[401];
};

/**
 * Decodes one UTF-8 scalar and advances the cursor only on success. Reject invalid, truncated
 * and overlong sequences
 *
 * @param position input cursor advanced on success
 * @param point output Unicode scalar
 * @return 1 on success, 0 for invalid UTF-8
 */
static int decoder(const unsigned char **position, uint32_t *point)
{
    const unsigned char *p = *position;
    uint32_t c = *p++, minimum;
    unsigned suite;
    if (c < 0x80) {
        *point = c;
        *position = p;
        return 1;
    }
    if (c >= 0xc2 && c <= 0xdf) {
        suite = 1;
        minimum = 0x80;
        c &= 0x1f;
    } else if (c >= 0xe0 && c <= 0xef) {
        suite = 2;
        minimum = 0x800;
        c &= 0x0f;
    } else if (c >= 0xf0 && c <= 0xf4) {
        suite = 3;
        minimum = 0x10000;
        c &= 7;
    } else
        return 0;
    while (suite--) {
        if (*p < 0x80 || *p > 0xbf)
            return 0;
        c = (c << 6) | (*p++ & 0x3f);
    }
    if (c < minimum || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff))
        return 0;
    *point = c;
    *position = p;
    return 1;
}

/**
 * Recognizes the Unicode spaces used when checking whether a required field contains text
 *
 * @param c Unicode scalar to check
 * @return 1 for a recognized whitespace character, 0 otherwise
 */
static int espace(uint32_t c)
{
    return c == 0x20 || c == 0xa0 || c == 0x1680 || (c >= 0x2000 && c <= 0x200a) || c == 0x2028 ||
           c == 0x2029 || c == 0x202f || c == 0x205f || c == 0x3000;
}

/**
 * Checks UTF-8, character count and required content. Reject protocol separators and control
 * characters
 *
 * @param texte NUL-terminated field
 * @param maximum maximum number of Unicode scalars
 * @param obligatoire nonzero if the field requires visible text
 * @return 1 if the field is valid, 0 otherwise
 */
static int champ_valide(const char *texte, size_t maximum, int obligatoire)
{
    size_t compte = 0;
    int contenu = 0;
    const unsigned char *p = (const unsigned char *)texte;
    if (!p)
        return 0;
    while (*p) {
        uint32_t c;
        if (!decoder(&p, &c) || c == '|' || c < 0x20 || (c >= 0x7f && c <= 0x9f) || c == 0x2028 ||
            c == 0x2029)
            return 0;
        if (++compte > maximum)
            return 0;
        if (!espace(c))
            contenu = 1;
    }
    return !obligatoire || contenu;
}

/**
 * Checks whether a byte is an ASCII hexadecimal digit
 *
 * @param c byte to check
 * @return 1 for an ASCII hexadecimal digit, 0 otherwise
 */
static int hexadecimal(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

/**
 * Validates the bounded IPv4 address as four decimal octets in the range 0..255
 *
 * @param p start of the address
 * @param fin pointer just past the address
 * @return 1 for a valid IPv4 address, 0 otherwise
 */
static int ipv4(const unsigned char *p, const unsigned char *fin)
{
    unsigned groupes = 0;
    while (p < fin) {
        unsigned valeur = 0, chiffres = 0;
        while (p < fin && *p >= '0' && *p <= '9') {
            valeur = valeur * 10 + (*p++ - '0');
            if (++chiffres > 3 || valeur > 255)
                return 0;
        }
        if (!chiffres || ++groupes > 4)
            return 0;
        if (p == fin)
            break;
        if (*p++ != '.' || p == fin)
            return 0;
    }
    return groupes == 4;
}

/**
 * Validates the bounded IPv6 address, including compression and an optional IPv4 suffix
 *
 * @param p start of the address
 * @param fin pointer just past the address
 * @return 1 for a valid IPv6 address, 0 otherwise
 */
static int ipv6(const unsigned char *p, const unsigned char *fin)
{
    unsigned groupes = 0;
    int compression = 0;
    if (p == fin)
        return 0;
    if (*p == ':') {
        if (fin - p < 2 || p[1] != ':')
            return 0;
        p += 2;
        compression = 1;
    }
    while (p < fin) {
        const unsigned char *debut = p;
        unsigned chiffres = 0;
        while (p < fin && hexadecimal(*p)) {
            ++p;
            ++chiffres;
        }
        if (p < fin && *p == '.') {
            if (!ipv4(debut, fin))
                return 0;
            groupes += 2;
            p = fin;
            break;
        }
        if (p == debut || chiffres > 4 || ++groupes > 8)
            return 0;
        if (p == fin)
            break;
        if (*p++ != ':' || p == fin)
            return 0;
        if (*p == ':') {
            if (compression)
                return 0;
            compression = 1;
            ++p;
        }
    }
    return compression ? groupes < 8 : groupes == 8;
}

/**
 * Matches a URL scheme while ignoring ASCII letter case
 *
 * @param url URL to check
 * @param schema expected scheme prefix including its delimiter
 * @return 1 if the prefix matches, 0 otherwise
 */
static int prefixe_schema(const char *url, const char *schema)
{
    while (*schema) {
        unsigned char c = (unsigned char)*url++;
        if (c >= 'A' && c <= 'Z')
            c = (unsigned char)(c + 'a' - 'A');
        if (c != (unsigned char)*schema++)
            return 0;
    }
    return 1;
}

/**
 * Validates HTTP(S) URL syntax, including host, port and percent escapes. It preserves the
 * original Unicode input and checks syntax locally
 *
 * @param url NUL-terminated URL to check
 * @return 1 for a valid HTTP or HTTPS URL, 0 otherwise
 */
static int url_valide(const char *url)
{
    const unsigned char *p, *host, *fin, *utilisateur = NULL;
    if (prefixe_schema(url, "http://"))
        p = (const unsigned char *)url + 7;
    else if (prefixe_schema(url, "https://"))
        p = (const unsigned char *)url + 8;
    else
        return 0;
    host = p;
    while (*p && *p != '/' && *p != '?' && *p != '#')
        ++p;
    fin = p;
    if (host == fin)
        return 0;

    for (p = host; p < fin; ++p) {
        if (*p == '@') {
            if (utilisateur)
                return 0;
            utilisateur = p;
        }
    }
    if (utilisateur) {
        if (memchr(host, '[', (size_t)(utilisateur - host)) ||
            memchr(host, ']', (size_t)(utilisateur - host)))
            return 0;
        host = utilisateur + 1;
        if (host == fin)
            return 0;
    }
    p = host;
    if (*p == '[') {
        const unsigned char *fermeture = memchr(p, ']', (size_t)(fin - p));
        if (!fermeture || !ipv6(p + 1, fermeture))
            return 0;
        p = fermeture + 1;
        if (p < fin && *p != ':')
            return 0;
    } else {
        unsigned longueur = 0;
        while (p < fin && *p != ':') {
            uint32_t c;
            if (!decoder(&p, &c))
                return 0;
            if (c == '.') {
                if (!longueur || p[-2] == '-')
                    return 0;
                longueur = 0;
            } else {
                if (c < 0x80 && !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                                  (c >= '0' && c <= '9') || c == '-'))
                    return 0;
                if (!longueur && c == '-')
                    return 0;
                ++longueur;
            }
        }
        if (p == host || p[-1] == '-')
            return 0;
    }
    if (p < fin) {
        unsigned port = 0;
        ++p;
        if (p == fin)
            return 0;
        while (p < fin) {
            if (*p < '0' || *p > '9')
                return 0;
            port = port * 10 + (*p++ - '0');
            if (port > 65535)
                return 0;
        }
    }

    p = (const unsigned char *)url;
    while (*p) {
        uint32_t c;
        if (!decoder(&p, &c) || espace(c) || c < 0x20 || (c >= 0x7f && c <= 0x9f) || c == '\\' ||
            c == '"' || c == '<' || c == '>' || c == '{' || c == '}' || c == '^' || c == '`')
            return 0;
        if (c == '%') {
            unsigned i;
            for (i = 0; i < 2; ++i) {
                if (!hexadecimal(*p))
                    return 0;
                ++p;
            }
        }
    }
    return 1;
}

/**
 * Validates the descriptive fields under RM-01, including the image URL and credit dependency
 *
 * @param c descriptive fields to validate
 * @return CARTES_OK if the fields are valid, CARTES_INVALIDES otherwise
 */
CartesResultat cartes_valider(const CarteChamps *c)
{
    if (!c || !champ_valide(c->titre, 60, 1) || !champ_valide(c->ville, 60, 1) ||
        !champ_valide(c->pays, 60, 1) || !champ_valide(c->description, 400, 1) ||
        !champ_valide(c->image_url, 200, 0) || !champ_valide(c->credit_image, 100, 0))
        return CARTES_INVALIDES;
    if (*c->image_url) {
        if (!url_valide(c->image_url) || !champ_valide(c->credit_image, 100, 1))
            return CARTES_INVALIDES;
    } else if (*c->credit_image)
        return CARTES_INVALIDES;
    return CARTES_OK;
}

/**
 * Builds the CREATE_CARTE block payload after validation. Enforce the UTF-8 byte limit without
 * truncating the action
 *
 * @param c descriptive fields to encode
 * @param auteur authenticated author's username
 * @param id card ID
 * @param action output buffer for the NUL-terminated action
 * @param octets output byte length excluding the terminator
 * @return CARTES_OK on success, CARTES_INVALIDES on invalid input or an oversized action
 */
CartesResultat cartes_serialiser(const CarteChamps *c, const char *auteur, uint64_t id,
                                 char action[CARTES_ACTION_MAX + 1], size_t *octets)
{
    int taille;
    if (octets)
        *octets = 0;
    if (action)
        action[0] = '\0';
    if (!action || !octets || !id || !comptes_pseudo_valide(auteur) || cartes_valider(c))
        return CARTES_INVALIDES;
    taille = snprintf(NULL, 0, "CREATE_CARTE|%s|%" PRIu64 "|%s|%s|%s|%s|%s|%s", auteur, id,
                      c->titre, c->ville, c->pays, c->description, c->image_url, c->credit_image);
    if (taille < 0 || taille > CARTES_ACTION_MAX)
        return CARTES_INVALIDES;
    snprintf(action, CARTES_ACTION_MAX + 1, "CREATE_CARTE|%s|%" PRIu64 "|%s|%s|%s|%s|%s|%s", auteur,
             id, c->titre, c->ville, c->pays, c->description, c->image_url, c->credit_image);
    *octets = (size_t)taille;
    return CARTES_OK;
}

/**
 * Builds the same initial card projection for creation and replay
 *
 * @param id assigned card ID
 * @param auteur creator's username
 * @param c validated descriptive fields
 * @return allocated card, or NULL on allocation failure
 */
static Carte *nouvelle_carte(uint64_t id, const char *auteur, const CarteChamps *c)
{
    Carte *carte = malloc(sizeof *carte);
    if (!carte)
        return NULL;
    carte->id = id;
    carte->statut = ACTIVE;
    carte->en_battle = 0;
    carte->verifiee = 0;
    strcpy(carte->auteur, auteur);
    strcpy(carte->proprietaire, auteur);
    strcpy(carte->titre, c->titre);
    strcpy(carte->ville, c->ville);
    strcpy(carte->pays, c->pays);
    strcpy(carte->description, c->description);
    strcpy(carte->image_url, c->image_url);
    strcpy(carte->credit_image, c->credit_image);
    return carte;
}

/**
 * Persists a creation before publishing its card or consuming its identifier
 *
 * @param compteur card ID counter and optional locks
 * @param auteur authenticated author's username
 * @param c descriptive fields for the new card
 * @param enregistrer durable persistence callback
 * @param contexte context passed to the callback
 * @param sortie output pointer for the new card
 * @return CARTES_OK on success, or a card creation error
 */
CartesResultat cartes_creer(CartesCompteur *compteur, const char *auteur, const CarteChamps *c,
                            CartesEnregistrer enregistrer, void *contexte, Carte **sortie)
{
    char action[CARTES_ACTION_MAX + 1];
    size_t octets;
    Carte *carte = NULL;
    CartesResultat resultat;
    int verrouille;
    if (!sortie)
        return CARTES_INVALIDES;
    *sortie = NULL;
    if (!auteur || !*auteur)
        return CARTES_NON_AUTHENTIFIE;
    if (!compteur ||
        ((compteur->verrou_chaine != NULL) != (compteur->verrou_etat != NULL)) ||
        (compteur->verrou_chaine && (const void *)compteur->verrou_chaine == compteur->verrou_etat))
        return CARTES_INVALIDES;
    verrouille = compteur->verrou_chaine != NULL;
    if (verrouille)
        verrou_chaine_prendre(compteur->verrou_chaine);
    resultat = cartes_serialiser(c, auteur, compteur->prochain_id ? compteur->prochain_id : 1,
                                 action, &octets);
    if (resultat)
        goto fin;
    if (!compteur->prochain_id) {
        resultat = CARTES_IDENTIFIANTS_EPUISES;
        goto fin;
    }
    if (!enregistrer) {
        resultat = CARTES_ENREGISTREMENT_ECHOUE;
        goto fin;
    }
    carte = nouvelle_carte(compteur->prochain_id, auteur, c);
    if (!carte) {
        resultat = CARTES_MEMOIRE;
        goto fin;
    }
    if (!enregistrer(contexte, action, octets)) {
        free(carte);
        resultat = CARTES_ENREGISTREMENT_ECHOUE;
        goto fin;
    }
    if (verrouille)
        verrou_etat_ecrire(compteur->verrou_etat);
    ++compteur->prochain_id;
    *sortie = carte;
    if (verrouille)
        verrou_etat_relacher(compteur->verrou_etat);
    resultat = CARTES_OK;
fin:
    if (verrouille)
        verrou_chaine_relacher(compteur->verrou_chaine);
    return resultat;
}

/**
 * Splits a mutable copy, preserving empty fields
 *
 * @param p mutable input split in place
 * @param champs output pointers into the input buffer
 * @param nombre exact number of expected fields
 * @return 1 if the field count matches, 0 otherwise
 */
static int separer_champs(char *p, char **champs, size_t nombre)
{
    size_t i;
    for (i = 0; i < nombre; ++i) {
        char *separateur = strchr(p, '|');
        champs[i] = p;
        if (i == nombre - 1)
            return separateur == NULL;
        if (!separateur)
            return 0;
        *separateur = '\0';
        p = separateur + 1;
    }
    return 0;
}

/**
 * Parses the exact CREATE_CARD command with all six fields, including empty optional fields,
 * then delegates to card creation
 *
 * @param compteur card ID counter and optional locks
 * @param auteur authenticated author's username
 * @param commande command bytes without line framing
 * @param taille command length in bytes
 * @param enregistrer durable persistence callback
 * @param contexte context passed to the callback
 * @param sortie output pointer for the new card
 * @return CARTES_OK on success, or a command or creation error
 */
CartesResultat cartes_traiter_creation(CartesCompteur *compteur, const char *auteur,
                                       const char *commande, size_t taille,
                                       CartesEnregistrer enregistrer, void *contexte,
                                       Carte **sortie)
{
    char copie[CARTES_ACTION_MAX + 1], *champs[6];
    size_t i, separateurs = 0;
    if (sortie)
        *sortie = NULL;
    if (!commande || taille < 12 || memchr(commande, '\0', taille) ||
        memcmp(commande, "CREATE_CARD|", 12))
        return CARTES_SYNTAXE;
    for (i = 12; i < taille; ++i)
        separateurs += commande[i] == '|';
    if (separateurs != 5)
        return CARTES_ARGUMENTS_INCORRECTS;
    if (!auteur || !*auteur)
        return CARTES_NON_AUTHENTIFIE;
    if (taille > CARTES_ACTION_MAX)
        return CARTES_INVALIDES;
    memcpy(copie, commande, taille);
    copie[taille] = '\0';
    separer_champs(copie + 12, champs, 6);
    return cartes_creer(compteur, auteur,
        &(CarteChamps){champs[0], champs[1], champs[2], champs[3], champs[4], champs[5]},
        enregistrer, contexte, sortie);
}

/**
 * Replays a canonical creation with its recorded identifier
 *
 * @param compteur card ID counter and optional locks
 * @param bloc verified block payload
 * @param sortie output pointer for the restored card
 * @return CARTES_OK on success, or a replay error
 */
CartesResultat cartes_rejouer_creation(CartesCompteur *compteur, const char *bloc, Carte **sortie)
{
    char copie[CARTES_ACTION_MAX + 1], canonique[CARTES_ACTION_MAX + 1], *champs[8];
    uintmax_t id;
    size_t octets;
    CarteChamps c;
    Carte *carte;
    CartesResultat resultat = CARTES_INVALIDES;
    int verrouille;
    if (!sortie)
        return CARTES_INVALIDES;
    *sortie = NULL;
    if (!compteur ||
        ((compteur->verrou_chaine != NULL) != (compteur->verrou_etat != NULL)) ||
        (compteur->verrou_chaine && (const void *)compteur->verrou_chaine == compteur->verrou_etat) ||
        !bloc || strlen(bloc) > CARTES_ACTION_MAX || strncmp(bloc, "CREATE_CARTE|", 13))
        return CARTES_INVALIDES;
    strcpy(copie, bloc);
    if (!separer_champs(copie + 13, champs, 8))
        return CARTES_INVALIDES;
    id = strtoumax(champs[1], NULL, 10);
    c = (CarteChamps){champs[2], champs[3], champs[4], champs[5], champs[6], champs[7]};
    verrouille = compteur->verrou_chaine != NULL;
    if (verrouille)
        verrou_chaine_prendre(compteur->verrou_chaine);
    if (!compteur->prochain_id || id < compteur->prochain_id || id > UINT64_MAX ||
        cartes_serialiser(&c, champs[0], (uint64_t)id, canonique, &octets) != CARTES_OK ||
        strcmp(canonique, bloc))
        goto fin;
    carte = nouvelle_carte((uint64_t)id, champs[0], &c);
    if (!carte) {
        resultat = CARTES_MEMOIRE;
        goto fin;
    }
    if (verrouille)
        verrou_etat_ecrire(compteur->verrou_etat);
    *sortie = carte;
    compteur->prochain_id = (uint64_t)id + 1;
    if (verrouille)
        verrou_etat_relacher(compteur->verrou_etat);
    resultat = CARTES_OK;
fin:
    if (verrouille)
        verrou_chaine_relacher(compteur->verrou_chaine);
    return resultat;
}

/**
 * Returns a view whose strings belong to the card. Keep the card alive and hold the state lock
 * while using the view
 *
 * @param c card to read
 * @return card view with borrowed strings, or an empty view if the card is NULL
 */
CarteVue carte_lire(const Carte *c)
{
    CarteVue v = {0};
    if (!c)
        return v;
    v.id = c->id;
    v.createur = c->auteur;
    v.proprietaire = c->proprietaire;
    v.statut = c->statut;
    v.verifiee = c->verifiee;
    v.champs.titre = c->titre;
    v.champs.ville = c->ville;
    v.champs.pays = c->pays;
    v.champs.description = c->description;
    v.champs.image_url = c->image_url;
    v.champs.credit_image = c->credit_image;
    return v;
}

/**
 * Releases the card once no controller or borrowed view still references it
 *
 * @param c card to free
 */
void carte_detruire(Carte *c)
{
    free(c);
}

/**
 * Projects a previously validated ownership change under the shared write lock. Reject changes
 * while the card is reserved for a battle
 *
 * @param c card to update
 * @param proprietaire new owner's validated username
 * @return 1 on success, 0 if the update is rejected
 */
int carte_appliquer_proprietaire(Carte *c, const char *proprietaire)
{
    if (!c || c->en_battle || !comptes_pseudo_valide(proprietaire))
        return 0;
    memmove(c->proprietaire, proprietaire, strlen(proprietaire) + 1);
    return 1;
}

/**
 * Returns the protocol name of a known status, or NULL for an invalid value
 *
 * @param s card status
 * @return protocol status name, or NULL for an unknown status
 */
const char *carte_nom_statut(CarteStatut s)
{
    switch (s) {
    case ACTIVE:
        return "ACTIVE";
    case INACTIVE:
        return "INACTIVE";
    case ARCHIVEE:
        return "ARCHIVEE";
    default:
        return NULL;
    }
}

/**
 * Applies a validated status change under the shared write lock. Preserve final archival and
 * battle reservations, and clear the badge on archival
 *
 * @param c card to update
 * @param s new status
 * @return 1 on success, 0 if the transition is rejected
 */
int carte_appliquer_statut(Carte *c, CarteStatut s)
{
    if (!c || !carte_nom_statut(s) || (c->statut == ARCHIVEE && s != ARCHIVEE))
        return 0;
    if (c->en_battle && s != ACTIVE)
        return 0;
    c->statut = s;
    if (s == ARCHIVEE)
        c->verifiee = 0;
    return 1;
}

/**
 * Updates the battle reservation under the shared write lock after a validated opening or
 * result
 *
 * @param c card to update
 * @param reservee nonzero to reserve the card, zero to release it
 */
void carte_reserver_battle(Carte *c, int reservee)
{
    if (c)
        c->en_battle = !!reservee;
}

/**
 * Reads the battle reservation while the caller holds the shared state lock
 *
 * @param c card to check
 * @return 1 if the card is reserved, 0 otherwise
 */
int carte_en_battle(const Carte *c)
{
    return c && c->en_battle;
}

/**
 * Projects the verification badge under the shared write lock. Archived cards cannot receive
 * or update a badge
 *
 * @param c card to update
 * @param verifiee nonzero to set the badge, zero to clear it
 * @return 1 on success, 0 if the card is missing or archived
 */
int carte_appliquer_verification(Carte *c, int verifiee)
{
    if (!c || c->statut == ARCHIVEE)
        return 0;
    c->verifiee = !!verifiee;
    return 1;
}

/**
 * Returns whether a status permits the requested action. Ownership and other business
 * conditions are checked by the relevant controller
 *
 * @param s current card status
 * @param a proposed action
 * @return 1 if the status permits the action, 0 otherwise
 */
int carte_action_autorisee(CarteStatut s, CarteAction a)
{
    if (a < CARTE_RECOMMANDER || a > CARTE_REACTIVER)
        return 0;
    if (s == ACTIVE)
        return a != CARTE_REACTIVER;
    if (s == INACTIVE)
        return a == CARTE_REPUDIER || a == CARTE_REACTIVER;
    return 0;
}

/**
 * Normalizes a validated city or country name for RM-14 and RM-19. Trim ASCII and Unicode
 * whitespace, collapse internal whitespace to one ASCII space, and lowercase ASCII letters
 * while preserving other UTF-8 sequences
 *
 * @param entree validated city or country name
 * @param sortie output buffer for normalized text (241 chars)
 */
void carte_normaliser_texte(const char *entree, char sortie[241])
{
    const unsigned char *p = (const unsigned char *)entree;
    size_t n = 0;
    int vu_espace = 0;
    if (!sortie)
        return;
    sortie[0] = '\0';
    if (!p)
        return;
    while (*p) {
        const unsigned char *debut = p;
        uint32_t c;
        if (!decoder(&p, &c)) {
            c = *p++;
        }
        if (espace(c)) {
            if (n)
                vu_espace = 1;
            continue;
        }
        if (vu_espace && n < 240)
            sortie[n++] = ' ';
        vu_espace = 0;
        if (c >= 'A' && c <= 'Z') {
            if (n < 240)
                sortie[n++] = (char)(c + 'a' - 'A');
        } else {
            size_t len = (size_t)(p - debut);
            if (n + len <= 240) {
                memcpy(sortie + n, debut, len);
                n += len;
            }
        }
    }
    sortie[n] = '\0';
}
