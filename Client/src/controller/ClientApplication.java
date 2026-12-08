package controller;

import javafx.application.Application;
import javafx.application.Platform;
import javafx.geometry.Pos;
import javafx.scene.Parent;
import javafx.scene.Scene;
import javafx.scene.control.Label;
import javafx.scene.layout.StackPane;
import javafx.stage.Stage;
import model.Battle;
import model.ClientState;
import reseau.NetworkClient;
import reseau.NetworkListener;
import vue.AlerteUtil;

/**
 * Entry point of the client (client.md section 4.1): opens the main window and
 * switches the displayed screen. It creates the only {@link NetworkClient} and the
 * only {@link ClientState}, and stays registered as a permanent listener after
 * {@code ClientState}, so it handles the server shutdown, the lost connection
 * and the new battle whatever the screen displayed.
 */
public class ClientApplication extends Application implements NetworkListener {

    /** Width of the window, in pixels. */
    private static final double LARGEUR = 1100;

    /** Height of the window, in pixels. */
    private static final double HAUTEUR = 700;

    /** Main window, reused for every screen. */
    private Stage stage;

    /** Scene shared by every screen: only its root changes. */
    private Scene scene;

    /** Single instance of the network layer. */
    private NetworkClient networkClient;

    /** Single instance of the shared state. */
    private ClientState clientState;

    /** Whether the current screen is the login or the registration screen. */
    private boolean surEcranAcces;

    /**
     * Creates the network layer and the shared state, then shows the login screen.
     *
     * @param stage main window given by JavaFX
     */
    @Override
    public void start(Stage stage) {
        this.stage = stage;
        this.networkClient = new NetworkClient(Platform::runLater);
        this.clientState = new ClientState();
        networkClient.ajouterEcouteur(clientState);
        networkClient.ajouterEcouteur(this);
        afficherConnexion();
        stage.show();
    }

    /**
     * Closes the connection when the window is closed.
     */
    @Override
    public void stop() {
        networkClient.deconnecter();
    }

    /**
     * Replaces the content of the current scene.
     *
     * @param racine root of the new screen
     * @param titre title of the window
     */
    public void afficherEcran(Parent racine, String titre) {
        surEcranAcces = false;
        if (scene == null) {
            scene = new Scene(racine, LARGEUR, HAUTEUR);
            scene.getStylesheets().add(AlerteUtil.FEUILLE_DE_STYLE);
            stage.setScene(scene);
        } else {
            scene.setRoot(racine);
        }
        stage.setTitle(titre);
    }

    /**
     * Shows the login screen.
     */
    public void afficherConnexion() {
        afficherEcran(new ConnexionController(this, networkClient).getRacine(), "Connexion");
        surEcranAcces = true;
    }

    /**
     * Shows the registration screen.
     */
    public void afficherInscription() {
        afficherEcran(new InscriptionController(this, networkClient).getRacine(), "Inscription");
        surEcranAcces = true;
    }

    /**
     * Shows the dashboard. The current user is in {@code ClientState}.
     * Temporary screen until {@code DashboardController} is written.
     */
    public void afficherDashboard() {
        Label provisoire = new Label("Tableau de bord : écran à écrire");
        provisoire.getStyleClass().add("titre-ecran");
        StackPane racine = new StackPane(provisoire);
        racine.setAlignment(Pos.CENTER);
        afficherEcran(racine, "Tableau de bord");
    }

    /**
     * Server shutdown: resets the state and goes back to the login screen.
     * Without effect on the login and registration screens.
     */
    @Override
    public void onServeurArrete() {
        retourConnexion("Le serveur s'arrête");
    }

    /**
     * Lost connection: same processing as the server shutdown, with another message.
     * Without effect on the login and registration screens.
     */
    @Override
    public void onConnexionPerdue() {
        retourConnexion("La connexion au serveur est perdue");
    }

    /**
     * Resets the state, closes the connection, shows the login screen and a message.
     *
     * @param message text of the information popup
     */
    private void retourConnexion(String message) {
        if (surEcranAcces) {
            return;
        }
        clientState.reinitialiser();
        networkClient.deconnecter();
        afficherConnexion();
        AlerteUtil.afficherInfo(message);
    }

    /**
     * Tells the user that a battle was started on one of their cards.
     *
     * @param battle battle started or updated
     */
    @Override
    public void onBattleMiseAJour(Battle battle) {
        if (clientState.estNouvelleBattleMeConcernant(battle)) {
            AlerteUtil.afficherInfo("Une battle a été lancée sur votre carte");
        }
    }

    /**
     * Starts the JavaFX application.
     *
     * @param args command line arguments
     */
    public static void main(String[] args) {
        Application.launch(ClientApplication.class, args);
    }
}