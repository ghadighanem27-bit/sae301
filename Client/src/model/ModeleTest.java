package model;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertNotEquals;
import static org.junit.jupiter.api.Assertions.assertNull;
import static org.junit.jupiter.api.Assertions.assertTrue;

import org.junit.jupiter.api.Test;

/**
 * Unit tests of the model classes other than {@link Carte}:
 * {@link Utilisateur}, {@link Battle}, {@link Recommandation} and {@link ActionCarte}.
 */
class ModeleTest {

    /**
     * Users are identified by their pseudo; mettreAJour changes value and connection.
     */
    @Test
    void utilisateur() {
        Utilisateur alice = new Utilisateur("alice");
        assertEquals(0, alice.getValeur());
        assertFalse(alice.isConnecte());

        alice.mettreAJour(7, true);

        assertEquals(7, alice.getValeur());
        assertTrue(alice.isConnecte());
        assertEquals(new Utilisateur("alice", 1, false), alice);
        assertEquals(new Utilisateur("alice").hashCode(), alice.hashCode());
        assertNotEquals(new Utilisateur("bob"), alice);
    }

    /**
     * A new battle is running with no vote and no outcome.
     */
    @Test
    void battleNouvelle() {
        Battle battle = new Battle(1, 10, 20, "alice", 60);

        assertTrue(battle.estEnCours());
        assertFalse(battle.estTerminee());
        assertEquals(0, battle.getVotesA());
        assertNull(battle.getTypeFin());
        assertNull(battle.getIdBattlePrecedente());
        assertFalse(battle.isADejaVote());
        assertTrue(battle.concerne(20));
        assertFalse(battle.concerne(30));
    }

    /**
     * decrementerTemps never goes below zero.
     */
    @Test
    void battleDecrementerTemps() {
        Battle battle = new Battle(1, 10, 20, "alice", 1);

        battle.decrementerTemps();
        battle.decrementerTemps();

        assertEquals(0, battle.getTempsRestant());
    }

    /**
     * mettreAJour closes the battle; estEgalite is true only for a tie.
     */
    @Test
    void battleMettreAJourEtEgalite() {
        Battle battle = new Battle(1, 10, 20, "alice", 60);

        battle.mettreAJour(2, 2, 0, EtatBattle.TERMINEE, TypeFin.EGALITE, null);

        assertTrue(battle.estTerminee());
        assertTrue(battle.estEgalite());
        assertEquals(2, battle.getVotesB());

        battle.mettreAJour(3, 2, 0, EtatBattle.TERMINEE, TypeFin.VICTOIRE, 10);
        assertFalse(battle.estEgalite());
        assertEquals(10, battle.getIdGagnant());
    }

    /**
     * Battles are equal by identifier only.
     */
    @Test
    void battleEgalite() {
        assertEquals(new Battle(1, 10, 20, "alice", 60), new Battle(1, 11, 21, "bob", 5));
        assertNotEquals(new Battle(1, 10, 20, "alice", 60), new Battle(2, 10, 20, "alice", 60));
    }

    /**
     * A recommendation is active by default, repudier deactivates it, and the pair
     * (user, card) identifies it.
     */
    @Test
    void recommandation() {
        Recommandation recommandation = new Recommandation("alice", 42);
        assertTrue(recommandation.isActive());
        assertTrue(recommandation.estDonneePar("alice"));
        assertFalse(recommandation.estDonneePar(null));

        recommandation.repudier();

        assertFalse(recommandation.isActive());
        assertEquals(new Recommandation("alice", 42, true), recommandation);
        assertNotEquals(new Recommandation("alice", 43), recommandation);
        assertNotEquals(new Recommandation("bob", 42), recommandation);
    }

    /**
     * The seal is kept but ignored by equals; the type distinguishes actions.
     */
    @Test
    void actionCarte() {
        ActionCarte avecSceau = new ActionCarte("alice", 42, TypeAction.AUTHENTIFICATION, "00ff");
        ActionCarte sansSceau = new ActionCarte("alice", 42, TypeAction.AUTHENTIFICATION);

        assertEquals("00ff", avecSceau.getSceau());
        assertNull(sansSceau.getSceau());
        assertEquals(sansSceau, avecSceau);
        assertEquals(sansSceau.hashCode(), avecSceau.hashCode());
        assertNotEquals(new ActionCarte("alice", 42, TypeAction.LEGITIMATION), avecSceau);
    }
}
