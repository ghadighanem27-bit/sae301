package controller;

import javafx.application.Application;
import javafx.application.Platform;
import javafx.geometry.Pos;
import javafx.scene.Parent;
import javafx.scene.Scene;
import javafx.scene.control.Label;
import javafx.scene.layout.BorderPane;
import javafx.stage.Stage;
import model.Battle;
import model.Carte;
import model.ClientState;
import reseau.NetworkClient;
import reseau.NetworkListener;
import vue.AlerteUtil;
import vue.BarreNavigation;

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

    /** Reopens the screen currently displayed (set by the screens of the menu). */
    private Runnable ecranCourant;

    /** Reopens the screen that was displayed before the creation form. */
    private Runnable ecranPrecedent;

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
     */
    public void afficherDashboard() {
        ecranCourant = this::afficherDashboard;
        afficherEcran(new DashboardController(this, networkClient, clientState).getRacine(),
                "Tableau de bord");
    }

    /**
     * Shows the "Mes cartes" screen.
     */
    public void afficherMesCartes() {
        ecranCourant = this::afficherMesCartes;
        afficherEcran(new MesCartesController(this, networkClient, clientState).getRacine(), "Mes cartes");
    }

    /**
     * Shows the "Explorer les cartes" screen (temporary screen until it is written).
     */
    public void afficherListeCartes() {
        ecranCourant = this::afficherListeCartes;
        afficherEcran(new ListeCartesController(this, networkClient, clientState).getRacine(),
                "Explorer les cartes");
    }

    /**
     * Shows the "Mes recommandations" screen (temporary screen until it is written).
     */
    public void afficherMesRecommandations() {
        ecranCourant = this::afficherMesRecommandations;
        afficherProvisoire("Mes recommandations", BarreNavigation.RECOMMANDATIONS);
    }

    /**
     * Shows the profile of the current user (temporary screen until it is written).
     */
    public void afficherProfil() {
        afficherProvisoire("Profil", "");
    }

    /**
     * Shows the detail of a card, remembering the screen to come back to.
     *
     * @param carte card to show
     */
    public void afficherDetailCarte(Carte carte) {
        ecranPrecedent = ecranCourant;
        afficherEcran(new DetailCarteController(this, networkClient, clientState, carte).getRacine(),
                "Détail d'une carte");
    }

    /**
     * Shows the card creation form, remembering the screen to come back to.
     */
    public void afficherCreationCarte() {
        ecranPrecedent = ecranCourant;
        afficherEcran(new CreationCarteController(this, networkClient, clientState).getRacine(), "Créer une carte");
    }

    /**
     * Goes back to the screen displayed before the creation form (the dashboard if unknown).
     */
    public void revenirEcranPrecedent() {
        if (ecranPrecedent == null) {
            afficherDashboard();
        } else {
            ecranPrecedent.run();
        }
    }

    /**
     * Shows a battle (temporary screen until it is written).
     *
     * @param battle battle to show
     */
    public void afficherBattle(Battle battle) {
        afficherProvisoire("Battle " + battle.getId(), BarreNavigation.DASHBOARD);
    }

    /**
     * Temporary screen of a screen that is not written yet: a title and the navigation,
     * so that the user is never stuck.
     *
     * @param titre title of the screen
     * @param entree entry of the menu to highlight
     */
    private void afficherProvisoire(String titre, String entree) {
        BarreNavigation barre = new BarreNavigation(this, clientState, entree);
        Label libelle = new Label(titre + " : écran à écrire");
        libelle.getStyleClass().add("titre-ecran");
        BorderPane racine = new BorderPane();
        racine.setLeft(barre.getMenuLateral());
        racine.setCenter(libelle);
        racine.setTop(barre.getBoutonPseudo());
        BorderPane.setAlignment(barre.getBoutonPseudo(), Pos.CENTER_RIGHT);
        afficherEcran(racine, titre);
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