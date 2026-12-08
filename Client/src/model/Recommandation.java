package model;

import java.util.Objects;

/**
 * Recommendation of a card by a user (RM-10, RM-11).
 * <p>
 * The client only knows the latest recommendation of a (user, card) pair:
 * active, or repudiated. A repudiated recommendation stays known but no longer
 * counts in the value of the card; its history stays in the blockchain.
 */
public class Recommandation {

    /** Pseudo of the user who recommended the card. */
    private final String utilisateur;

    /** Identifier of the recommended card. */
    private final int carteId;

    /** {@code false} once the recommendation has been repudiated. */
    private boolean active;

    /**
     * Creates an active recommendation.
     *
     * @param utilisateur pseudo of the user who recommends
     * @param carteId     identifier of the recommended card
     */
    public Recommandation(String utilisateur, int carteId) {
        this(utilisateur, carteId, true);
    }

    /**
     * Creates a recommendation with the given state, as sent in a REC message.
     *
     * @param utilisateur pseudo of the user who recommends
     * @param carteId     identifier of the recommended card
     * @param active      whether the recommendation is active
     */
    public Recommandation(String utilisateur, int carteId, boolean active) {
        this.utilisateur = utilisateur;
        this.carteId = carteId;
        this.active = active;
    }

    /**
     * Marks the recommendation as repudiated, once the server confirmed it.
     */
    public void repudier() {
        active = false;
    }

    /**
     * Replaces the state with the one received from the server.
     *
     * @param active whether the recommendation is active
     */
    public void setActive(boolean active) {
        this.active = active;
    }

    /**
     * Tells whether the recommendation was given by the given user.
     *
     * @param pseudo pseudo of the user, may be {@code null}
     * @return {@code true} if the user gave this recommendation
     */
    public boolean estDonneePar(String pseudo) {
        return pseudo != null && pseudo.equals(utilisateur);
    }

    /**
     * Returns the pseudo of the user who recommended.
     *
     * @return the pseudo
     */
    public String getUtilisateur() {
        return utilisateur;
    }

    /**
     * Returns the identifier of the recommended card.
     *
     * @return the card identifier
     */
    public int getCarteId() {
        return carteId;
    }

    /**
     * Tells whether the recommendation is active.
     *
     * @return {@code false} if it has been repudiated
     */
    public boolean isActive() {
        return active;
    }

    /**
     * Two recommendations are equal when they link the same user to the same card.
     *
     * @param o the object to compare with
     * @return {@code true} if {@code o} has the same user and card
     */
    @Override
    public boolean equals(Object o) {
        if (this == o) {
            return true;
        }
        if (!(o instanceof Recommandation)) {
            return false;
        }
        Recommandation autre = (Recommandation) o;
        return carteId == autre.carteId && Objects.equals(utilisateur, autre.utilisateur);
    }

    /**
     * Hash code consistent with {@link #equals}.
     *
     * @return the hash code
     */
    @Override
    public int hashCode() {
        return Objects.hash(utilisateur, carteId);
    }

    /**
     * Returns a short text describing the recommendation, for debugging.
     *
     * @return a description of the recommendation
     */
    @Override
    public String toString() {
        return "Recommandation{utilisateur='" + utilisateur + "', carteId=" + carteId + ", active=" + active + "}";
    }
}
