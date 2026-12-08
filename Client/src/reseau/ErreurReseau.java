package reseau;

/**
 * Error in the single format {@code ERROR|code|message}, received from the
 * server or created locally by the client (for example 422 when a forbidden
 * character is detected before sending).
 */
public class ErreurReseau {

    /** Code used for an argument rejected locally before sending. */
    public static final int CODE_CARACTERE_INTERDIT = 422;

    /** Error code, for example 422. */
    private final int code;

    /** Displayable message, for example "Carte non active". */
    private final String message;

    /**
     * Creates an error.
     *
     * @param code    error code
     * @param message displayable message
     */
    public ErreurReseau(int code, String message) {
        this.code = code;
        this.message = message;
    }

    /**
     * Returns the error code.
     *
     * @return the code
     */
    public int getCode() {
        return code;
    }

    /**
     * Returns the displayable message.
     *
     * @return the message
     */
    public String getMessage() {
        return message;
    }

    /**
     * Returns the error as "[code] message".
     *
     * @return the formatted error
     */
    @Override
    public String toString() {
        return "[" + code + "] " + message;
    }
}
