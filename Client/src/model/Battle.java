package model;

import java.util.Objects;

/**
 * Battle between two cards (RM-14 to RM-16), as sent by the server.
 * <p>
 * The vote duration is a server parameter: the client uses the remaining time
 * received in seconds and counts it down locally, as an indication only. The
 * server alone closes the battle and decides the outcome; the client never
 * recomputes it.
 */
public class Battle {

    /** Unique identifier of the battle. */
    private final int id;

    /** Identifier of the first card. */
    private final int carteAId;

    /** Identifier of the second card. */
    private final int carteBId;

    /** Pseudo of the user who started the battle. */
    private final String createur;

    /** Previous battle when this one was opened after a tie, {@code null} otherwise. */
    private final Integer idBattlePrecedente;

    /** Votes received by card A. */
    private int votesA;

    /** Votes received by card B. */
    private int votesB;

    /** Remaining seconds before the vote closes. */
    private int tempsRestant;

    /** State of the battle. */
    private EtatBattle etat;

    /** Outcome, {@code null} while the battle is running. */
    private TypeFin typeFin;

    /** Winning card (victory or draw), {@code null} otherwise. */
    private Integer idGagnant;

    /** Whether the current user already voted (visual help only). */
    private boolean aDejaVote;

    /**
     * Creates a running battle with no vote.
     *
     * @param id           identifier of the battle
     * @param carteAId     identifier of the first card
     * @param carteBId     identifier of the second card
     * @param createur     pseudo of the user who started it
     * @param tempsRestant remaining seconds
     */
    public Battle(int id, int carteAId, int carteBId, String createur, int tempsRestant) {
        this(id, carteAId, carteBId, createur, tempsRestant, null);
    }

    /**
     * Creates a running battle with no vote, possibly opened after a tie.
     *
     * @param id                 identifier of the battle
     * @param carteAId           identifier of the first card
     * @param carteBId           identifier of the second card
     * @param createur           pseudo of the user who started it
     * @param tempsRestant       remaining seconds
     * @param idBattlePrecedente previous battle after a tie, or {@code null}
     */
    public Battle(int id, int carteAId, int carteBId, String createur, int tempsRestant,
                  Integer idBattlePrecedente) {
        this.id = id;
        this.carteAId = carteAId;
        this.carteBId = carteBId;
        this.createur = createur;
        this.tempsRestant = Math.max(0, tempsRestant);
        this.idBattlePrecedente = idBattlePrecedente;
        this.etat = EtatBattle.EN_COURS;
    }

    /**
     * Replaces the evolving data with the values received from the server.
     *
     * @param votesA       votes of card A
     * @param votesB       votes of card B
     * @param tempsRestant remaining seconds
     * @param etat         state of the battle
     * @param typeFin      outcome, or {@code null} while running
     * @param idGagnant    winning card, or {@code null}
     */
    public void mettreAJour(int votesA, int votesB, int tempsRestant, EtatBattle etat,
                            TypeFin typeFin, Integer idGagnant) {
        this.votesA = votesA;
        this.votesB = votesB;
        this.tempsRestant = Math.max(0, tempsRestant);
        this.etat = etat;
        this.typeFin = typeFin;
        this.idGagnant = idGagnant;
    }

    /**
     * Updates the votes only, after an OK_VOTE.
     *
     * @param votesA votes of card A
     * @param votesB votes of card B
     */
    public void mettreAJourVotes(int votesA, int votesB) {
        this.votesA = votesA;
        this.votesB = votesB;
    }

    /**
     * Removes one second from the remaining time, never going below zero.
     * Called by the local countdown of the view.
     */
    public void decrementerTemps() {
        if (tempsRestant > 0) {
            tempsRestant--;
        }
    }

    /**
     * Tells whether the battle still accepts votes.
     *
     * @return {@code true} if the state is {@link EtatBattle#EN_COURS}
     */
    public boolean estEnCours() {
        return etat == EtatBattle.EN_COURS;
    }

