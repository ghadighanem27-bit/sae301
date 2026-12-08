package controller;

import java.util.List;
import javafx.geometry.Insets;
import javafx.geometry.Pos;
import javafx.scene.Node;
import javafx.scene.Parent;
import javafx.scene.control.Button;
import javafx.scene.control.Label;
import javafx.scene.control.TextArea;
import javafx.scene.control.TextField;
import javafx.scene.control.TextFormatter;
import javafx.scene.layout.BorderPane;
import javafx.scene.layout.HBox;
import javafx.scene.layout.Priority;
import javafx.scene.layout.Region;
import javafx.scene.layout.VBox;
import model.Carte;
import model.ClientState;
import reseau.ErreurReseau;
import reseau.NetworkClient;
import reseau.NetworkListener;
import vue.BarreNavigation;
import vue.ValidateurSaisie;

/**
 * Card creation form (client.md section 4.7). It stays open when the server refuses
 * the card, so the user can correct it, and closes as soon as the server confirms.
 */
public class CreationCarteController implements NetworkListener {

    /** Width of the big buttons, in pixels. */
    private static final double LARGEUR_BOUTON = 200;

    /** Application used to change the screen. */
    private final ClientApplication application;

    /** Network layer shared by every screen. */
    private final NetworkClient networkClient;

    /** Shared state, source of the pseudo for the side menu and for the size estimate. */
    private final ClientState clientState;

    /** Root of the screen. */
    private BorderPane racine;

    /** Title of the card. */
    private TextField champTitre;

    /** City of the card. */
    private TextField champVille;

    /** Country of the card. */
    private TextField champPays;

    /** Description of the card: line breaks and separators are removed while typing. */
    private TextArea champDescription;

    /** Image URL (optional). */
    private TextField champImageUrl;

    /** Image credit, required if an image is given. */
    private TextField champCreditImage;

    /** Refusal sent back by the server, or local input error. */
    private Label labelErreur;

    /** Validates the form. */
    private Button boutonValider;

    /** Cancels the creation. */
    private Button boutonAnnuler;

    /** Small button of the image frame: checks the image fields only. */
    private Button boutonValiderImage;

    /**
     * Builds the screen and registers as a listener.
     *
     * @param application application used to change the screen
     * @param networkClient network layer
     * @param clientState shared state (needed by the side menu of the mockup)
     */
    public CreationCarteController(ClientApplication application, NetworkClient networkClient,
            ClientState clientState) {
        this.application = application;
        this.networkClient = networkClient;
        this.clientState = clientState;
        construireInterface();
        networkClient.ajouterEcouteur(this);
        racine.sceneProperty().addListener((obs, ancienne, nouvelle) -> {
            if (nouvelle == null) {
                networkClient.retirerEcouteur(this);
            }
        });
    }

    /**
     * Builds the view of the screen, as in creation_carte.png: side menu, header, then a
     * panel with the labelled fields, the image frame (credit, URL and small button)
     * and the Cancel and Validate buttons.
     */
    private void construireInterface() {
        BarreNavigation barre = new BarreNavigation(application, clientState, BarreNavigation.MES_CARTES);
        Label titre = new Label("Nouvelle carte");
        titre.getStyleClass().add("titre-ecran");
        Region espace = new Region();
        HBox.setHgrow(espace, Priority.ALWAYS);
        HBox entete = new HBox(12, titre, espace, barre.getBoutonPseudo());
        entete.setPadding(new Insets(16, 20, 16, 20));

        champTitre = new TextField();
        champTitre.setPromptText("Ex. Ma ville préférée");
        champVille = new TextField();
        champVille.setPromptText("Ex. Ville");
        champPays = new TextField();
        champPays.setPromptText("Pays");
        champDescription = new TextArea();
        champDescription.setPromptText("Décrivez la ville");
        champDescription.setWrapText(true);
        champDescription.setPrefRowCount(5);
        champDescription.setTextFormatter(new TextFormatter<String>(change -> {
            change.setText(change.getText().replace("|", "").replaceAll("\\p{Cntrl}", ""));
            return change;
        }));
        champCreditImage = new TextField();
        champCreditImage.setPromptText("Crédits");
        champImageUrl = new TextField();
        champImageUrl.setPromptText("URL de l'image [http(s)]");
        boutonValiderImage = new Button("Valider");
        boutonValiderImage.getStyleClass().add("bouton-primaire");
        boutonValiderImage.setOnAction(e -> onValiderImageClicked());
        labelErreur = new Label();
        labelErreur.getStyleClass().add("message-erreur");
        labelErreur.setWrapText(true);
        boutonValider = new Button("Valider");
        boutonValider.getStyleClass().add("bouton-primaire");
        boutonValider.setPrefWidth(LARGEUR_BOUTON);
        boutonValider.setOnAction(e -> onValiderCreationClicked());
        boutonAnnuler = new Button("Annuler");
        boutonAnnuler.getStyleClass().add("bouton-tertiaire");
        boutonAnnuler.setPrefWidth(LARGEUR_BOUTON);
        boutonAnnuler.setOnAction(e -> onAnnulerClicked());

        HBox boutonImage = new HBox(boutonValiderImage);
        boutonImage.setAlignment(Pos.CENTER_RIGHT);
        VBox cadreImage = new VBox(8, champCreditImage, champImageUrl, boutonImage);
        cadreImage.getStyleClass().add("panneau");
        HBox.setHgrow(cadreImage, Priority.ALWAYS);
        HBox basDeFormulaire = new HBox(20, cadreImage, boutonAnnuler, boutonValider);
        basDeFormulaire.setAlignment(Pos.BOTTOM_LEFT);

        VBox formulaire = new VBox(12, champAvecLabel("Titre", champTitre), champAvecLabel("Ville", champVille),
                champAvecLabel("Pays", champPays), champAvecLabel("Description", champDescription),
                labelErreur, basDeFormulaire);
        formulaire.getStyleClass().add("formulaire");
        VBox contenu = new VBox(formulaire);
        contenu.getStyleClass().add("zone-contenu");
        VBox.setVgrow(contenu, Priority.ALWAYS);

        racine = new BorderPane();
        racine.setLeft(barre.getMenuLateral());
        racine.setCenter(new VBox(entete, contenu));
    }

