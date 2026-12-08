package model;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertNull;
import static org.junit.jupiter.api.Assertions.assertSame;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.util.List;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;

/**
 * Unit tests of {@link ClientState}. Only javafx.collections is used:
 * no JavaFX toolkit, no server.
 */
class ClientStateTest {

    /** State under test, logged in as "alice". */
    private ClientState etat;

    /**
     * Builds an active card without image.
     *
     * @param id           identifier
     * @param proprietaire owner and creator
     * @return the card
     */
    private static Carte carte(int id, String proprietaire) {
        return new Carte(id, "Titre " + id, "Ville" + id, "France", "Description", null, null,
                proprietaire, proprietaire, StatutCarte.ACTIVE, 0, false);
    }

    /**
     * Logs "alice" in and loads three cards: 1 and 2 owned by alice, 3 owned by bob.
     */
    @BeforeEach
    void preparer() {
        etat = new ClientState();
        etat.onLoginReussi(new Utilisateur("alice", 10, true));
        etat.onCarteRecue(carte(1, "alice"));
        etat.onCarteRecue(carte(2, "alice"));
        etat.onCarteRecue(carte(3, "bob"));
    }

    /**
     * "Mes cartes" holds the cards owned or created by the current user, and follows a claim.
     */
    @Test
    void mesCartesSuitLaRevendication() {
        assertEquals(List.of(1, 2), ids(etat.getMesCartes()));

        etat.onActionCarteAcceptee(new ActionCarte("alice", 3, TypeAction.REVENDICATION));

        assertEquals(List.of(1, 2, 3), ids(etat.getMesCartes()));
        assertEquals(List.of(3), ids(etat.getCartesRevendiquees()));
        assertEquals("alice", etat.getCarte(3).orElseThrow().getProprietaire());
    }

    /**
     * A CARD for a known card updates the same instance instead of adding a duplicate.
     */
    @Test
    void carteConnueMiseAJourSurPlace() {
        Carte avant = etat.getCarte(1).orElseThrow();
        Carte recue = carte(1, "bob");
        recue.mettreAJour(StatutCarte.INACTIVE, "bob", 4, true);

        etat.onCarteRecue(recue);

        assertEquals(3, etat.getCartes().size());
        assertSame(avant, etat.getCarte(1).orElseThrow());
        assertEquals(StatutCarte.INACTIVE, avant.getStatut());
        assertEquals(4, avant.getNbRecommandations());
    }

    /**
     * Given and received recommendations are separated; the new value updates the card.
     */
    @Test
    void recommandationsDonneesEtRecues() {
        etat.onRecommandationMiseAJour(new Recommandation("alice", 3), 1);
        etat.onRecommandationMiseAJour(new Recommandation("bob", 1), null);

        assertEquals(1, etat.getRecommandationsDonnees().size());
        assertEquals(3, etat.getRecommandationsDonnees().get(0).getCarteId());
        assertEquals(1, etat.getRecommandationsRecues().size());
        assertEquals("bob", etat.getRecommandationsRecues().get(0).getUtilisateur());
        assertEquals(1, etat.getCarte(3).orElseThrow().getNbRecommandations());
        assertTrue(etat.aRecommande(3));

        etat.onRecommandationMiseAJour(new Recommandation("alice", 3, false), 0);

        assertFalse(etat.aRecommande(3));
        assertEquals(1, etat.getRecommandations().stream().filter(r -> r.getCarteId() == 3).count());
    }

    /**
     * Only connected users appear in the connected list, which follows USER messages.
     */
    @Test
    void utilisateursConnectes() {
        etat.onUtilisateurMisAJour(new Utilisateur("bob", 2, true));
        assertEquals(2, etat.getUtilisateursConnectes().size());

        etat.onUtilisateurMisAJour(new Utilisateur("bob", 2, false));
        assertEquals(1, etat.getUtilisateursConnectes().size());

        etat.onUtilisateurMisAJour(new Utilisateur("alice", 15, true));
        assertEquals(15, etat.getUtilisateurCourant().getValeur());
    }