    /**
     * Tells whether the battle is closed.
     *
     * @return {@code true} if the state is {@link EtatBattle#TERMINEE}
     */
    public boolean estTerminee() {
        return etat == EtatBattle.TERMINEE;
    }

    /**
     * Tells whether the battle ended on a tie (a new battle replaces it).
     *
     * @return {@code true} if the outcome is {@link TypeFin#EGALITE}
     */
    public boolean estEgalite() {
        return typeFin == TypeFin.EGALITE;
    }

    /**
     * Tells whether the given card is one of the two cards of the battle.
     *
     * @param carteId identifier of a card
     * @return {@code true} if the card takes part in the battle
     */
    public boolean concerne(int carteId) {
        return carteAId == carteId || carteBId == carteId;
    }

    /**
     * Returns the identifier of the battle.
     *
     * @return the identifier
     */
    public int getId() {
        return id;
    }

    /**
     * Returns the identifier of the first card.
     *
     * @return the identifier of card A
     */
    public int getCarteAId() {
        return carteAId;
    }

    /**
     * Returns the identifier of the second card.
     *
     * @return the identifier of card B
     */
    public int getCarteBId() {
        return carteBId;
    }

    /**
     * Returns the pseudo of the user who started the battle.
     *
     * @return the creator
     */
    public String getCreateur() {
        return createur;
    }

    /**
     * Returns the votes of card A.
     *
     * @return the votes of card A
     */
    public int getVotesA() {
        return votesA;
    }

    /**
     * Returns the votes of card B.
     *
     * @return the votes of card B
     */
    public int getVotesB() {
        return votesB;
    }

    /**
     * Returns the remaining seconds before the vote closes.
     *
     * @return the remaining time
     */
    public int getTempsRestant() {
        return tempsRestant;
    }

    /**
     * Returns the state of the battle.
     *
     * @return the state
     */
    public EtatBattle getEtat() {
        return etat;
    }

    /**
     * Returns the outcome of the battle.
     *
     * @return the outcome, or {@code null} while running
     */
    public TypeFin getTypeFin() {
        return typeFin;
    }

    /**
     * Returns the previous battle when this one was opened after a tie.
     *
     * @return the previous battle identifier, or {@code null}
     */
    public Integer getIdBattlePrecedente() {
        return idBattlePrecedente;
    }

    /**
     * Returns the winning card.
     *
     * @return the winner identifier, or {@code null}
     */
    public Integer getIdGagnant() {
        return idGagnant;
    }

    /**
     * Tells whether the current user already voted.
     *
     * @return {@code true} if a vote was recorded for the current user
     */
    public boolean isADejaVote() {
        return aDejaVote;
    }

    /**
     * Records whether the current user already voted (visual help only).
     *
     * @param aDejaVote {@code true} once the vote is known
     */
    public void setADejaVote(boolean aDejaVote) {
        this.aDejaVote = aDejaVote;
    }

    /**
     * Two battles are equal when they have the same identifier.
     *
     * @param o the object to compare with
     * @return {@code true} if {@code o} is a battle with the same identifier
     */
    @Override
    public boolean equals(Object o) {
        if (this == o) {
            return true;
        }
        if (!(o instanceof Battle)) {
            return false;
        }
        return id == ((Battle) o).id;
    }

    /**
     * Hash code consistent with {@link #equals}: based on the identifier only.
     *
     * @return the hash code
     */
    @Override
    public int hashCode() {
        return Objects.hash(id);
    }

    /**
     * Returns a short text describing the battle, for debugging.
     *
     * @return a description of the battle
     */
    @Override
    public String toString() {
        return "Battle{id=" + id + ", " + carteAId + " vs " + carteBId + ", votes=" + votesA + "-" + votesB
                + ", temps=" + tempsRestant + ", etat=" + etat + ", typeFin=" + typeFin + "}";
    }
}
