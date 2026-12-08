package vue;

import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * Form checks of the typed fields (client.md section 4.10).
 * These checks are only a visual help: the server stays the only judge.
 * The class depends neither on JavaFX nor on the network.
 */
public final class ValidateurSaisie {

    /** Minimum length of a pseudo. */
    private static final int PSEUDO_MIN = 3;

    /** Maximum length of a pseudo. */
    private static final int PSEUDO_MAX = 32;

    /** Minimum length of a password. */
    private static final int MOT_DE_PASSE_MIN = 8;

    /** Maximum length of a password. */
    private static final int MOT_DE_PASSE_MAX = 64;

    /** Maximum length of the title, the city and the country. */
    private static final int COURT_MAX = 60;

    /** Maximum length of the description. */
    private static final int DESCRIPTION_MAX = 400;

    /** Maximum length of the image URL. */
    private static final int IMAGE_URL_MAX = 200;

    /** Maximum length of the image credit. */
    private static final int CREDIT_MAX = 100;

    /** Safety margin added to the estimated size, in bytes. */
    private static final int MARGE_OCTETS = 30;

    /** Maximum size of a serialized action, in bytes (RM-01). */
    public static final int TAILLE_MAX_OCTETS = 1023;

    /** Utility class: no instance. */
    private ValidateurSaisie() {
    }

    /**
     * Checks a pseudo: 3 to 32 characters among letters, digits, underscore, dot and dash.
     *
     * @param pseudo pseudo to check
     * @return {@code true} if the pseudo is well formed
     */
    public static boolean validerPseudo(String pseudo) {
        if (pseudo == null || pseudo.length() < PSEUDO_MIN || pseudo.length() > PSEUDO_MAX) {
            return false;
        }
        for (char c : pseudo.toCharArray()) {
            boolean autorise = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')
                    || (c >= '0' && c <= '9') || c == '_' || c == '.' || c == '-';
            if (!autorise) {
                return false;
            }
        }
        return true;
    }

    /**
     * Checks a password: 8 to 64 characters, without separator nor control character.
     *
     * @param motDePasse password to check
     * @return {@code true} if the password is well formed
     */
    public static boolean validerMotDePasse(String motDePasse) {
        if (motDePasse == null) {
            return false;
        }
        int longueur = motDePasse.codePointCount(0, motDePasse.length());
        return longueur >= MOT_DE_PASSE_MIN && longueur <= MOT_DE_PASSE_MAX
                && !contientCaractereInterdit(motDePasse);
    }

    /**
     * Tells whether a text contains the protocol separator or a control character.
     *
     * @param texte text to check
     * @return {@code true} if the text contains a forbidden character
     */
    public static boolean contientCaractereInterdit(String texte) {
        if (texte == null) {
            return false;
        }
        for (char c : texte.toCharArray()) {
            if (c == '|' || Character.isISOControl(c)) {
                return true;
            }
        }
        return false;
    }

    /**
     * Checks the fields of a card (RM-01).
     *
     * @param titre title of the card
     * @param ville city of the card
     * @param pays country of the card
     * @param description description of the card
     * @param imageUrl image URL, empty or {@code null} if no image
     * @param creditImage image credit, empty or {@code null} if no image
     * @return the list of input errors, empty if the input is correct
     */
    public static List<String> validerCarte(String titre, String ville, String pays,
            String description, String imageUrl, String creditImage) {
        List<String> erreurs = new ArrayList<>();
        verifierChamp(erreurs, "Titre", titre, COURT_MAX, true);
        verifierChamp(erreurs, "Ville", ville, COURT_MAX, true);
        verifierChamp(erreurs, "Pays", pays, COURT_MAX, true);
        verifierChamp(erreurs, "Description", description, DESCRIPTION_MAX, true);
        verifierChamp(erreurs, "URL de l'image", imageUrl, IMAGE_URL_MAX, false);
        verifierChamp(erreurs, "Crédit de l'image", creditImage, CREDIT_MAX, false);
        boolean image = !estVide(imageUrl);
        if (image && !imageUrl.trim().startsWith("http://") && !imageUrl.trim().startsWith("https://")) {
            erreurs.add("L'URL de l'image doit commencer par http:// ou https://");
        }
        if (image && estVide(creditImage)) {
            erreurs.add("Le crédit de l'image est obligatoire");
        }
        if (!image && !estVide(creditImage)) {
            erreurs.add("Le crédit de l'image est interdit sans image");
        }
        return erreurs;
    }

    /**
     * Checks one field and adds the errors found.
     *
     * @param erreurs list receiving the errors
     * @param nom name of the field, used in the messages
     * @param valeur value of the field
     * @param max maximum length in characters
     * @param obligatoire whether the field must not be empty
     */
    private static void verifierChamp(List<String> erreurs, String nom, String valeur,
            int max, boolean obligatoire) {
        if (estVide(valeur)) {
            if (obligatoire) {
                erreurs.add(nom + " obligatoire");
            }
            return;
        }
        if (valeur.codePointCount(0, valeur.length()) > max) {
            erreurs.add(nom + " : " + max + " caractères maximum");
        }
        if (contientCaractereInterdit(valeur)) {
            erreurs.add(nom + " : caractère interdit");
        }
    }

    /**
     * Tells whether a value is missing or only made of spaces.
     *
     * @param valeur value to check
     * @return {@code true} if the value is null, empty or blank
     */
    private static boolean estVide(String valeur) {
        return valeur == null || valeur.trim().isEmpty();
    }

    /**
     * Estimates the size of the serialized creation action, in UTF-8 bytes,
     * with a safety margin of 30 bytes (the card id is not known yet).
     *
     * @param pseudo pseudo of the author
     * @param titre title of the card
     * @param ville city of the card
     * @param pays country of the card
     * @param description description of the card
     * @param imageUrl image URL, or {@code null}
     * @param creditImage image credit, or {@code null}
     * @return the estimated size in bytes
     */
    public static int estimerTailleOctets(String pseudo, String titre, String ville, String pays,
            String description, String imageUrl, String creditImage) {
        String action = String.join("|", "CREATE_CARTE", valeur(pseudo), "", valeur(titre),
                valeur(ville), valeur(pays), valeur(description), valeur(imageUrl), valeur(creditImage));
        return action.getBytes(StandardCharsets.UTF_8).length + MARGE_OCTETS;
    }

    /**
     * Replaces a missing value by an empty text.
     *
     * @param texte text or {@code null}
     * @return the text, or an empty text
     */
    private static String valeur(String texte) {
        return texte == null ? "" : texte;
    }
}