    /**
     * Puts a label above a field.
     *
     * @param libelle text of the label
     * @param champ field to label
     * @return the label and its field
     */
    private static VBox champAvecLabel(String libelle, Node champ) {
        return new VBox(4, new Label(libelle), champ);
    }

    /**
     * Returns the root of the screen.
     *
     * @return root node to display
     */
    public Parent getRacine() {
        return racine;
    }

    /**
     * Reads the fields and sends the creation if they are well formed.
     */
    private void onValiderCreationClicked() {
        if (!validerChampsSaisie()) {
            return;
        }
        labelErreur.setText("");
        boutonValider.setDisable(true);
        envoyerDemandeCreationAsync(champTitre.getText().trim(), champVille.getText().trim(),
                champPays.getText().trim(), champDescription.getText().trim(),
                champImageUrl.getText().trim(), champCreditImage.getText().trim());
    }

    /**
     * Checks the form of the fields (visual help, the server stays the only judge):
     * required fields, limits of RM-01, credit if and only if an image is given,
     * no separator nor control character, and an estimated serialized size of at most
     * 1023 UTF-8 bytes.
     *
     * @return {@code true} if the card can be sent
     */
    private boolean validerChampsSaisie() {
        String titre = champTitre.getText().trim();
        String ville = champVille.getText().trim();
        String pays = champPays.getText().trim();
        String description = champDescription.getText().trim();
        String imageUrl = champImageUrl.getText().trim();
        String credit = champCreditImage.getText().trim();
        List<String> erreurs = ValidateurSaisie.validerCarte(titre, ville, pays, description, imageUrl, credit);
        if (erreurs.isEmpty() && ValidateurSaisie.estimerTailleOctets(pseudoCourant(), titre, ville, pays,
                description, imageUrl, credit) > ValidateurSaisie.TAILLE_MAX_OCTETS) {
            erreurs = List.of("La carte est trop volumineuse (1023 octets maximum) : raccourcissez les textes");
        }
        labelErreur.setText(String.join("\n", erreurs));
        return erreurs.isEmpty();
    }

    /**
     * Sends the creation. The send itself never blocks: the network layer writes
     * through its own executor.
     *
     * @param titre title of the card
     * @param ville city of the card
     * @param pays country of the card
     * @param description description of the card
     * @param imageUrl image URL, empty if no image
     * @param creditImage image credit, empty if no image
     */
    private void envoyerDemandeCreationAsync(String titre, String ville, String pays, String description,
            String imageUrl, String creditImage) {
        networkClient.envoyerCreationCarte(titre, ville, pays, description, imageUrl, creditImage);
    }

    /**
     * Returns the pseudo of the current user.
     *
     * @return the pseudo, or an empty text if nobody is logged
     */
    private String pseudoCourant() {
        return clientState.getUtilisateurCourant() == null ? ""
                : clientState.getUtilisateurCourant().getPseudo();
    }

    /**
     * Checks the image fields only (URL starting with http or https, credit if and only
     * if there is an image, limits) and shows the first errors found. The other fields
     * are replaced by a valid dummy value so only the image can be reported.
     */
    private void onValiderImageClicked() {
        List<String> erreurs = ValidateurSaisie.validerCarte("x", "x", "x", "x",
                champImageUrl.getText().trim(), champCreditImage.getText().trim());
        labelErreur.setText(String.join("\n", erreurs));
    }

    /**
     * The server confirmed the card (OK_CARD): closes the form.
     *
     * @param carte card created, the answer to the request of this screen
     */
    @Override
    public void onCarteCreee(Carte carte) {
        networkClient.retirerEcouteur(this);
        application.revenirEcranPrecedent();
    }

    /**
     * Shows the refusal without closing the form.
     *
     * @param erreur error received or detected locally
     */
    @Override
    public void onErreurRecue(ErreurReseau erreur) {
        labelErreur.setText(erreur.getMessage());
        boutonValider.setDisable(false);
    }

    /**
     * Leaves the form for the previous screen.
     */
    private void onAnnulerClicked() {
        networkClient.retirerEcouteur(this);
        application.revenirEcranPrecedent();
    }
}