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
import model.Utilisateur;
import reseau.ErreurReseau;
import reseau.NetworkClient;
import reseau.NetworkListener;
import vue.ValidateurSaisie;

/**
 * Login screen (client.md section 4.2): server address and port, pseudo and
 * password. It builds its own view and listens to the network layer while displayed.
 */
public class ConnexionController implements NetworkListener {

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

    /** Server port, filled with 8000. */
    private TextField champPort;

    /** Pseudo. */
    private TextField champPseudo;

    /** Password. */
    private PasswordField champMotDePasse;

    /** Error or refusal message. */
    private Label labelErreur;

    /** Starts the connection. */
    private Button boutonConnecter;

    /** Opens the registration screen. */
    private Hyperlink lienInscription;

    /**
     * Builds the screen and registers as a listener.
     *
     * @param application application used to change the screen
     * @param networkClient network layer
     */
    public ConnexionController(ClientApplication application, NetworkClient networkClient) {
        this.application = application;
        this.networkClient = networkClient;
        construireInterface();
        networkClient.ajouterEcouteur(this);
    }

    /**
     * Builds the view of the screen.
     */
    private void construireInterface() {
        Label titre = new Label("Connexion");
        titre.getStyleClass().add("titre-ecran");
        champAdresseIp = new TextField();
        champAdresseIp.setPromptText("Adresse IP du serveur");
        champPort = new TextField(PORT_PAR_DEFAUT);
        champPort.setPromptText("Port");
        champPseudo = new TextField();
        champPseudo.setPromptText("Pseudo");
        champMotDePasse = new PasswordField();
        champMotDePasse.setPromptText("Mot de passe");
        labelErreur = new Label();
        labelErreur.getStyleClass().add("message-erreur");
        boutonConnecter = new Button("SE CONNECTER");
        boutonConnecter.getStyleClass().add("bouton-primaire");
        boutonConnecter.setDefaultButton(true);
        boutonConnecter.setOnAction(e -> onConnecterClicked());
        lienInscription = new Hyperlink("Créer un compte");
        lienInscription.setOnAction(e -> onInscriptionClicked());

        VBox formulaire = new VBox(12, titre, champAdresseIp, champPort, champPseudo,
                champMotDePasse, labelErreur, boutonConnecter, lienInscription);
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
     * Reads the fields and starts the connection if they are well formed.
     */
    private void onConnecterClicked() {
        if (!validerChampsConnexion()) {
            return;
        }
        labelErreur.setText("");
        lancerConnexionAsync(champAdresseIp.getText().trim(), lirePort(),
                champPseudo.getText().trim(), champMotDePasse.getText());
    }

    /**
     * Checks the form of the fields only (the server is the only judge):
     * no empty field, numeric port, no separator nor control character.
     * Shows the first problem found in the error label.
     *
     * @return {@code true} if the fields can be sent
     */
    private boolean validerChampsConnexion() {
        String ip = champAdresseIp.getText().trim();
        String pseudo = champPseudo.getText().trim();
        String motDePasse = champMotDePasse.getText();
        String erreur = null;
        if (ip.isEmpty() || pseudo.isEmpty() || motDePasse.isEmpty()) {
            erreur = "Tous les champs sont obligatoires";
        } else if (lirePort() < 0) {
            erreur = "Le port doit être un nombre entre 1 et 65535";
        } else if (ValidateurSaisie.contientCaractereInterdit(pseudo)
                || ValidateurSaisie.contientCaractereInterdit(motDePasse)
                || ValidateurSaisie.contientCaractereInterdit(ip)) {
            erreur = "Caractère interdit dans la saisie";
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
     * Connects then sends the login in a background task, so the interface never blocks.
     *
     * @param ip server address
     * @param port server port
     * @param pseudo pseudo of the user
     * @param motDePasse password of the user
     */
    private void lancerConnexionAsync(String ip, int port, String pseudo, String motDePasse) {
        boutonConnecter.setDisable(true);
        Task<Boolean> tache = new Task<>() {
            @Override
            protected Boolean call() {
                boolean connecte = networkClient.connecter(ip, port);
                if (connecte) {
                    networkClient.envoyerLogin(pseudo, motDePasse);
                }
                return connecte;
            }
        };
        tache.setOnSucceeded(e -> {
            if (!tache.getValue()) {
                labelErreur.setText("Impossible de joindre le serveur");
                boutonConnecter.setDisable(false);
            }
        });
        tache.setOnFailed(e -> {
            labelErreur.setText("Impossible de joindre le serveur");
            boutonConnecter.setDisable(false);
        });
        Thread fil = new Thread(tache, "network-connexion");
        fil.setDaemon(true);
        fil.start();
    }

    /**
     * Leaves the screen for the registration screen.
     */
    private void onInscriptionClicked() {
        networkClient.retirerEcouteur(this);
        application.afficherInscription();
    }

    /**
     * Login accepted: asks the cards and the users, then the context, and shows the
     * dashboard. The server answers in order, so CONTEXT_END comes after the cards.
     *
     * @param utilisateur the connected user
     */
    @Override
    public void onLoginReussi(Utilisateur utilisateur) {
        networkClient.retirerEcouteur(this);
        networkClient.envoyerDemandeListeCartes();
        networkClient.envoyerDemandeListeUtilisateurs();
        networkClient.envoyerDemandeContexte();
        application.afficherDashboard();
    }

    /**
     * Shows the error. If the connection did not succeed (401, 408, 409, 503),
     * closes the socket so that a new try starts clean.
     *
     * @param erreur error received or detected locally
     */
    @Override
    public void onErreurRecue(ErreurReseau erreur) {
        labelErreur.setText(erreur.getMessage());
        boutonConnecter.setDisable(false);
        int code = erreur.getCode();
        if (code == 401 || code == 408 || code == 409 || code == 503) {
            networkClient.deconnecter();
        }
    }

    /**
     * Shows that the server is stopping.
     */
    @Override
    public void onServeurArrete() {
        labelErreur.setText("Le serveur s'arrête");
        boutonConnecter.setDisable(false);
    }

    /**
     * Shows that the connection is lost, without replacing an error already displayed
     * (for example a full server).
     */
    @Override
    public void onConnexionPerdue() {
        if (labelErreur.getText().isEmpty()) {
            labelErreur.setText("La connexion au serveur est perdue");
        }
        boutonConnecter.setDisable(false);
    }
}