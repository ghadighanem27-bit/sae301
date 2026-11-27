#ifndef TEST_SCENARIOS_H
#define TEST_SCENARIOS_H
#include "support/simulation.h"

typedef struct { unsigned verifies, echecs; } Bilan;
/* Evaluate once; report the failing file and line, then stop this group. */
#define VERIFIER(condition, attendu) do { \
    if (!scenario_verifier(bilan, (condition), attendu, __FILE__, __LINE__)) return 0; \
} while (0)
#define PREPARER() do { \
    if (!preparer_scenario(s)) { \
        scenario_verifier(bilan, 0, "Initialisation du scenario", __FILE__, __LINE__); \
        return 0; \
    } \
} while (0)

int scenario_verifier(Bilan *, int condition, const char *attendu, const char *fichier, int ligne);
int scenario_cartes(Simulation *, Bilan *);
int scenario_comptes(Simulation *, Bilan *);
int scenario_recommandations(Simulation *, Bilan *);
int scenario_lancement_votes(Simulation *, Bilan *);
int scenario_resultats(Simulation *, Bilan *);
int scenario_transferts(Simulation *, Bilan *);
int scenario_reprise(Simulation *, Bilan *);
int scenario_legitimations(Simulation *, Bilan *);
int scenario_revendications(Simulation *, Bilan *);
int scenario_authentifications(Simulation *, Bilan *);
int scenario_archivage(Simulation *, Bilan *);
int scenario_pannes(Simulation *, Bilan *);
int scenario_inactivation(Simulation *, Bilan *);
int scenario_inactivation_rejeu(Simulation *, Bilan *);
#endif
