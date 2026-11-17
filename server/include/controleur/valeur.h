#ifndef VALEUR_H
#define VALEUR_H
#include "controleur/recommandation.h"

/* RM-12 / RM-13 : aucun cache, stockage, parametre de valeur client ou delta.
 * Toutes ces fonctions exigent le verrou d'etat partage deja detenu (lecture
 * ou ecriture). Ainsi les cartes, proprietaires et recommandations constituent
 * un instantane coherent, sans reprendre un verrou non recursif.
 * Fournir la collection COMPLETE des cartes courantes pour RM-13.
 * Les pointeurs empruntes restent valides sous ce verrou. Les doublons d'une
 * meme carte (id) sont ignores ; des projections contradictoires sont interdites.
 * Retour : 1 succes, 0 entree invalide ou depassement ; sortie inchangee si 0.
 */
int valeurs_calculer_carte(const Recommandations *r, const Carte *carte, size_t *valeur);
int valeurs_calculer_utilisateur(const Recommandations *r,
    const Carte *const *cartes, size_t nombre, const char *pseudo, size_t *valeur);
/* RM-10/11 : apres application de la recommandation/repudiation. Les lectures
 * suivantes du tableau de bord refletent automatiquement cet etat. */
int valeurs_recalculer_carte(const Recommandations *r, const Carte *carte, size_t *valeur);
/* Apres projection du nouveau proprietaire ; ne realise aucun transfert. */
int valeurs_apres_changement_proprietaire(const Recommandations *r,
    const Carte *const *cartes, size_t nombre, const char *ancien,
    const char *nouveau, size_t *valeur_ancien, size_t *valeur_nouveau);
/* RM-17 applique d'abord son resultat (statuts, recommandations et proprietaires)
 * sous le verrou d'ecriture. Ce point d'entree lit ensuite les deux cartes.
 * RM-13 se lit avec valeurs_calculer_utilisateur, sans invalidation necessaire. */
int valeurs_apres_battle(const Recommandations *r, const Carte *a, const Carte *b,
    size_t *valeur_a, size_t *valeur_b);
#endif
