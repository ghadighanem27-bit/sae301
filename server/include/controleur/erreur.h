#ifndef CONTROLEUR_ERREUR_H
#define CONTROLEUR_ERREUR_H

#include "controleur/battle.h"
#include "controleur/inactivation.h"

/* Return a complete RM-31 error payload, without TCP framing, or NULL on
 * success. Use the detailed battle and recommendation entry points. */
const char *cartes_erreur(CartesResultat);
const char *comptes_erreur(ComptesResultat);
const char *recommandations_erreur(RecommandationsResultat);
const char *battles_erreur(BattlesResultat);
const char *legitimations_erreur(LegitimationsResultat);
const char *inactivations_erreur(InactivationsResultat);

#endif
