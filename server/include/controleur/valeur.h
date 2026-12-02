#ifndef VALEUR_H
#define VALEUR_H
#include "controleur/recommandation.h"

/**
 * Computes the RM-12 value from projected state. Archived cards have zero value. Hold the
 * shared state lock for a coherent view of cards and recommendations
 *
 * @param r recommendation controller
 * @param carte card to value
 * @param valeur output card value
 * @return 1 on success, 0 on invalid input with the output unchanged
 */
int valeurs_calculer_carte(const Recommandations *r, const Carte *carte, size_t *valeur);
/**
 * Computes the RM-13 total from the complete card collection while holding the shared state
 * lock. Repeated card IDs are counted once. Supply consistent projections for each ID
 *
 * @param r recommendation controller
 * @param cartes complete collection of current cards
 * @param nombre number of cards in the collection
 * @param pseudo owner's username
 * @param valeur output total value
 * @return 1 on success, 0 on invalid input or overflow with the output unchanged
 */
int valeurs_calculer_utilisateur(const Recommandations *r,
    const Carte *const *cartes, size_t nombre, const char *pseudo, size_t *valeur);
/**
 * Reads the current RM-10 or RM-11 value after applying a recommendation or repudiation under
 * the shared state lock. Later dashboard reads use the updated state directly
 *
 * @param r recommendation controller
 * @param carte card to recompute
 * @param valeur output card value
 * @return 1 on success, 0 on invalid input with the output unchanged
 */
int valeurs_recalculer_carte(const Recommandations *r, const Carte *carte, size_t *valeur);
/**
 * Computes both owners' totals after projecting the ownership change. Hold the shared state
 * lock and keep borrowed card pointers valid through the call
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
int valeurs_apres_changement_proprietaire(const Recommandations *r,
    const Carte *const *cartes, size_t nombre, const char *ancien,
    const char *nouveau, size_t *valeur_ancien, size_t *valeur_nouveau);
/**
 * Reads both values after the RM-17 battle result, including statuses, recommendations and
 * owners, has been applied under the shared state write lock. Owner totals are available
 * directly through valeurs_calculer_utilisateur
 *
 * @param r recommendation controller
 * @param a first card
 * @param b second card
 * @param valeur_a output value for the first card
 * @param valeur_b distinct output value for the second card
 * @return 1 on success, 0 on invalid input with both outputs unchanged
 */
int valeurs_apres_battle(const Recommandations *r, const Carte *a, const Carte *b,
    size_t *valeur_a, size_t *valeur_b);
#endif
