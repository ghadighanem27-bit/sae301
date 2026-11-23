package model;

/**
 * Type of a card action performed by a user (section 10.2).
 * <p>
 * Legitimation, claim and authentication are very similar actions, so they
 * share a single {@code ActionCarte} class distinguished by this type.
 */
public enum TypeAction {

    /** The user declared himself holder of the card's city (RM-19). */
    LEGITIMATION,

    /** A legitimated user became the owner of the card (RM-20). */
    REVENDICATION,

    /** A legitimated user gave the "Verified" badge to the card (RM-21). */
    AUTHENTIFICATION
}