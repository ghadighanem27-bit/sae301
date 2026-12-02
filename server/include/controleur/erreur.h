#ifndef CONTROLEUR_ERREUR_H
#define CONTROLEUR_ERREUR_H

#include "controleur/battle.h"
#include "controleur/inactivation.h"

/**
 * Maps the result of a card operation to a protocol error
 *
 * @param r card operation result
 * @return RM-31 error payload without TCP framing, or NULL on success
 */
const char *cartes_erreur(CartesResultat);
/**
 * Maps the result of an account operation to a protocol error
 *
 * @param r account operation result
 * @return RM-31 error payload without TCP framing, or NULL on success
 */
const char *comptes_erreur(ComptesResultat);
/**
 * Maps the result of a recommendation operation to a protocol error
 *
 * @param r detailed recommendation operation result
 * @return RM-31 error payload without TCP framing, or NULL on success
 */
const char *recommandations_erreur(RecommandationsResultat);
/**
 * Maps the result of a battle operation to a protocol error
 *
 * @param r detailed battle operation result
 * @return RM-31 error payload without TCP framing, or NULL on success
 */
const char *battles_erreur(BattlesResultat);
/**
 * Maps the result of a legitimation operation to a protocol error
 *
 * @param r legitimation operation result
 * @return RM-31 error payload without TCP framing, or NULL on success
 */
const char *legitimations_erreur(LegitimationsResultat);
/**
 * Maps the result of an activation or deactivation to a protocol error
 *
 * @param r activation or deactivation result
 * @return RM-31 error payload without TCP framing, or NULL on success
 */
const char *inactivations_erreur(InactivationsResultat);

#endif
