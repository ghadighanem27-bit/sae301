package vue;

import java.util.Optional;
import javafx.scene.control.Alert;
import javafx.scene.control.Button;
import javafx.scene.control.ButtonBar;
import javafx.scene.control.ButtonType;
import javafx.scene.control.DialogPane;
import reseau.ErreurReseau;

/**
 * Displays refusals, errors, information and confirmations in one place, with
 * the look of the graphic charter (client.md section 4.9).
 * <p>
 * Errors and information are non-blocking: the dialog is shown and the
 * application keeps running. Only the confirmation waits for the user's answer.
 */
public final class AlerteUtil {

    /** Location of the stylesheet, to add to every Scene. */
    public static final String FEUILLE_DE_STYLE =
            AlerteUtil.class.getResource("/vue/styles.css").toExternalForm();

    /**
     * Not instantiable: static methods only.
     */
    private AlerteUtil() {
    }

    /**
     * Shows a non-blocking error popup: the message, then the code as metadata.
     *
     * @param erreur the error received or detected locally
     */
    public static void afficherErreur(ErreurReseau erreur) {
        Alert alerte = creer(Alert.AlertType.NONE, "Erreur", erreur.getMessage(),
                "Code " + erreur.getCode(), ButtonType.OK);
        alerte.getDialogPane().getStyleClass().add("dialog-erreur");
        styliserBouton(alerte, ButtonType.OK, "bouton-tertiaire");
        alerte.show();
    }

    /**
     * Shows a non-blocking information popup.
     *
     * @param message text to display
     */
    public static void afficherInfo(String message) {
        Alert alerte = creer(Alert.AlertType.NONE, "Information", message, null, ButtonType.OK);
        styliserBouton(alerte, ButtonType.OK, "bouton-primaire");
        alerte.show();
    }

    /**
     * Shows a modal confirmation (claim, authentication, logout) and waits for the answer.
     * The action button is Secondary for a logout, Primary otherwise, as in the charter.
     *
     * @param titre   title of the dialog, also the label of the action button
     * @param message question asked to the user
     * @return {@code true} if the user confirmed
     */
    public static boolean afficherConfirmation(String titre, String message) {
        ButtonType action = new ButtonType(titre.toUpperCase(), ButtonBar.ButtonData.OK_DONE);
        ButtonType annuler = new ButtonType("ANNULER", ButtonBar.ButtonData.CANCEL_CLOSE);
        Alert alerte = creer(Alert.AlertType.NONE, titre, message, null, annuler, action);
        boolean forte = titre.toLowerCase().contains("déconnex");
        styliserBouton(alerte, action, forte ? "bouton-secondaire" : "bouton-primaire");
        styliserBouton(alerte, annuler, "bouton-tertiaire");
        Optional<ButtonType> reponse = alerte.showAndWait();
        return reponse.isPresent() && reponse.get() == action;
    }

    /**
     * Builds a dialog with the stylesheet and without the default icon.
     *
     * @param type     kind of alert
     * @param titre    window title
     * @param message  main text
     * @param detail   metadata shown under the text, or {@code null}
     * @param boutons  buttons of the dialog
     * @return the dialog, not shown yet
     */
    private static Alert creer(Alert.AlertType type, String titre, String message, String detail,
                               ButtonType... boutons) {
        Alert alerte = new Alert(type, detail == null ? message : message + "\n\n" + detail, boutons);
        alerte.setTitle(titre);
        alerte.setHeaderText(null);
        alerte.setGraphic(null);
        DialogPane panneau = alerte.getDialogPane();
        panneau.getStylesheets().add(FEUILLE_DE_STYLE);
        return alerte;
    }

    /**
     * Applies a charter button style to one button of a dialog.
     *
     * @param alerte     the dialog
     * @param type       the button to style
     * @param classeCss  CSS class of the charter
     */
    private static void styliserBouton(Alert alerte, ButtonType type, String classeCss) {
        Button bouton = (Button) alerte.getDialogPane().lookupButton(type);
        bouton.getStyleClass().add(classeCss);
    }
}
