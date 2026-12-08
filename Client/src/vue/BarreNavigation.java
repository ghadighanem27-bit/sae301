package vue;

import controller.ClientApplication;
import javafx.scene.control.Button;
import javafx.scene.control.Label;
import javafx.scene.layout.HBox;
import javafx.geometry.Pos;
import javafx.scene.layout.VBox;
import model.ClientState;
import model.Utilisateur;

/**
 * Navigation component shared by the screens (client.md section 4.11): the side menu
 * with the logo, four entries and the pseudo button that opens the profile. It contains no
 * network logic: each click calls a navigation method of {@link ClientApplication}.
 */
public class BarreNavigation {

    /** Name of the Dashboard entry. */
    public static final String DASHBOARD = "DASHBOARD";

    /** Name of the "Mes cartes" entry. */
    public static final String MES_CARTES = "MES_CARTES";

    /** Name of the "Explorer les cartes" entry. */
    public static final String EXPLORER = "EXPLORER";

    /** Name of the "Mes recommandations" entry. */
    public static final String RECOMMANDATIONS = "RECOMMANDATIONS";

    /** Application used to change the screen. */
    private final ClientApplication application;

    /** Side menu: Dashboard, Mes cartes, Explorer les cartes, Mes recommandations. */
    private final VBox menuLateral = new VBox(4);

    /** Shows the pseudo of the current user and opens the profile. */
    private final Button boutonPseudo = new Button();

    /** Entry highlighted for the displayed screen. */
    private final String entreeActive;

    /**
     * Builds the menu and the pseudo button.
     *
     * @param application application used to change the screen
     * @param clientState shared state, source of the current user
     * @param entreeActive entry to highlight (one of the constants of this class)
     */
    public BarreNavigation(ClientApplication application, ClientState clientState, String entreeActive) {
        this.application = application;
        this.entreeActive = entreeActive;
        menuLateral.getStyleClass().add("menu-lateral");
        HBox boiteLogo = new HBox(Logo.creer(150));
        boiteLogo.setAlignment(Pos.CENTER);
        menuLateral.getChildren().add(boiteLogo);
        ajouterEntree("Dashboard", DASHBOARD);
        ajouterEntree("Mes cartes", MES_CARTES);
        ajouterEntree("Explorer les cartes", EXPLORER);
        ajouterEntree("Mes recommandations", RECOMMANDATIONS);
        Utilisateur courant = clientState.getUtilisateurCourant();
        boutonPseudo.setText(courant == null ? "" : courant.getPseudo());
        boutonPseudo.getStyleClass().add("bouton-tertiaire");
        boutonPseudo.setOnAction(e -> onPseudoClicked());
    }

    /**
     * Adds one entry to the side menu.
     *
     * @param libelle text of the entry
     * @param entree name of the entry
     */
    private void ajouterEntree(String libelle, String entree) {
        Button bouton = new Button(libelle);
        bouton.setMaxWidth(Double.MAX_VALUE);
        bouton.getStyleClass().add("entree-menu");
        if (entree.equals(entreeActive)) {
            bouton.getStyleClass().add("entree-menu-active");
        }
        bouton.setOnAction(e -> onEntreeClicked(entree));
        menuLateral.getChildren().add(bouton);
    }

    /**
     * Returns the side menu, to place on the left of the screen.
     *
     * @return the side menu
     */
    public VBox getMenuLateral() {
        return menuLateral;
    }

    /**
     * Returns the pseudo button, to place in the header.
     *
     * @return the pseudo button
     */
    public Button getBoutonPseudo() {
        return boutonPseudo;
    }

    /**
     * Opens the screen of an entry of the menu.
     *
     * @param entree name of the entry
     */
    private void onEntreeClicked(String entree) {
        switch (entree) {
            case DASHBOARD:
                application.afficherDashboard();
                break;
            case MES_CARTES:
                application.afficherMesCartes();
                break;
            case EXPLORER:
                application.afficherListeCartes();
                break;
            default:
                application.afficherMesRecommandations();
        }
    }

    /**
     * Opens the profile of the current user.
     */
    private void onPseudoClicked() {
        application.afficherProfil();
    }
}