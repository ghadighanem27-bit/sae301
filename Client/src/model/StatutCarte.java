package model;

/**
 * Status of a card (business rule RM-06).
 * <p>
 * The status is always decided by the server; the client only displays it.
 * Values match exactly the strings sent by the server protocol.
 */
public enum StatutCarte {

    /** Normal card: every action is possible on it. */
    ACTIVE,

    /**
     * Card set aside by its legitimated owner: only repudiating a
     * recommendation and reactivation by the owner remain possible.
     */
    INACTIVE,

    /** Card that lost a battle: final status, no action is possible anymore. */
    ARCHIVEE
}