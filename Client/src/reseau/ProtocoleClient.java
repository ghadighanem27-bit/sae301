package reseau;

import java.util.Arrays;
import model.ActionCarte;
import model.Battle;
import model.Carte;
import model.EtatBattle;
import model.Recommandation;
import model.StatutCarte;
import model.TypeAction;
import model.TypeFin;
import model.Utilisateur;

/**
 * Encoding and decoding of the application protocol (socket.md sections 2 and 3).
 * <p>
 * One message is one line; fields are separated by {@code |} without escaping,
 * so {@code |} and control characters are forbidden inside a field (RM-01).
 * This class has no socket and no JavaFX code: it is tested on its own.
 * Every conversion method throws {@link IllegalArgumentException} on a
 * malformed message, which {@code NetworkClient} catches.
 */
public class ProtocoleClient {

    /** Field separator. */
    public static final String SEPARATEUR = "|";

    // Requests sent by the client (socket.md section 3.1).
    /** Account creation. */
    public static final String REGISTER = "REGISTER";
    /** Login. */
    public static final String LOGIN = "LOGIN";
    /** Context restoration. */
    public static final String GET_CONTEXT = "GET_CONTEXT";
    /** List of the cards. */
    public static final String LIST_CARDS = "LIST_CARDS";
    /** List of the users. */
    public static final String LIST_USERS = "LIST_USERS";
    /** Card creation. */
    public static final String CREATE_CARD = "CREATE_CARD";
    /** Recommendation. */
    public static final String RECOMMEND = "RECOMMEND";
    /** Repudiation. */
    public static final String REPUDIATE = "REPUDIATE";
    /** Battle start. */
    public static final String START_BATTLE = "START_BATTLE";
    /** Vote in a battle. */
    public static final String VOTE_BATTLE = "VOTE_BATTLE";
    /** Legitimation request. */
    public static final String LEGITIMATE = "LEGITIMATE";
    /** Claim. */
    public static final String CLAIM = "CLAIM";
    /** Authentication. */
    public static final String AUTHENTICATE = "AUTHENTICATE";
    /** Card deactivation. */
    public static final String DEACTIVATE = "DEACTIVATE";
    /** Card reactivation. */
    public static final String ACTIVATE = "ACTIVATE";

    // Answers and pushed messages of the server (socket.md sections 3.1 and 3.2).
    /** Account created. */
    public static final String OK_REGISTER = "OK_REGISTER";
    /** Login accepted. */
    public static final String OK_LOGIN = "OK_LOGIN";
    /** Card created by this client. */
    public static final String OK_CARD = "OK_CARD";
    /** Recommendation accepted. */
    public static final String OK_RECOMMEND = "OK_RECOMMEND";
    /** Repudiation accepted. */
    public static final String OK_REPUDIATE = "OK_REPUDIATE";
    /** Battle started by this client. */
    public static final String OK_BATTLE = "OK_BATTLE";
    /** Vote accepted. */
    public static final String OK_VOTE = "OK_VOTE";
    /** Legitimation accepted. */
    public static final String OK_LEGITIMATE = "OK_LEGITIMATE";
    /** Claim accepted. */
    public static final String OK_CLAIM = "OK_CLAIM";
    /** Authentication accepted. */
    public static final String OK_AUTHENTICATE = "OK_AUTHENTICATE";
    /** Deactivation accepted. */
    public static final String OK_DEACTIVATE = "OK_DEACTIVATE";
    /** Reactivation accepted. */
    public static final String OK_ACTIVATE = "OK_ACTIVATE";
    /** Pushed card. */
    public static final String CARD = "CARD";
    /** Pushed user. */
    public static final String USER = "USER";
    /** Pushed recommendation. */
    public static final String REC = "REC";
    /** Pushed battle. */
    public static final String BATTLE = "BATTLE";
    /** Vote already cast, sent during the context restoration. */
    public static final String VOTE = "VOTE";
    /** Pushed card action. */
    public static final String ACTION = "ACTION";
    /** End of the context. */
    public static final String CONTEXT_END = "CONTEXT_END";
    /** Server shutdown. */
    public static final String SERVER_SHUTDOWN = "SERVER_SHUTDOWN";
    /** Refusal. */
    public static final String ERROR = "ERROR";

    /** Number of fields of a card after the command (OK_CARD and CARD). */
    private static final int NB_CHAMPS_CARTE = 12;

    /** Number of fields of a BATTLE message after the command. */
    private static final int NB_CHAMPS_BATTLE = 11;

    /**
     * Builds the line {@code COMMAND|arg1|arg2}, without end of line.
     * A {@code null} argument is sent as an empty field.
     *
     * @param commande  command of the request
     * @param arguments arguments of the request
     * @return the encoded line
     * @throws IllegalArgumentException if the command or an argument contains
     *                                  {@code |} or a control character
     */
    public String encoder(String commande, String... arguments) {
        if (commande == null || commande.isEmpty() || contientCaractereInterdit(commande)) {
            throw new IllegalArgumentException("Commande invalide");
        }
        StringBuilder ligne = new StringBuilder(commande);
        for (String argument : arguments) {
            String champ = argument == null ? "" : argument;
            if (contientCaractereInterdit(champ)) {
                throw new IllegalArgumentException("Caractère interdit");
            }
            ligne.append(SEPARATEUR).append(champ);
        }
        return ligne.toString();
    }

