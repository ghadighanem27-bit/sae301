package controller;

import javafx.concurrent.Task;
import javafx.geometry.Insets;
import javafx.geometry.Pos;
import javafx.scene.Parent;
import javafx.scene.control.Button;
import javafx.scene.control.Hyperlink;
import javafx.scene.control.Label;
import javafx.scene.control.PasswordField;
import javafx.scene.control.TextField;
import javafx.scene.layout.Region;
import javafx.scene.layout.StackPane;
import javafx.scene.layout.VBox;
import reseau.ErreurReseau;
import reseau.NetworkClient;
import reseau.NetworkListener;
import vue.AlerteUtil;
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
     * Builds the view of the screen.
     */
    private void construireInterface() {
        Label titre = new Label("Inscription");
        titre.getStyleClass().add("titre-ecran");
        champAdresseIp = new TextField();
        champAdresseIp.setPromptText("Adresse IP du serveur");
        champPort = new TextField(PORT_PAR_DEFAUT);
        champPort.setPromptText("Port");
        champPseudo = new TextField();
        champPseudo.setPromptText("Pseudo (3 à 32 caractères : lettres, chiffres, _ . -)");
        champMotDePasse = new PasswordField();
        champMotDePasse.setPromptText("Mot de passe (8 à 64 caractères)");
        champConfirmation = new PasswordField();
        champConfirmation.setPromptText("Confirmation du mot de passe");
        labelErreur = new Label();
        labelErreur.getStyleClass().add("message-erreur");
        boutonInscrire = new Button("CRÉER LE COMPTE");
        boutonInscrire.getStyleClass().add("bouton-primaire");
        boutonInscrire.setDefaultButton(true);
        boutonInscrire.setOnAction(e -> onInscrireClicked());
        Hyperlink lienRetour = new Hyperlink("Retour à la connexion");
        lienRetour.setOnAction(e -> onRetourConnexionClicked());

        VBox formulaire = new VBox(12, titre, champAdresseIp, champPort, champPseudo,
                champMotDePasse, champConfirmation, labelErreur, boutonInscrire, lienRetour);
        formulaire.getStyleClass().add("formulaire");
        formulaire.setPadding(new Insets(24));
        formulaire.setMaxWidth(LARGEUR_FORMULAIRE);
        formulaire.setMaxHeight(Region.USE_PREF_SIZE);
        formulaire.setAlignment(Pos.CENTER_LEFT);
        racine = new StackPane(formulaire);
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
            erreur = "Le port doit être un nombre entre 1 et 65535";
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
     * @return the port, or -1 if the field is not a valid port number
     */
    private int lirePort() {
        try {
            int port = Integer.parseInt(champPort.getText().trim());
            return port >= 1 && port <= 65535 ? port : -1;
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
     * login), tells the user and goes back to the login screen.
     *
     * @param pseudo pseudo of the new account
     */
    @Override
    public void onInscriptionReussie(String pseudo) {
        networkClient.retirerEcouteur(this);
        networkClient.deconnecter();
        application.afficherConnexion();
        AlerteUtil.afficherInfo("Compte créé : vous pouvez maintenant vous connecter.");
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