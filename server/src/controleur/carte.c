#include "controleur/carte.h"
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

/* Decode Unicode scalar values, rejecting overlong encodings, surrogate
 * code points, truncated sequences and values above U+10FFFF. */
static int decoder(const unsigned char **position, uint32_t *point)
{
    const unsigned char *p = *position;
    uint32_t c = *p++, minimum;
    unsigned suite;
    if (c < 0x80) { *point = c; *position = p; return 1; }
    if (c >= 0xc2 && c <= 0xdf) { suite = 1; minimum = 0x80; c &= 0x1f; }
    else if (c >= 0xe0 && c <= 0xef) { suite = 2; minimum = 0x800; c &= 0x0f; }
    else if (c >= 0xf0 && c <= 0xf4) { suite = 3; minimum = 0x10000; c &= 7; }
    else return 0;
    while (suite--) {
        if (*p < 0x80 || *p > 0xbf) return 0;
        c = (c << 6) | (*p++ & 0x3f);
    }
    if (c < minimum || c > 0x10ffff || (c >= 0xd800 && c <= 0xdfff)) return 0;
    *point = c; *position = p;
    return 1;
}

static int espace(uint32_t c)
{
    return c == 0x20 || c == 0xa0 || c == 0x1680 ||
        (c >= 0x2000 && c <= 0x200a) || c == 0x2028 || c == 0x2029 ||
        c == 0x202f || c == 0x205f || c == 0x3000;
}

static int champ_valide(const char *texte, size_t maximum, int obligatoire)
{
    size_t compte = 0;
    int contenu = 0;
    const unsigned char *p = (const unsigned char *)texte;
    if (!p) return 0;
    while (*p) {
        uint32_t c;
        if (!decoder(&p, &c) || c == '|' || c < 0x20 ||
            (c >= 0x7f && c <= 0x9f) || c == 0x2028 || c == 0x2029)
            return 0;
        if (++compte > maximum) return 0;
        if (!espace(c)) contenu = 1;
    }
    return !obligatoire || contenu;
}

