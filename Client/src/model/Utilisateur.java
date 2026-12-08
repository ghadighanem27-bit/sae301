package model;

import java.util.Objects;

/**
 * User of the platform, as sent by the server in OK_LOGIN and USER messages.
 * <p>
 * The user is identified by his pseudo. The value is computed by the server
 * (RM-13); the client only displays it.
 */
public class Utilisateur {

    /** Unique pseudo, also the displayed name. */
    private final String pseudo;

    /** Value of the user, computed by the server. */
    private int valeur;

    /** Whether the user is currently connected. */
    private boolean connecte;

    /**
     * Creates a user known only by his pseudo: value 0, not connected.
     *
     * @param pseudo pseudo of the user
     */
    public Utilisateur(String pseudo) {
        this(pseudo, 0, false);
    }

    /**
     * Creates a user from the data sent by the server.
     *
     * @param pseudo   pseudo of the user
     * @param valeur   value of the user
     * @param connecte whether the user is connected
     */
    public Utilisateur(String pseudo, int valeur, boolean connecte) {
        this.pseudo = pseudo;
        this.valeur = valeur;
        this.connecte = connecte;
    }

    /**
     * Replaces the value and the connection state with the values received from the server.
     *
     * @param valeur   new value of the user
     * @param connecte new connection state
     */
    public void mettreAJour(int valeur, boolean connecte) {
        this.valeur = valeur;
        this.connecte = connecte;
    }

    /**
     * Returns the pseudo of the user.
     *
     * @return the pseudo
     */
    public String getPseudo() {
        return pseudo;
    }

    /**
     * Returns the value of the user.
     *
     * @return the value
     */
    public int getValeur() {
        return valeur;
    }

    /**
     * Tells whether the user is connected.
     *
     * @return {@code true} if the user is connected
     */
    public boolean isConnecte() {
        return connecte;
    }

    /**
     * Two users are equal when they have the same pseudo.
     *
     * @param o the object to compare with
     * @return {@code true} if {@code o} is a user with the same pseudo
     */
    @Override
    public boolean equals(Object o) {
        if (this == o) {
            return true;
        }
        if (!(o instanceof Utilisateur)) {
            return false;
        }
        return Objects.equals(pseudo, ((Utilisateur) o).pseudo);
    }

    /**
     * Hash code consistent with {@link #equals}: based on the pseudo only.
     *
     * @return the hash code
     */
    @Override
    public int hashCode() {
        return Objects.hashCode(pseudo);
    }

    /**
     * Returns a short text describing the user, for debugging.
     *
     * @return a description of the user
     */
    @Override
    public String toString() {
        return "Utilisateur{pseudo='" + pseudo + "', valeur=" + valeur + ", connecte=" + connecte + "}";
    }
}