    /**
     * Splits a received line into its command and its arguments.
     * A trailing carriage return is ignored; empty fields are kept.
     *
     * @param ligne line received from the server, without its {@code \n}
     * @return the decoded message
     * @throws IllegalArgumentException if the line is {@code null} or has no command
     */
    public MessageServeur decoder(String ligne) {
        if (ligne == null) {
            throw new IllegalArgumentException("Message vide");
        }
        String contenu = ligne.endsWith("\r") ? ligne.substring(0, ligne.length() - 1) : ligne;
        String[] champs = contenu.split("\\|", -1);
        if (champs[0].isEmpty()) {
            throw new IllegalArgumentException("Message sans commande : '" + ligne + "'");
        }
        return new MessageServeur(champs[0], Arrays.asList(champs).subList(1, champs.length));
    }

    /**
     * Converts OK_LOGIN ({@code pseudo|valeur}, the user is connected)
     * or USER ({@code pseudo|valeur|connecte}).
     *
     * @param message decoded message
     * @return the user
     */
    public Utilisateur versUtilisateur(MessageServeur message) {
        if (OK_LOGIN.equals(message.getCommande())) {
            verifierNbArguments(message, 2);
            return new Utilisateur(message.getArgument(0), message.getEntier(1), true);
        }
        verifierCommande(message, USER);
        verifierNbArguments(message, 3);
        return new Utilisateur(message.getArgument(0), message.getEntier(1),
                versBooleen(message.getArgument(2)));
    }

    /**
     * Converts OK_CARD or CARD. An empty image URL or credit becomes {@code null}.
     *
     * @param message decoded message
     * @return the card
     */
    public Carte versCarte(MessageServeur message) {
        verifierCommande(message, OK_CARD, CARD);
        verifierNbArguments(message, NB_CHAMPS_CARTE);
        return new Carte(message.getEntier(0), message.getArgument(1), message.getArgument(2),
                message.getArgument(3), message.getArgument(4), videVersNull(message.getArgument(5)),
                videVersNull(message.getArgument(6)), message.getArgument(7), message.getArgument(8),
                versEnum(StatutCarte.class, message.getArgument(9)), message.getEntier(10),
                versBooleen(message.getArgument(11)));
    }

    /**
     * Converts OK_BATTLE ({@code id|carteA|carteB|temps}, the creator is the current user)
     * or BATTLE ({@code id|carteA|carteB|createur|votesA|votesB|temps|etat|gagnant|typeFin|idPrecedente}).
     *
     * @param message       decoded message
     * @param pseudoCourant pseudo of the connected user
     * @return the battle
     */
    public Battle versBattle(MessageServeur message, String pseudoCourant) {
        if (OK_BATTLE.equals(message.getCommande())) {
            verifierNbArguments(message, 4);
            return new Battle(message.getEntier(0), message.getEntier(1), message.getEntier(2),
                    pseudoCourant, message.getEntier(3));
        }
        verifierCommande(message, BATTLE);
        verifierNbArguments(message, NB_CHAMPS_BATTLE);
        Battle battle = new Battle(message.getEntier(0), message.getEntier(1), message.getEntier(2),
                message.getArgument(3), message.getEntier(6), entierOptionnel(message, 10));
        String typeFin = message.getArgument(9);
        battle.mettreAJour(message.getEntier(4), message.getEntier(5), message.getEntier(6),
                versEnum(EtatBattle.class, message.getArgument(7)),
                typeFin.isEmpty() ? null : versEnum(TypeFin.class, typeFin),
                entierOptionnel(message, 8));
        return battle;
    }

    /**
     * Converts OK_VOTE ({@code idBattle|votesA|votesB}).
     *
     * @param message decoded message
     * @return the vote result
     */
    public ResultatVote versVote(MessageServeur message) {
        verifierCommande(message, OK_VOTE);
        verifierNbArguments(message, 3);
        return new ResultatVote(message.getEntier(0), message.getEntier(1), message.getEntier(2));
    }

    /**
     * Converts OK_RECOMMEND, OK_REPUDIATE ({@code idCarte|nouvelleValeur}, the author
     * is the current user) or REC ({@code pseudo|idCarte|active}).
     *
     * @param message       decoded message
     * @param pseudoCourant pseudo of the connected user
     * @return the recommendation
     */
    public Recommandation versRecommandation(MessageServeur message, String pseudoCourant) {
        String commande = message.getCommande();
        if (OK_RECOMMEND.equals(commande) || OK_REPUDIATE.equals(commande)) {
            verifierNbArguments(message, 2);
            return new Recommandation(pseudoCourant, message.getEntier(0), OK_RECOMMEND.equals(commande));
        }
        verifierCommande(message, REC);
        verifierNbArguments(message, 3);
        return new Recommandation(message.getArgument(0), message.getEntier(1),
                versBooleen(message.getArgument(2)));
    }

