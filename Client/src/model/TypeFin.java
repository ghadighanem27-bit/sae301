package model;

/**
 * Outcome of a finished battle (business rule RM-16).
 * <p>
 * The outcome is computed by the server only; the client never recomputes it.
 */
public enum TypeFin {

    /** One card received strictly more votes than the other and wins. */
    VICTOIRE,

    /**
     * Non-zero tie after the tie limit was reached: the server drew the
     * winner at random.
     */
    TIRAGE_AU_SORT,

    /**
     * Non-zero tie below the tie limit: the battle is closed and a new
     * battle is opened between the same cards.
     */
    EGALITE,

    /** No vote was cast: the battle is cancelled and both cards stay active. */
    ANNULATION
}