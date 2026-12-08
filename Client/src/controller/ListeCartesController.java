package controller;

import javafx.collections.ListChangeListener;
import javafx.collections.transformation.FilteredList;
import javafx.geometry.Insets;
import javafx.scene.Parent;
import javafx.scene.control.Label;
import javafx.scene.control.ScrollPane;
import javafx.scene.control.TextField;
import javafx.scene.layout.BorderPane;
import javafx.scene.layout.FlowPane;
import javafx.scene.layout.HBox;
import javafx.scene.layout.Priority;
import javafx.scene.layout.Region;
import javafx.scene.layout.VBox;
import model.Carte;
import model.ClientState;
import reseau.ErreurReseau;
import reseau.NetworkClient;
import reseau.NetworkListener;
import vue.AlerteUtil;
import vue.BarreNavigation;
import vue.TuileCarte;

/**
 * "Explorer les cartes" screen (client.md section 4.5, exploration_cartes.png): every
 * card of the platform as a grid of tiles, a search field (city or country) and, on
 * each tile, a Recommend button and a Detail button.
 */
public class ListeCartesController implements NetworkListener {

    /** Application used to change the screen. */
    private final ClientApplication application;

    /** Network layer shared by every screen. */
    private final NetworkClient networkClient;

    /** Shared state. */
    private final ClientState clientState;

    /** Root of the screen. */
    private BorderPane racine;

    /** Side menu and pseudo button (active entry: Explorer les cartes). */
    private BarreNavigation barreNavigation;

    /** Filters the cards by city or country. */
    private TextField champRecherche;

    /** Filtered view of the cards of the shared state. */
    private FilteredList<Carte> listeFiltree;

    /** Grid of the tiles of the filtered cards. */
    private FlowPane grilleCartes;

    /** Redraws the grid when the cards or the recommendations change. */
    private final ListChangeListener<Object> redessiner = changement -> remplirGrille();

    /**
     * Builds the screen, registers as a listener and asks the list of the cards.
     *
     * @param application application used to change the screen
     * @param networkClient network layer
     * @param clientState shared state
     */
    public ListeCartesController(ClientApplication application, NetworkClient networkClient,
            ClientState clientState) {
        this.application = application;
        this.networkClient = networkClient;
        this.clientState = clientState;
        construireInterface();
        listeFiltree = new FilteredList<>(clientState.getCartes());
        listeFiltree.addListener(redessiner);
        clientState.getRecommandations().addListener(redessiner);
        remplirGrille();
        networkClient.ajouterEcouteur(this);
        networkClient.envoyerDemandeListeCartes();
        racine.sceneProperty().addListener((obs, ancienne, nouvelle) -> {
            if (nouvelle == null) {
                networkClient.retirerEcouteur(this);
                listeFiltree.removeListener(redessiner);
                clientState.getRecommandations().removeListener(redessiner);
            }
        });
    }

    /**
     * Builds the view of the screen.
     */
    private void construireInterface() {
        barreNavigation = new BarreNavigation(application, clientState, BarreNavigation.EXPLORER);
        Label titre = new Label("Explorer les cartes");
        titre.getStyleClass().add("titre-ecran");
        Region espace = new Region();
        HBox.setHgrow(espace, Priority.ALWAYS);
        HBox entete = new HBox(12, titre, espace, barreNavigation.getBoutonPseudo());
        entete.setPadding(new Insets(16, 20, 16, 20));

        champRecherche = new TextField();
        champRecherche.setPromptText("Nom de ville");
        champRecherche.setPrefWidth(320);
        champRecherche.textProperty().addListener((obs, ancien, nouveau) -> filtrerCartes(nouveau));
        VBox recherche = new VBox(4, new Label("Recherche"), champRecherche);

        grilleCartes = new FlowPane();
        grilleCartes.getStyleClass().add("grille-cartes");
        ScrollPane defilement = new ScrollPane(grilleCartes);
        defilement.setFitToWidth(true);
        VBox.setVgrow(defilement, Priority.ALWAYS);

        VBox contenu = new VBox(16, recherche, defilement);
        contenu.getStyleClass().add("zone-contenu");
        VBox.setVgrow(contenu, Priority.ALWAYS);
        racine = new BorderPane();
        racine.setLeft(barreNavigation.getMenuLateral());
        racine.setCenter(new VBox(entete, contenu));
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
     * Updates the filter: a card is kept if its city or its country contains the text.
     *
     * @param texte typed text, empty to show every card
     */
    private void filtrerCartes(String texte) {
        String recherche = texte == null ? "" : texte.trim().toLowerCase();
        listeFiltree.setPredicate(c -> recherche.isEmpty()
                || c.getVille().toLowerCase().contains(recherche)
                || c.getPays().toLowerCase().contains(recherche));
    }

    /**
     * Redraws the grid: one tile per filtered card.
     */
    private void remplirGrille() {
        grilleCartes.getChildren().clear();
        for (Carte carte : listeFiltree) {
            boolean peutRecommander = carte.estActive() && !clientState.aRecommande(carte.getId());
            grilleCartes.getChildren().add(TuileCarte.creerExploration(carte, peutRecommander,
                    () -> onRecommanderClicked(carte), () -> onDetailClicked(carte)));
        }
    }

    /**
     * Opens the detail of a card.
     *
     * @param carte card to show
     */
    private void onDetailClicked(Carte carte) {
        application.afficherDetailCarte(carte);
    }

    /**
     * Recommends a card. The button is disabled if the card is not active or already
     * recommended by the user (visual help, the server is the only judge).
     *
     * @param carte card to recommend
     */
    private void onRecommanderClicked(Carte carte) {
        networkClient.envoyerRecommandation(carte.getId());
    }

    /**
     * Shows a refusal of the server in a popup.
     *
     * @param erreur error received or detected locally
     */
    @Override
    public void onErreurRecue(ErreurReseau erreur) {
        AlerteUtil.afficherErreur(erreur);
    }
}