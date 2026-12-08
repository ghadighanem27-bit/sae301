package model;

import java.util.Objects;

/**
 * Accepted legitimation, claim or authentication of a card (RM-19 to RM-21).
 * <p>
 * The three actions are close, so they share this class and are distinguished
 * by {@link TypeAction}. A refusal is never recorded (it is an ERROR message),
 * so this class only represents accepted actions and has no status.
 * <p>
 * The authenticity seal is only sent in OK_AUTHENTICATE, so it is only known by
 * the requesting client; it is {@code null} in every other case.
 */
public class ActionCarte {

    /** Pseudo of the user who performed the action. */
    private final String utilisateur;

    /** Identifier of the card concerned. */
    private final int carteId;

    /** Kind of action. */
    private final TypeAction type;

    /** Authenticity seal, or {@code null} if unknown. */
    private final String sceau;

    /**
     * Creates an action without seal (confirmation or ACTION message).
     *
     * @param utilisateur pseudo of the user
     * @param carteId     identifier of the card
     * @param type        kind of action
     */
    public ActionCarte(String utilisateur, int carteId, TypeAction type) {
        this(utilisateur, carteId, type, null);
    }

    /**
     * Creates an action with its seal (OK_AUTHENTICATE).
     *
     * @param utilisateur pseudo of the user
     * @param carteId     identifier of the card
     * @param type        kind of action
     * @param sceau       authenticity seal, or {@code null}
     */
    public ActionCarte(String utilisateur, int carteId, TypeAction type, String sceau) {
        this.utilisateur = utilisateur;
        this.carteId = carteId;
        this.type = type;
        this.sceau = sceau;
    }

    /**
     * Returns the pseudo of the user who performed the action.
     *
     * @return the pseudo
     */
    public String getUtilisateur() {
        return utilisateur;
    }

    /**
     * Returns the identifier of the card concerned.
     *
     * @return the card identifier
     */
    public int getCarteId() {
        return carteId;
    }

    /**
     * Returns the kind of action.
     *
     * @return the type
     */
    public TypeAction getType() {
        return type;
    }

    /**
     * Returns the authenticity seal.
     *
     * @return the seal, or {@code null} if unknown
     */
    public String getSceau() {
        return sceau;
    }

    /**
     * Two actions are equal when they have the same user, card and type.
     * The seal is ignored: an ACTION message and an OK_AUTHENTICATE describe the same action.
     *
     * @param o the object to compare with
     * @return {@code true} if {@code o} is the same action
     */
    @Override
    public boolean equals(Object o) {
        if (this == o) {
            return true;
        }
        if (!(o instanceof ActionCarte)) {
            return false;
        }
        ActionCarte autre = (ActionCarte) o;
        return carteId == autre.carteId && type == autre.type
                && Objects.equals(utilisateur, autre.utilisateur);
    }

    /**
     * Hash code consistent with {@link #equals}.
     *
     * @return the hash code
     */
    @Override
    public int hashCode() {
        return Objects.hash(utilisateur, carteId, type);
    }

    /**
     * Returns a short text describing the action, for debugging.
     *
     * @return a description of the action
     */
    @Override
    public String toString() {
        return "ActionCarte{utilisateur='" + utilisateur + "', carteId=" + carteId
                + ", type=" + type + ", sceau=" + sceau + "}";
    }
}