    /**
     * Returns the new value of the card sent with OK_RECOMMEND or OK_REPUDIATE.
     *
     * @param message decoded message
     * @return the new number of recommendations, or {@code null} for any other command
     */
    public Integer versNouvelleValeur(MessageServeur message) {
        String commande = message.getCommande();
        if (OK_RECOMMEND.equals(commande) || OK_REPUDIATE.equals(commande)) {
            verifierNbArguments(message, 2);
            return message.getEntier(1);
        }
        return null;
    }

    /**
     * Converts OK_LEGITIMATE ({@code idCarte}), OK_CLAIM ({@code idCarte|nouveauProprietaire}),
     * OK_AUTHENTICATE ({@code idCarte|sceau}) or ACTION ({@code type|pseudo|idCarte}).
     *
     * @param message       decoded message
     * @param pseudoCourant pseudo of the connected user
     * @return the accepted action
     */
    public ActionCarte versActionCarte(MessageServeur message, String pseudoCourant) {
        switch (message.getCommande()) {
            case OK_LEGITIMATE:
                verifierNbArguments(message, 1);
                return new ActionCarte(pseudoCourant, message.getEntier(0), TypeAction.LEGITIMATION);
            case OK_CLAIM:
                verifierNbArguments(message, 2);
                return new ActionCarte(message.getArgument(1), message.getEntier(0), TypeAction.REVENDICATION);
            case OK_AUTHENTICATE:
                verifierNbArguments(message, 2);
                return new ActionCarte(pseudoCourant, message.getEntier(0), TypeAction.AUTHENTIFICATION,
                        videVersNull(message.getArgument(1)));
            case ACTION:
                verifierNbArguments(message, 3);
                return new ActionCarte(message.getArgument(1), message.getEntier(2),
                        versEnum(TypeAction.class, message.getArgument(0)));
            default:
                throw new IllegalArgumentException("Action de carte attendue : " + message);
        }
    }

    /**
     * Converts ERROR ({@code code|message}).
     *
     * @param message decoded message
     * @return the error
     */
    public ErreurReseau versErreur(MessageServeur message) {
        verifierCommande(message, ERROR);
        verifierNbArguments(message, 2);
        return new ErreurReseau(message.getEntier(0), message.getArgument(1));
    }

    /**
     * Tells whether a text contains {@code |} or a control character,
     * both forbidden in a field because there is no escaping.
     *
     * @param texte text to check, may be {@code null}
     * @return {@code true} if the text cannot be sent as a field
     */
    public static boolean contientCaractereInterdit(String texte) {
        if (texte == null) {
            return false;
        }
        for (int i = 0; i < texte.length(); i++) {
            char c = texte.charAt(i);
            if (c == '|' || Character.isISOControl(c)) {
                return true;
            }
        }
        return false;
    }

    /**
     * Checks that the message has one of the expected commands.
     *
     * @param message   decoded message
     * @param commandes accepted commands
     */
    private static void verifierCommande(MessageServeur message, String... commandes) {
        for (String commande : commandes) {
            if (commande.equals(message.getCommande())) {
                return;
            }
        }
        throw new IllegalArgumentException("Commande inattendue : " + message.getCommande());
    }

    /**
     * Checks the exact number of arguments of a message.
     *
     * @param message decoded message
     * @param attendu expected number of arguments
     */
    private static void verifierNbArguments(MessageServeur message, int attendu) {
        if (message.getNbArguments() != attendu) {
            throw new IllegalArgumentException(message.getCommande() + " : " + attendu
                    + " arguments attendus, " + message.getNbArguments() + " reçus");
        }
    }

    /**
     * Converts a boolean field: "true" or "1", "false" or "0".
     *
     * @param valeur field value
     * @return the boolean
     */
    private static boolean versBooleen(String valeur) {
        switch (valeur) {
            case "true":
            case "1":
                return true;
            case "false":
            case "0":
                return false;
            default:
                throw new IllegalArgumentException("Booléen attendu : '" + valeur + "'");
        }
    }

    /**
     * Converts a field to a value of an enumeration.
     *
     * @param type   class of the enumeration
     * @param valeur field value, exactly the constant name
     * @param <E>    type of the enumeration
     * @return the constant
     */
    private static <E extends Enum<E>> E versEnum(Class<E> type, String valeur) {
        try {
            return Enum.valueOf(type, valeur);
        } catch (IllegalArgumentException e) {
            throw new IllegalArgumentException(type.getSimpleName() + " inconnu : '" + valeur + "'", e);
        }
    }

    /**
     * Reads an optional integer field: empty means {@code null}.
     *
     * @param message decoded message
     * @param index   position of the argument
     * @return the integer, or {@code null} if the field is empty
     */
    private static Integer entierOptionnel(MessageServeur message, int index) {
        return message.getArgument(index).isEmpty() ? null : message.getEntier(index);
    }

    /**
     * Converts an empty field to {@code null}.
     *
     * @param valeur field value
     * @return the value, or {@code null} if it is empty
     */
    private static String videVersNull(String valeur) {
        return valeur.isEmpty() ? null : valeur;
    }
}