static int hexadecimal(unsigned char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
static int ipv4(const unsigned char *p, const unsigned char *fin)
{
    unsigned groupes = 0;
    while (p < fin) {
        unsigned valeur = 0, chiffres = 0;
        while (p < fin && *p >= '0' && *p <= '9') {
            valeur = valeur * 10 + (*p++ - '0');
            if (++chiffres > 3 || valeur > 255) return 0;
        }
        if (!chiffres || ++groupes > 4) return 0;
        if (p == fin) break;
        if (*p++ != '.' || p == fin) return 0;
    }
    return groupes == 4;
}
static int ipv6(const unsigned char *p, const unsigned char *fin)
{
    unsigned groupes = 0;
    int compression = 0;
    if (p == fin) return 0;
    if (*p == ':') {
        if (fin - p < 2 || p[1] != ':') return 0;
        p += 2; compression = 1;
    }
    while (p < fin) {
        const unsigned char *debut = p;
        unsigned chiffres = 0;
        while (p < fin && hexadecimal(*p)) { ++p; ++chiffres; }
        if (p < fin && *p == '.') {
            if (!ipv4(debut, fin)) return 0;
            groupes += 2; p = fin; break;
        }
        if (p == debut || chiffres > 4 || ++groupes > 8) return 0;
        if (p == fin) break;
        if (*p++ != ':' || p == fin) return 0;
        if (*p == ':') {
            if (compression) return 0;
            compression = 1; ++p;
        }
    }
    return compression ? groupes < 8 : groupes == 8;
}
static int prefixe_schema(const char *url, const char *schema)
{
    while (*schema) {
        unsigned char c = (unsigned char)*url++;
        if (c >= 'A' && c <= 'Z') c = (unsigned char)(c + 'a' - 'A');
        if (c != (unsigned char)*schema++) return 0;
    }
    return 1;
}
/* Validate HTTP(S) URL syntax without imposing ASCII-only input.
 * UTF-8 domains and paths are preserved, with no punycode/percent-encoding
 * requirement. Field validation supplies UTF-8, control and length checks.
 * No network lookup or URL normalization is performed. */
static int url_valide(const char *url)
{
    const unsigned char *p, *host, *fin, *utilisateur = NULL;
    if (prefixe_schema(url, "http://")) p = (const unsigned char *)url + 7;
    else if (prefixe_schema(url, "https://")) p = (const unsigned char *)url + 8;
    else return 0;
    host = p;
    while (*p && *p != '/' && *p != '?' && *p != '#') ++p;
    fin = p;
    if (host == fin) return 0;
    /* Optional user information is part of URL syntax, not authentication. */
    for (p = host; p < fin; ++p) {
        if (*p == '@') {
            if (utilisateur) return 0;
            utilisateur = p;
        }
    }
    if (utilisateur) {
        if (memchr(host, '[', (size_t)(utilisateur - host)) ||
            memchr(host, ']', (size_t)(utilisateur - host))) return 0;
        host = utilisateur + 1;
        if (host == fin) return 0;
    }
    p = host;
    if (*p == '[') {
        const unsigned char *fermeture = memchr(p, ']', (size_t)(fin - p));
        if (!fermeture || !ipv6(p + 1, fermeture)) return 0;
        p = fermeture + 1;
        if (p < fin && *p != ':') return 0;
    } else {
        unsigned longueur = 0;
        while (p < fin && *p != ':') {
            uint32_t c;
            if (!decoder(&p, &c)) return 0;
            if (c == '.') {
                if (!longueur || p[-2] == '-') return 0;
                longueur = 0;
            } else {
                if (c < 0x80 && !((c >= 'a' && c <= 'z') ||
                    (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-'))
                    return 0;
                if (!longueur && c == '-') return 0;
                ++longueur;
            }
        }
        if (p == host || p[-1] == '-') return 0;
    }
    if (p < fin) {
        unsigned port = 0;
        ++p;
        if (p == fin) return 0;
        while (p < fin) {
            if (*p < '0' || *p > '9') return 0;
            port = port * 10 + (*p++ - '0');
            if (port > 65535) return 0;
        }
    }
    /* Validate the complete URL as Unicode, not just the path as bytes. */
    p = (const unsigned char *)url;
    while (*p) {
        uint32_t c;
        if (!decoder(&p, &c) || espace(c) || c < 0x20 ||
            (c >= 0x7f && c <= 0x9f) || c == '\\' || c == '"' ||
            c == '<' || c == '>' || c == '{' || c == '}' || c == '^' || c == '`') return 0;
        if (c == '%') {
            unsigned i;
            for (i = 0; i < 2; ++i) {
                if (!hexadecimal(*p)) return 0;
                ++p;
            }
        }
    }
    return 1;
}

CartesResultat cartes_valider(const CarteChamps *c)
{
    if (!c || !champ_valide(c->titre, 60, 1) || !champ_valide(c->ville, 60, 1) ||
        !champ_valide(c->pays, 60, 1) || !champ_valide(c->description, 400, 1) ||
        !champ_valide(c->image_url, 200, 0) || !champ_valide(c->credit_image, 100, 0))
        return CARTES_INVALIDES;
    if (*c->image_url) {
        if (!url_valide(c->image_url) || !champ_valide(c->credit_image, 100, 1))
            return CARTES_INVALIDES;
    } else if (*c->credit_image) return CARTES_INVALIDES;
    return CARTES_OK;
}

static int auteur_valide(const char *auteur)
{
    size_t n = 0;
    if (!auteur) return 0;
    for (; *auteur; ++auteur) {
        unsigned char c = (unsigned char)*auteur;
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-')) return 0;
        if (++n > 32) return 0;
    }
    return n >= 3;
}

CartesResultat cartes_serialiser(const CarteChamps *c, const char *auteur,
    uint64_t id, char action[CARTES_ACTION_MAX + 1], size_t *octets)
{
    int taille;
    if (octets) *octets = 0;
    if (action) action[0] = '\0';
    if (!action || !octets || !id || !auteur_valide(auteur) || cartes_valider(c))
        return CARTES_INVALIDES;
    taille = snprintf(NULL, 0, "CREATE_CARTE|%s|%" PRIu64 "|%s|%s|%s|%s|%s|%s",
        auteur, id, c->titre, c->ville, c->pays, c->description, c->image_url, c->credit_image);
    if (taille < 0 || taille > CARTES_ACTION_MAX) return CARTES_INVALIDES;
    snprintf(action, CARTES_ACTION_MAX + 1, "CREATE_CARTE|%s|%" PRIu64 "|%s|%s|%s|%s|%s|%s",
        auteur, id, c->titre, c->ville, c->pays, c->description, c->image_url, c->credit_image);
    *octets = (size_t)taille;
    return CARTES_OK;
}

CartesResultat cartes_creer(CartesCompteur *compteur, const char *auteur,
    const CarteChamps *c, CartesEnregistrer enregistrer, void *contexte, Carte **sortie)
{
    char action[CARTES_ACTION_MAX + 1];
    size_t octets;
    Carte *carte;
    CartesResultat resultat;
    if (!sortie) return CARTES_INVALIDES;
    *sortie = NULL;
    if (!auteur || !*auteur) return CARTES_NON_AUTHENTIFIE;
    if (!compteur) return CARTES_INVALIDES;
    if (!compteur->prochain_id) return CARTES_IDENTIFIANTS_EPUISES;
    resultat = cartes_serialiser(c, auteur, compteur->prochain_id, action, &octets);
    if (resultat) return resultat;
    if (!enregistrer) return CARTES_ENREGISTREMENT_ECHOUE;
    carte = malloc(sizeof *carte);
    if (!carte) return CARTES_MEMOIRE;
    carte->id = compteur->prochain_id;
    carte->statut = ACTIVE;
    carte->en_battle = 0; carte->verifiee = 0;
    strcpy(carte->auteur, auteur);
    strcpy(carte->proprietaire, auteur);
    strcpy(carte->titre, c->titre); strcpy(carte->ville, c->ville);
    strcpy(carte->pays, c->pays); strcpy(carte->description, c->description);
    strcpy(carte->image_url, c->image_url); strcpy(carte->credit_image, c->credit_image);
    if (!enregistrer(contexte, action, octets)) {
        free(carte);
        return CARTES_ENREGISTREMENT_ECHOUE;
    }
    ++compteur->prochain_id;
    *sortie = carte;
    return CARTES_OK;
}

CartesResultat cartes_traiter_creation(CartesCompteur *compteur,
    const char *auteur, const char *commande, size_t taille,
    CartesEnregistrer enregistrer, void *contexte, Carte **sortie)
{
    char copie[CARTES_ACTION_MAX + 1], *champs[6], *p;
    size_t i;
    CarteChamps c;
    if (sortie) *sortie = NULL;
    if (!commande || taille > CARTES_ACTION_MAX || taille < 12 ||
        memchr(commande, '\0', taille) || memcmp(commande, "CREATE_CARD|", 12))
        return CARTES_INVALIDES;
    memcpy(copie, commande, taille); copie[taille] = '\0';
    p = copie + 12;
    for (i = 0; i < 6; ++i) {
        char *separateur;
        champs[i] = p;
        separateur = strchr(p, '|');
        if (i == 5) { if (separateur) return CARTES_INVALIDES; }
        else {
            if (!separateur) return CARTES_INVALIDES;
            *separateur = '\0'; p = separateur + 1;
        }
    }
    c.titre = champs[0]; c.ville = champs[1]; c.pays = champs[2];
    c.description = champs[3]; c.image_url = champs[4]; c.credit_image = champs[5];
    return cartes_creer(compteur, auteur, &c, enregistrer, contexte, sortie);
}

CarteVue carte_lire(const Carte *c)
{
    CarteVue v = {0};
    if (!c) return v;
    v.id = c->id; v.createur = c->auteur; v.proprietaire = c->proprietaire; v.statut = c->statut;
    v.verifiee = c->verifiee;
    v.champs.titre = c->titre; v.champs.ville = c->ville; v.champs.pays = c->pays;
    v.champs.description = c->description; v.champs.image_url = c->image_url;
    v.champs.credit_image = c->credit_image;
    return v;
}
void carte_detruire(Carte *c) { free(c); }

int carte_appliquer_proprietaire(Carte *c, const char *proprietaire)
{
    if (!c || c->en_battle || !auteur_valide(proprietaire)) return 0;
    memmove(c->proprietaire, proprietaire, strlen(proprietaire) + 1);
    return 1;
}

const char *carte_nom_statut(CarteStatut s)
{
    switch (s) { case ACTIVE: return "ACTIVE"; case INACTIVE: return "INACTIVE";
    case ARCHIVEE: return "ARCHIVEE"; default: return NULL; }
}
int carte_appliquer_statut(Carte *c, CarteStatut s)
{
    if (!c || !carte_nom_statut(s) || (c->statut == ARCHIVEE && s != ARCHIVEE)) return 0;
    if (c->en_battle && s != ACTIVE) return 0;
    c->statut = s;
    if (s == ARCHIVEE) c->verifiee = 0;
    return 1;
}

void carte_reserver_battle(Carte *c, int reservee) { if (c) c->en_battle = !!reservee; }
int carte_en_battle(const Carte *c) { return c && c->en_battle; }
int carte_appliquer_verification(Carte *c, int verifiee)
{
    if (!c || c->statut == ARCHIVEE) return 0;
    c->verifiee = !!verifiee;
    return 1;
}
int carte_action_autorisee(CarteStatut s, CarteAction a)
{
    if (a < CARTE_RECOMMANDER || a > CARTE_REACTIVER) return 0;
    if (s == ACTIVE) return a != CARTE_REACTIVER;
    if (s == INACTIVE) return a == CARTE_REPUDIER || a == CARTE_REACTIVER;
    return 0;
}
