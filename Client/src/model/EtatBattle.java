package model;

/**
 * State of a battle (appendix D.3).
 * <p>
 * Only the server closes a battle; the client countdown is indicative.
 */
public enum EtatBattle {

    /** Battle open: connected users may still vote. */
    EN_COURS,

    /** Battle closed by the server timer; its outcome is known. */
    TERMINEE
}