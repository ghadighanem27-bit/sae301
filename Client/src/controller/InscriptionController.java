package controller;

import javafx.concurrent.Task;
import javafx.geometry.Insets;
import javafx.geometry.Pos;
import javafx.scene.Node;
import javafx.scene.Parent;
import javafx.scene.control.Button;
import javafx.scene.control.Hyperlink;
import javafx.scene.control.Label;
import javafx.scene.control.PasswordField;
import javafx.scene.control.TextField;
import javafx.scene.layout.HBox;
import javafx.scene.layout.Priority;
import javafx.scene.layout.Region;
import javafx.scene.layout.StackPane;
import javafx.scene.layout.VBox;
import reseau.ErreurReseau;
import reseau.NetworkClient;
import reseau.NetworkListener;
import vue.Logo;
import vue.ValidateurSaisie;

/**
 * Registration screen (client.md section 4.3). It checks the form of the fields
 * before sending; the uniqueness of the pseudo is checked by the server.
 */
public class InscriptionController implements NetworkListener {

    /** Default port of the server. */
    private static final String PORT_PAR_DEFAUT = "8000";

    /** Width of the form, in pixels. */
    private static final double LARGEUR_FORMULAIRE = 420;

    /** Width of the port field, in pixels. */
    private static final double LARGEUR_PORT = 110;

    /** Application used to change the screen. */
    private final ClientApplication application;

    /** Network layer shared by every screen. */
    private final NetworkClient networkClient;

    /** Root of the screen. */
    private StackPane racine;

    /** Server IP address. */
    private TextField champAdresseIp;

    /** Server port. */
    private TextField champPort;

    /** Wanted pseudo. */
    private TextField champPseudo;

    /** Password. */
    private PasswordField champMotDePasse;

    /** Confirmation of the password. */
    private PasswordField champConfirmation;

    /** Error message (for example pseudo already used). */
    private Label labelErreur;

    /** Starts the registration. */
    private Button boutonInscrire;

    /**
     * Builds the screen and registers as a listener.
     *
     * @param application application used to change the screen
     * @param networkClient network layer
     */
    public InscriptionController(ClientApplication application, NetworkClient networkClient) {
        this.application = application;
        this.networkClient = networkClient;
        construireInterface();
        networkClient.ajouterEcouteur(this);
    }

    /**
     * Builds the view of the screen, as in page_inscription.png: logo, name of the
     * application, labelled fields, a full-width button. The address and the port
     * of client.md section 4.3 are kept on one line above the pseudo, as on the login
     * screen, and a link goes back to the login screen.
     */
    private void construireInterface() {
        Label titre = new Label("CityMatch");
        titre.getStyleClass().add("titre-ecran");
        champAdresseIp = new TextField();
        champAdresseIp.setPromptText("ex. 127.0.0.1");
        champPort = new TextField(PORT_PAR_DEFAUT);
        champPort.setPromptText("8000");
        champPort.setPrefWidth(LARGEUR_PORT);
        champPseudo = new TextField();
        champPseudo.setPromptText("Votre pseudo");
        champMotDePasse = new PasswordField();
        champMotDePasse.setPromptText("Votre mot de passe");
        champConfirmation = new PasswordField();
        champConfirmation.setPromptText("Votre mot de passe");
        labelErreur = new Label();
        labelErreur.getStyleClass().add("message-erreur");
        boutonInscrire = new Button("Inscription");
        boutonInscrire.getStyleClass().add("bouton-primaire");
        boutonInscrire.setMaxWidth(Double.MAX_VALUE);
        boutonInscrire.setDefaultButton(true);
        boutonInscrire.setOnAction(e -> onInscrireClicked());
        Hyperlink lienRetour = new Hyperlink("Retour à la connexion");
        lienRetour.setMaxWidth(Double.MAX_VALUE);
        lienRetour.setAlignment(Pos.CENTER);
        lienRetour.setOnAction(e -> onRetourConnexionClicked());

        VBox adresse = champAvecLabel("Adresse IP du serveur", champAdresseIp);
        HBox.setHgrow(adresse, Priority.ALWAYS);
        HBox ligneAdresse = new HBox(12, adresse, champAvecLabel("Port", champPort));
        VBox formulaire = new VBox(12, logo(), titre, ligneAdresse,
                champAvecLabel("Pseudo", champPseudo), champAvecLabel("Mot de passe", champMotDePasse),
                champAvecLabel("Confirmer votre mot de passe", champConfirmation),
                labelErreur, boutonInscrire, lienRetour);
        formulaire.getStyleClass().add("formulaire");
        formulaire.setPadding(new Insets(24));
        formulaire.setMaxWidth(LARGEUR_FORMULAIRE);
        formulaire.setMaxHeight(Region.USE_PREF_SIZE);
        formulaire.setAlignment(Pos.CENTER_LEFT);
        racine = new StackPane(formulaire);
    }

