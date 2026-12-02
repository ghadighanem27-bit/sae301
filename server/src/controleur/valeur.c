#include "controleur/valeur.h"
#include <string.h>

/**
 * Computes the card value from distinct active recommendations. Archived cards have zero
 * value. The caller holds the shared state lock
 *
 * @param r recommendation controller
 * @param carte card to value
 * @param valeur output card value
 * @return 1 on success, 0 on invalid input with the output unchanged
 */
int valeurs_calculer_carte(const Recommandations *r, const Carte *carte, size_t *valeur)
{
    CarteVue v;
    if (!r || !carte || !valeur)
        return 0;
    v = carte_lire(carte);
    if (!v.id || !carte_nom_statut(v.statut))
        return 0;
    *valeur = v.statut == ARCHIVEE ? 0 : recommandations_actives_verrouillees(r, v.id);
    return 1;
}

/**
 * Sums values of cards currently owned by the canonical username, ignoring repeated card IDs.
 * The caller supplies the complete card collection and holds the shared state lock
 *
 * @param r recommendation controller
 * @param cartes complete collection of current cards
 * @param nombre number of cards in the collection
 * @param pseudo owner's username
 * @param valeur output total value
 * @return 1 on success, 0 on invalid input or overflow with the output unchanged
 */
int valeurs_calculer_utilisateur(const Recommandations *r, const Carte *const *cartes,
                                 size_t nombre, const char *pseudo, size_t *valeur)
{
    size_t i, j, total = 0;
    char cle[33];
    if (!r || !valeur || (nombre && !cartes) || !comptes_pseudo_valide(pseudo))
        return 0;
    comptes_cle_pseudo(pseudo, cle);
    for (i = 0; i < nombre; ++i) {
        CarteVue v;
        char proprietaire[33];
        size_t points;
        if (!cartes[i])
            return 0;
        v = carte_lire(cartes[i]);
        if (!comptes_pseudo_valide(v.proprietaire))
            return 0;
        for (j = 0; j < i; ++j)
            if (carte_lire(cartes[j]).id == v.id)
                break;
        if (j != i)
            continue;
        comptes_cle_pseudo(v.proprietaire, proprietaire);
        if (strcmp(cle, proprietaire))
            continue;
        if (!valeurs_calculer_carte(r, cartes[i], &points) || points > SIZE_MAX - total)
            return 0;
        total += points;
    }
    *valeur = total;
    return 1;
}

/**
 * Recomputes the current card value without a cache. The caller holds the shared state lock
 *
 * @param r recommendation controller
 * @param carte card to recompute
 * @param valeur output card value
 * @return 1 on success, 0 on invalid input with the output unchanged
 */
int valeurs_recalculer_carte(const Recommandations *r, const Carte *carte, size_t *valeur)
{
    return valeurs_calculer_carte(r, carte, valeur);
}

/**
 * Reads both owners' totals after an ownership change has been applied under the shared write
 * lock. Publish both outputs only if both calculations succeed
 *
 * @param r recommendation controller
 * @param cartes complete collection of current cards
 * @param nombre number of cards in the collection
 * @param ancien previous owner's username
 * @param nouveau new owner's username
 * @param valeur_ancien output total for the previous owner
 * @param valeur_nouveau distinct output total for the new owner
 * @return 1 on success, 0 on invalid input or overflow with both outputs unchanged
 */
int valeurs_apres_changement_proprietaire(const Recommandations *r, const Carte *const *cartes,
                                          size_t nombre, const char *ancien, const char *nouveau,
                                          size_t *valeur_ancien, size_t *valeur_nouveau)
{
    size_t a, b;
    if (!valeur_ancien || !valeur_nouveau || valeur_ancien == valeur_nouveau ||
        !valeurs_calculer_utilisateur(r, cartes, nombre, ancien, &a) ||
        !valeurs_calculer_utilisateur(r, cartes, nombre, nouveau, &b))
        return 0;
    *valeur_ancien = a;
    *valeur_nouveau = b;
    return 1;
}

/**
 * Reads both card values after the battle result has been applied under the shared write lock
 *
 * @param r recommendation controller
 * @param a first card
 * @param b second card
 * @param valeur_a output value for the first card
 * @param valeur_b distinct output value for the second card
 * @return 1 on success, 0 on invalid input with both outputs unchanged
 */
int valeurs_apres_battle(const Recommandations *r, const Carte *a, const Carte *b, size_t *valeur_a,
                         size_t *valeur_b)
{
    size_t va, vb;
    if (!valeur_a || !valeur_b || valeur_a == valeur_b || !valeurs_calculer_carte(r, a, &va) ||
        !valeurs_calculer_carte(r, b, &vb))
        return 0;
    *valeur_a = va;
    *valeur_b = vb;
    return 1;
}
