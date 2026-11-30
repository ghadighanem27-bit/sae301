#include "scenarios.h"

/* Count one check and show a precise location on failure. */
int scenario_verifier(Bilan *bilan, int condition, const char *attendu,
    const char *fichier, int ligne)
{
    printf("[%s] %s\n", condition ? "OK" : "ECHEC", attendu);
    if (condition) ++bilan->verifies;
    else {
        ++bilan->echecs;
        fprintf(stderr, "%s:%d\n", fichier, ligne);
    }
    return condition;
}

/* Run every group, stop on failure and always release the shared fixture. */
static int scenarios(void)
{
    static int (*const groupes[])(Simulation *, Bilan *) = {
        scenario_cartes,
        scenario_comptes,
        scenario_recommandations,
        scenario_lancement_votes,
        scenario_resultats,
        scenario_transferts,
        scenario_reprise,
        scenario_legitimations,
        scenario_revendications,
        scenario_authentifications,
        scenario_archivage,
        scenario_pannes,
        scenario_inactivation,
        scenario_inactivation_rejeu
    };
    Simulation *s = calloc(1, sizeof *s);
    Bilan bilan = {0};
    size_t i;
    if (!s) return 0;
    s->silencieux = 1;
    s->verrou_chaine = CRYPTO_THREAD_lock_new();
    s->verrou = CRYPTO_THREAD_lock_new();
    puts("\nSCENARIOS RM-01 A RM-22 - chaque ligne indique le resultat attendu.");
    if (!s->verrou_chaine || !s->verrou) bilan.echecs = 1;
    else for (i = 0; i < sizeof groupes / sizeof *groupes; ++i)
        if (!groupes[i](s, &bilan)) break;
    printf("\nBilan : %u verifications reussies, %u echec(s).\n", bilan.verifies, bilan.echecs);
    puts("RM-08 : non testable sans implementation du gestionnaire de connexions.");
    liberer(s);
    if (s->verrou) CRYPTO_THREAD_lock_free(s->verrou);
    if (s->verrou_chaine) CRYPTO_THREAD_lock_free(s->verrou_chaine);
    free(s);
    return bilan.echecs == 0;
}

/* Run integration scenarios automatically, without an interactive terminal. */
int main(void)
{
    return scenarios() ? EXIT_SUCCESS : EXIT_FAILURE;
}
