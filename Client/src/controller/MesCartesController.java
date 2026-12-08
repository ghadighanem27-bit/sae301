package controller;

import javafx.collections.ListChangeListener;
import javafx.collections.ObservableList;
import javafx.collections.transformation.FilteredList;
import javafx.geometry.Insets;
import javafx.scene.Parent;
import javafx.scene.control.Button;
import javafx.scene.control.Label;
import javafx.scene.control.ScrollPane;
import javafx.scene.control.ToggleButton;
import javafx.scene.control.ToggleGroup;
import javafx.scene.layout.BorderPane;
import javafx.scene.layout.FlowPane;
import javafx.scene.layout.HBox;
import javafx.scene.layout.Priority;
import javafx.scene.layout.Region;
import javafx.scene.layout.VBox;
import model.Carte;
import model.ClientState;
import reseau.NetworkClient;
import vue.BarreNavigation;
import vue.TuileCarte;

/**
 * "Mes cartes" screen (client.md section 4.12, mes_cartes.png): the cards created or
 * owned by the user as a grid of tiles, with four filters and the "Nouvelle carte"
 * button. It only observes the shared state: it receives no network event of its own.
 */
public class MesCartesController {

    /** Filter: every card of the user. */
    private static final String TOUTES = "TOUTES";

    /** Filter: cards created by the user. */
    private static final String CREEES_PAR_MOI = "CREEES_PAR_MOI";

    /** Filter: authenticated cards. */
    private static final String AUTHENTIFIEES = "AUTHENTIFIEES";

    /** Filter: claimed cards. */
    private static final String REVENDIQUEES = "REVENDIQUEES";

    /** Application used to change the screen. */
    private final ClientApplication application;

    /** Shared state. */
    private final ClientState clientState;

    /** Root of the screen. */
    private BorderPane racine;

    /** Side menu and pseudo button (active entry: Mes cartes). */
    private BarreNavigation barreNavigation;

    /** Choice of the filter. */
    private ToggleGroup filtreCartes;

    /** Grid of the tiles of the filtered cards. */
    private FlowPane grilleCartes;

    /** Opens the card creation form. */
    private Button boutonNouvelleCarte;

    /** Cards currently shown, observed to redraw the grid. */
    private ObservableList<Carte> cartesAffichees;

    /** Redraws the grid when the shown cards change. */
    private final ListChangeListener<Carte> redessiner = changement -> remplirGrille();

    /**
     * Builds the screen. The network client is part of the signature of client.md but
     * is not needed: this screen sends nothing and listens to nothing.
     *
     * @param application application used to change the screen
     * @param networkClient network layer (unused)
     * @param clientState shared state
     */
    public MesCartesController(ClientApplication application, NetworkClient networkClient,
            ClientState clientState) {
        this.application = application;
        this.clientState = clientState;
        construireInterface();
        filtrerCartes(TOUTES);
        racine.sceneProperty().addListener((obs, ancienne, nouvelle) -> {
            if (nouvelle == null) {
                cartesAffichees.removeListener(redessiner);
            }
        });
    }

    /**
     * Builds the view of the screen.
     */
    private void construireInterface() {
        barreNavigation = new BarreNavigation(application, clientState, BarreNavigation.MES_CARTES);
        Label titre = new Label("Mes cartes");
        titre.getStyleClass().add("titre-ecran");
        Region espace = new Region();
        HBox.setHgrow(espace, Priority.ALWAYS);
        HBox entete = new HBox(12, titre, espace, barreNavigation.getBoutonPseudo());
        entete.setPadding(new Insets(16, 20, 16, 20));

        filtreCartes = new ToggleGroup();
        ToggleButton toutes = boutonFiltre("Toutes", TOUTES);
        toutes.setSelected(true);
        HBox filtres = new HBox(8, toutes, boutonFiltre("Créées par moi", CREEES_PAR_MOI),
                boutonFiltre("Authentifiées", AUTHENTIFIEES), boutonFiltre("Revendiquées", REVENDIQUEES));
        boutonNouvelleCarte = new Button("Nouvelle carte");
        boutonNouvelleCarte.getStyleClass().add("bouton-primaire");
        boutonNouvelleCarte.setOnAction(e -> onNouvelleCarteClicked());
        Region espaceFiltres = new Region();
        HBox.setHgrow(espaceFiltres, Priority.ALWAYS);
        HBox barreFiltres = new HBox(12, filtres, espaceFiltres, boutonNouvelleCarte);

        grilleCartes = new FlowPane();
        grilleCartes.getStyleClass().add("grille-cartes");
        ScrollPane defilement = new ScrollPane(grilleCartes);
        defilement.setFitToWidth(true);
        VBox.setVgrow(defilement, Priority.ALWAYS);

        VBox contenu = new VBox(16, barreFiltres, defilement);
        contenu.getStyleClass().add("zone-contenu");
        VBox.setVgrow(contenu, Priority.ALWAYS);
        racine = new BorderPane();
        racine.setLeft(barreNavigation.getMenuLateral());
        racine.setCenter(new VBox(entete, contenu));
    }

    /**
     * Builds one filter button.
     *
     * @param libelle text of the button
     * @param filtre name of the filter
     * @return the button
     */
    private ToggleButton boutonFiltre(String libelle, String filtre) {
        ToggleButton bouton = new ToggleButton(libelle);
        bouton.setToggleGroup(filtreCartes);
        bouton.setOnAction(e -> {
            if (bouton.isSelected()) {
                filtrerCartes(filtre);
            } else {
                bouton.setSelected(true);
            }
        });
        return bouton;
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
     * Returns the root of the screen.
     *
     * @return root node to display
     */
    public Parent getRacine() {
        return racine;
    }

    /**
     * Shows the cards of a filter.
     *
     * @param filtre TOUTES, CREEES_PAR_MOI, AUTHENTIFIEES or REVENDIQUEES
     */
    private void filtrerCartes(String filtre) {
        if (cartesAffichees != null) {
            cartesAffichees.removeListener(redessiner);
        }
        switch (filtre) {
            case CREEES_PAR_MOI:
                cartesAffichees = new FilteredList<>(clientState.getMesCartes(),
                        c -> c.estCreeePar(pseudoCourant()));
                break;
            case AUTHENTIFIEES:
                cartesAffichees = clientState.getCartesAuthentifiees();
                break;
            case REVENDIQUEES:
                cartesAffichees = clientState.getCartesRevendiquees();
                break;
            default:
                cartesAffichees = clientState.getMesCartes();
        }
        cartesAffichees.addListener(redessiner);
        remplirGrille();
    }

    /**
     * Redraws the grid: one clickable tile per shown card.
     */
    private void remplirGrille() {
        grilleCartes.getChildren().clear();
        for (Carte carte : cartesAffichees) {
            VBox tuile = TuileCarte.creerComplete(carte, pseudoCourant());
            tuile.setOnMouseClicked(e -> onCarteSelectionnee(carte));
            grilleCartes.getChildren().add(tuile);
        }
    }

    /**
     * Opens the detail of the selected card.
     *
     * @param carte selected card
     */
    private void onCarteSelectionnee(Carte carte) {
        application.afficherDetailCarte(carte);
    }

    /**
     * Opens the card creation form.
     */
    private void onNouvelleCarteClicked() {
        application.afficherCreationCarte();
    }
}