    /**
     * Legitimation and authentication are mirrored in the state.
     */
    @Test
    void legitimationEtAuthentification() {
        assertFalse(etat.estLegitime(1));

        etat.onActionCarteAcceptee(new ActionCarte("alice", 1, TypeAction.LEGITIMATION));
        etat.onActionCarteAcceptee(new ActionCarte("alice", 1, TypeAction.AUTHENTIFICATION, "abc"));
        etat.onActionCarteAcceptee(new ActionCarte("bob", 3, TypeAction.LEGITIMATION));

        assertTrue(etat.estLegitime(1));
        assertFalse(etat.estLegitime(3));
        assertEquals(List.of(1), ids(etat.getMesLegitimations()));
        assertEquals(List.of(1), ids(etat.getCartesAuthentifiees()));
    }

    /**
     * A new battle on one of my cards is reported once, never during the restoration,
     * never when I started it and never for a rematch after a tie.
     */
    @Test
    void nouvelleBattleSignaleeUneSeuleFois() {
        Battle pendantRestauration = new Battle(10, 1, 3, "bob", 60);
        etat.onBattleMiseAJour(pendantRestauration);
        etat.onContexteRestaure();

        Battle nouvelle = new Battle(11, 2, 3, "bob", 60);
        Battle parMoi = new Battle(12, 1, 3, "alice", 60);
        Battle relance = new Battle(13, 2, 3, "SERVEUR", 60, 11);
        Battle sansMoi = new Battle(14, 3, 3, "bob", 60);

        assertFalse(etat.estNouvelleBattleMeConcernant(pendantRestauration));
        assertTrue(etat.estNouvelleBattleMeConcernant(nouvelle));
        assertFalse(etat.estNouvelleBattleMeConcernant(nouvelle));
        assertFalse(etat.estNouvelleBattleMeConcernant(parMoi));
        assertFalse(etat.estNouvelleBattleMeConcernant(relance));
        assertFalse(etat.estNouvelleBattleMeConcernant(sansMoi));
    }

    /**
     * OK_VOTE updates the votes and the vote flag, which survives a later BATTLE message.
     */
    @Test
    void voteEnregistre() {
        etat.onBattleMiseAJour(new Battle(5, 1, 3, "bob", 60));

        etat.onVoteEnregistre(5, 1, 0);
        Battle maj = new Battle(5, 1, 3, "bob", 40);
        maj.mettreAJour(1, 1, 40, EtatBattle.EN_COURS, null, null);
        etat.onBattleMiseAJour(maj);

        Battle battle = etat.getBattle(5).orElseThrow();
        assertTrue(battle.isADejaVote());
        assertEquals(1, battle.getVotesB());
        assertEquals(40, battle.getTempsRestant());
        assertEquals(1, etat.getBattles().size());
    }

    /**
     * A VOTE message received with the context marks the battle as already voted.
     */
    @Test
    void voteRestaure() {
        etat.onBattleMiseAJour(new Battle(5, 1, 3, "bob", 60));

        etat.onVoteRestaure(5, 3);

        assertTrue(etat.getBattle(5).orElseThrow().isADejaVote());
    }

    /**
     * reinitialiser empties every list and forgets the user and the context.
     */
    @Test
    void reinitialiser() {
        etat.onContexteRestaure();
        etat.onRecommandationMiseAJour(new Recommandation("alice", 3), 1);

        etat.reinitialiser();

        assertNull(etat.getUtilisateurCourant());
        assertFalse(etat.isContexteRestaure());
        assertTrue(etat.getCartes().isEmpty());
        assertTrue(etat.getMesCartes().isEmpty());
        assertTrue(etat.getRecommandations().isEmpty());
    }

    /**
     * Returns the identifiers of a list of cards, in order.
     *
     * @param cartes the cards
     * @return their identifiers
     */
    private static List<Integer> ids(List<Carte> cartes) {
        return cartes.stream().map(Carte::getId).toList();
    }
}
