package model;

import static org.junit.jupiter.api.Assertions.assertAll;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertNotEquals;
import static org.junit.jupiter.api.Assertions.assertNull;
import static org.junit.jupiter.api.Assertions.assertTrue;

import org.junit.jupiter.api.Test;

/**
 * Unit tests of the {@link Carte} model class (section 11.2).
 * No user interface and no server are needed.
 */
class CarteTest {

    /**
     * Builds an active card with an image, owned and created by "alice".
     *
     * @param id identifier of the card
     * @return a new card
     */
    private Carte creerCarte(int id) {
        return new Carte(id, "Nice, la ville du soleil", "Nice", "France",
                "Promenade des Anglais et vieille ville.",
                "https://example.org/nice.jpg", "Photo : Alice",
                "alice", "alice", StatutCarte.ACTIVE, 3, false);
    }

    /**
     * The constructor keeps every value it receives.
     */
    @Test
    void constructeurConserveToutesLesValeurs() {
        Carte carte = creerCarte(42);

        assertAll(
                () -> assertEquals(42, carte.getId()),
                () -> assertEquals("Nice, la ville du soleil", carte.getTitre()),
                () -> assertEquals("Nice", carte.getVille()),
                () -> assertEquals("France", carte.getPays()),
                () -> assertEquals("Promenade des Anglais et vieille ville.", carte.getDescription()),
                () -> assertEquals("https://example.org/nice.jpg", carte.getImageUrl()),
                () -> assertEquals("Photo : Alice", carte.getCreditImage()),
                () -> assertEquals("alice", carte.getProprietaire()),
                () -> assertEquals("alice", carte.getCreateur()),
                () -> assertEquals(StatutCarte.ACTIVE, carte.getStatut()),
                () -> assertEquals(3, carte.getNbRecommandations()),
                () -> assertFalse(carte.isAuthentifiee()));
    }

    /**
     * mettreAJour replaces the four evolving fields with the given values.
     */
    @Test
    void mettreAJourChangeLesChampsEvolutifs() {
        Carte carte = creerCarte(42);

        carte.mettreAJour(StatutCarte.INACTIVE, "bob", 5, true);

        assertAll(
                () -> assertEquals(StatutCarte.INACTIVE, carte.getStatut()),
                () -> assertEquals("bob", carte.getProprietaire()),
                () -> assertEquals(5, carte.getNbRecommandations()),
                () -> assertTrue(carte.isAuthentifiee()));
    }

    /**
     * mettreAJour leaves the descriptive data and the creator unchanged (RM-03).
     */
    @Test
    void mettreAJourNeChangePasLesDonneesDescriptives() {
        Carte carte = creerCarte(42);

        carte.mettreAJour(StatutCarte.INACTIVE, "bob", 5, true);

        assertAll(
                () -> assertEquals(42, carte.getId()),
                () -> assertEquals("Nice, la ville du soleil", carte.getTitre()),
                () -> assertEquals("Nice", carte.getVille()),
                () -> assertEquals("France", carte.getPays()),
                () -> assertEquals("Promenade des Anglais et vieille ville.", carte.getDescription()),
                () -> assertEquals("https://example.org/nice.jpg", carte.getImageUrl()),
                () -> assertEquals("Photo : Alice", carte.getCreditImage()),
                () -> assertEquals("alice", carte.getCreateur()));
    }

    /**
     * estActive is true only for the ACTIVE status.
     */
    @Test
    void estActiveSeulementPourLeStatutActive() {
        Carte carte = creerCarte(42);
        assertTrue(carte.estActive());

        carte.mettreAJour(StatutCarte.INACTIVE, "alice", 3, false);
        assertFalse(carte.estActive());

        carte.mettreAJour(StatutCarte.ARCHIVEE, "alice", 0, false);
        assertFalse(carte.estActive());
    }

    /**
     * estPossedeePar follows the current owner after a change of owner.
     */
    @Test
    void estPossedeeParSuitLeChangementDeProprietaire() {
        Carte carte = creerCarte(42);
        assertTrue(carte.estPossedeePar("alice"));
        assertFalse(carte.estPossedeePar("bob"));

        carte.mettreAJour(StatutCarte.ACTIVE, "bob", 3, false);

        assertFalse(carte.estPossedeePar("alice"));
        assertTrue(carte.estPossedeePar("bob"));
    }

    /**
     * estPossedeePar and estCreeePar return false for a null pseudo instead of failing.
     */
    @Test
    void pseudoNullRenvoieFaux() {
        Carte carte = creerCarte(42);

        assertFalse(carte.estPossedeePar(null));
        assertFalse(carte.estCreeePar(null));
    }

    /**
     * The creator stays the same when the owner changes (RM-02).
     */
    @Test
    void estCreeeParNeChangePasAvecLeProprietaire() {
        Carte carte = creerCarte(42);

        carte.mettreAJour(StatutCarte.ACTIVE, "bob", 3, false);

        assertTrue(carte.estCreeePar("alice"));
        assertFalse(carte.estCreeePar("bob"));
    }

    /**
     * Two cards with the same identifier are equal and share the same hash code,
     * even if their other data differ.
     */
    @Test
    void cartesDeMemeIdSontEgales() {
        Carte carte = creerCarte(42);
        Carte autre = new Carte(42, "Autre titre", "Lyon", "France", "Autre texte",
                null, null, "bob", "bob", StatutCarte.INACTIVE, 0, true);

        assertEquals(carte, autre);
        assertEquals(carte.hashCode(), autre.hashCode());
    }

    /**
     * Cards with different identifiers are not equal; a card is not equal to
     * null or to an object of another type.
     */
    @Test
    void cartesDIdDifferentsNeSontPasEgales() {
        Carte carte = creerCarte(42);

        assertNotEquals(carte, creerCarte(43));
        assertNotEquals(null, carte);
        assertNotEquals("42", carte);
    }

    /**
     * A card without image has a null URL and a null credit, and aUneImage is false.
     */
    @Test
    void carteSansImage() {
        Carte carte = new Carte(7, "Lyon", "Lyon", "France", "Capitale des Gaules",
                null, null, "chloe", "chloe", StatutCarte.ACTIVE, 0, false);

        assertNull(carte.getImageUrl());
        assertNull(carte.getCreditImage());
        assertFalse(carte.aUneImage());
        assertTrue(creerCarte(42).aUneImage());
    }
}