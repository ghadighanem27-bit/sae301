package reseau;

import java.util.List;

/**
 * Transfer object: one line received from the server, split into its command
 * and its arguments (socket.md section 2).
 */
public class MessageServeur {

    /** Command, first field of the line (for example "CARD"). */
    private final String commande;

    /** Remaining fields, in order. Empty fields are kept as empty strings. */
    private final List<String> arguments;

    /**
     * Creates a message.
     *
     * @param commande  command of the message
     * @param arguments arguments of the message
     */
    public MessageServeur(String commande, List<String> arguments) {
        this.commande = commande;
        this.arguments = List.copyOf(arguments);
    }

    /**
     * Returns the command.
     *
     * @return the command
     */
    public String getCommande() {
        return commande;
    }

    /**
     * Returns the arguments, as an unmodifiable list.
     *
     * @return the arguments
     */
    public List<String> getArguments() {
        return arguments;
    }

    /**
     * Returns the number of arguments.
     *
     * @return the number of arguments
     */
    public int getNbArguments() {
        return arguments.size();
    }

    /**
     * Returns one argument.
     *
     * @param index position of the argument, from 0
     * @return the argument
     * @throws IllegalArgumentException if the argument does not exist
     */
    public String getArgument(int index) {
        if (index < 0 || index >= arguments.size()) {
            throw new IllegalArgumentException("Argument " + index + " absent dans " + commande);
        }
        return arguments.get(index);
    }

    /**
     * Returns one argument as an integer.
     *
     * @param index position of the argument, from 0
     * @return the integer value
     * @throws IllegalArgumentException if the argument is absent or not an integer
     */
    public int getEntier(int index) {
        String valeur = getArgument(index);
        try {
            return Integer.parseInt(valeur);
        } catch (NumberFormatException e) {
            throw new IllegalArgumentException("Entier attendu dans " + commande + " : '" + valeur + "'", e);
        }
    }

    /**
     * Returns the message as it was received, for debugging.
     *
     * @return the line without its end of line
     */
    @Override
    public String toString() {
        return arguments.isEmpty() ? commande : commande + "|" + String.join("|", arguments);
    }
}