    /**
     * Builds the logo shown at the top of the form.
     *
     * @return the logo, centered in its box
     */
    private static Node logo() {
        HBox boite = new HBox(Logo.creer(180));
        boite.setAlignment(Pos.CENTER);
        return boite;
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
     * Reads the fields and starts the registration if they are well formed.
     */
    private void onInscrireClicked() {
        if (!validerChampsInscription()) {
            return;
        }
        labelErreur.setText("");
        lancerInscriptionAsync(champAdresseIp.getText().trim(), lirePort(),
                champPseudo.getText().trim(), champMotDePasse.getText());
    }

    /**
     * Checks the form of the fields: no empty field, password equal to its
     * confirmation, pseudo pattern and password length (RM-07), no separator nor
     * control character. Shows the first problem found in the error label.
     *
     * @return {@code true} if the fields can be sent
     */
    private boolean validerChampsInscription() {
        String ip = champAdresseIp.getText().trim();
        String pseudo = champPseudo.getText().trim();
        String motDePasse = champMotDePasse.getText();
        String erreur = null;
        if (ip.isEmpty() || pseudo.isEmpty() || motDePasse.isEmpty()) {
            erreur = "Tous les champs sont obligatoires";
        } else if (lirePort() < 0) {
            erreur = "Le port doit être un nombre";
        } else if (ValidateurSaisie.contientCaractereInterdit(ip)) {
            erreur = "Caractère interdit dans l'adresse";
        } else if (!ValidateurSaisie.validerPseudo(pseudo)) {
            erreur = "Pseudo : 3 à 32 caractères parmi lettres, chiffres, _ . -";
        } else if (!ValidateurSaisie.validerMotDePasse(motDePasse)) {
            erreur = "Mot de passe : 8 à 64 caractères, sans | ni caractère de contrôle";
        } else if (!motDePasse.equals(champConfirmation.getText())) {
            erreur = "Le mot de passe et sa confirmation sont différents";
        }
        labelErreur.setText(erreur == null ? "" : erreur);
        return erreur == null;
    }

    /**
     * Reads the port field.
     *
     * @return the port, or -1 if the field is not numeric
     */
    private int lirePort() {
        String texte = champPort.getText().trim();
        if (!texte.matches("\\d+")) {
            return -1;
        }
        try {
            return Integer.parseInt(texte);
        } catch (NumberFormatException e) {
            return -1;
        }
    }

    /**
     * Connects then sends the registration in a background task.
     *
     * @param ip server address
     * @param port server port
     * @param pseudo wanted pseudo
     * @param motDePasse wanted password
     */
    private void lancerInscriptionAsync(String ip, int port, String pseudo, String motDePasse) {
        boutonInscrire.setDisable(true);
        Task<Boolean> tache = new Task<>() {
            @Override
            protected Boolean call() {
                boolean connecte = networkClient.connecter(ip, port);
                if (connecte) {
                    networkClient.envoyerInscription(pseudo, motDePasse);
                }
                return connecte;
            }
        };
        tache.setOnSucceeded(e -> {
            if (!tache.getValue()) {
                labelErreur.setText("Impossible de joindre le serveur");
                boutonInscrire.setDisable(false);
            }
        });
        tache.setOnFailed(e -> {
            labelErreur.setText("Impossible de joindre le serveur");
            boutonInscrire.setDisable(false);
        });
        Thread fil = new Thread(tache, "network-inscription");
        fil.setDaemon(true);
        fil.start();
    }

    /**
     * Account created: closes the registration socket (it is not reused for the
     * login) and goes back to the login screen.
     *
     * @param pseudo pseudo of the new account
     */
    @Override
    public void onInscriptionReussie(String pseudo) {
        networkClient.retirerEcouteur(this);
        networkClient.deconnecter();
        application.afficherConnexion();
    }

    /**
     * Shows the error and closes the socket.
     *
     * @param erreur error received or detected locally
     */
    @Override
    public void onErreurRecue(ErreurReseau erreur) {
        labelErreur.setText(erreur.getMessage());
        boutonInscrire.setDisable(false);
        networkClient.deconnecter();
    }

    /**
     * Shows that the server is stopping.
     */
    @Override
    public void onServeurArrete() {
        labelErreur.setText("Le serveur s'arrête");
        boutonInscrire.setDisable(false);
    }

    /**
     * Shows that the connection is lost.
     */
    @Override
    public void onConnexionPerdue() {
        if (labelErreur.getText().isEmpty()) {
            labelErreur.setText("La connexion au serveur est perdue");
        }
        boutonInscrire.setDisable(false);
    }

    /**
     * Goes back to the login screen.
     */
    private void onRetourConnexionClicked() {
        networkClient.retirerEcouteur(this);
        networkClient.deconnecter();
        application.afficherConnexion();
    }
}