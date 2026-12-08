package controller;

import javafx.collections.transformation.FilteredList;
import javafx.geometry.Insets;
import javafx.geometry.Orientation;
import javafx.geometry.Pos;
import javafx.scene.Parent;
import javafx.scene.control.Button;
import javafx.scene.control.Label;
import javafx.scene.control.ListCell;
import javafx.scene.control.ListView;
import javafx.scene.control.ProgressIndicator;
import javafx.scene.control.ToggleButton;
import javafx.scene.control.ToggleGroup;
import javafx.scene.layout.BorderPane;
import javafx.scene.layout.HBox;
import javafx.scene.layout.Priority;
import javafx.scene.layout.Region;
import javafx.scene.layout.VBox;
import model.Battle;
import model.Carte;
import model.ClientState;
import model.Utilisateur;
import reseau.NetworkClient;
import reseau.NetworkListener;
import vue.BarreNavigation;
import vue.TuileCarte;

/**
 * Dashboard displayed after the login (client.md section 4.4, dashboard.png): the
 * preview of my cards and the battles on the left, the connected users on the right.
 */
public class DashboardController implements NetworkListener {

    /** Filter: battles in progress. */
    private static final String EN_COURS = "EN_COURS";

    /** Filter: finished battles. */
    private static final String TERMINEES = "TERMINEES";

    /** Filter: battles of the current user. */
    private static final String MES_BATTLES = "MES_BATTLES";

    /** Height of the preview of my cards, in pixels. */
    private static final double HAUTEUR_APERCU = 300;

    /** Width of the connected users panel, in pixels. */
    private static final double LARGEUR_UTILISATEURS = 320;

    /** Application used to change the screen. */
    private final ClientApplication application;

    /** Network layer shared by every screen. */
    private final NetworkClient networkClient;

    /** Shared state. */
    private final ClientState clientState;

    /** Root of the screen. */
    private BorderPane racine;

    /** Side menu and pseudo button (active entry: Dashboard). */
    private BarreNavigation barreNavigation;

    /** Preview of my cards. */
    private ListView<Carte> vueMesCartes;

    /** Battles, through a filter. */
    private ListView<Battle> vueBattles;

    /** Battles filtered by the toggle buttons. */
    private FilteredList<Battle> battlesFiltrees;

    /** Choice of the battle filter. */
    private ToggleGroup filtreBattles;

    /** Connected users. */
    private ListView<Utilisateur> vueUtilisateurs;

    /** Shown until the context is received (CONTEXT_END). */
    private ProgressIndicator indicateurChargement;

    /** Opens the card creation form. */
    private Button boutonNouvelleCarte;

    /**
     * Builds the screen, binds the lists and registers as a listener. The loading
     * indicator reads {@code isContexteRestaure()}: the callback alone would be lost
     * if CONTEXT_END arrived while another screen was displayed.
     *
     * @param application application used to change the screen
     * @param networkClient network layer
     * @param clientState shared state
     */
    public DashboardController(ClientApplication application, NetworkClient networkClient,
            ClientState clientState) {
        this.application = application;
        this.networkClient = networkClient;
        this.clientState = clientState;
        construireInterface();
        lierListes();
        indicateurChargement.setVisible(!clientState.isContexteRestaure());
        networkClient.ajouterEcouteur(this);
        racine.sceneProperty().addListener((obs, ancienne, nouvelle) -> {
            if (nouvelle == null) {
                networkClient.retirerEcouteur(this);
            }
        });
    }

    /**
     * Builds the view of the screen.
     */
    private void construireInterface() {
        barreNavigation = new BarreNavigation(application, clientState, BarreNavigation.DASHBOARD);
        Label titre = new Label("Dashboard");
        titre.getStyleClass().add("titre-ecran");
        indicateurChargement = new ProgressIndicator();
        indicateurChargement.setPrefSize(24, 24);
        indicateurChargement.managedProperty().bind(indicateurChargement.visibleProperty());
        Region espace = new Region();
        HBox.setHgrow(espace, Priority.ALWAYS);
        HBox entete = new HBox(12, titre, indicateurChargement, espace, barreNavigation.getBoutonPseudo());
        entete.setPadding(new Insets(16, 20, 16, 20));

        vueMesCartes = new ListView<>();
        vueMesCartes.setOrientation(Orientation.HORIZONTAL);
        vueMesCartes.setPrefHeight(HAUTEUR_APERCU);
        vueMesCartes.setMinHeight(HAUTEUR_APERCU);
        vueBattles = new ListView<>();
        vueBattles.setPrefHeight(150);
        vueUtilisateurs = new ListView<>();
        boutonNouvelleCarte = new Button("Nouvelle carte");
        boutonNouvelleCarte.getStyleClass().add("bouton-primaire");
        boutonNouvelleCarte.setOnAction(e -> onNouvelleCarteClicked());

        VBox gauche = new VBox(20, panneauMesCartes(), panneauBattles());
        HBox.setHgrow(gauche, Priority.ALWAYS);
        VBox droite = panneau("Utilisateurs connectés", vueUtilisateurs);
        droite.setPrefWidth(LARGEUR_UTILISATEURS);
        droite.setMinWidth(LARGEUR_UTILISATEURS);
        HBox panneaux = new HBox(20, gauche, droite);
        panneaux.getStyleClass().add("zone-contenu");
        VBox.setVgrow(panneaux, Priority.ALWAYS);

        racine = new BorderPane();
        racine.setLeft(barreNavigation.getMenuLateral());
        racine.setCenter(new VBox(entete, panneaux));
    }

    /**
     * Builds a titled panel around a list.
     *
     * @param titre title of the panel
     * @param liste list shown in the panel
     * @return the panel
     */
    private VBox panneau(String titre, ListView<?> liste) {
        Label label = new Label(titre);
        label.getStyleClass().add("sous-titre");
        VBox panneau = new VBox(8, label, liste);
        panneau.getStyleClass().add("panneau");
        VBox.setVgrow(liste, Priority.ALWAYS);
        return panneau;
    }

    /**
     * Builds the panel of my cards: the title and the "Nouvelle carte" button on one
     * line, then the tiles.
     *
     * @return the panel
     */
    private VBox panneauMesCartes() {
        Label titre = new Label("Mes cartes");
        titre.getStyleClass().add("sous-titre");
        Region espace = new Region();
        HBox.setHgrow(espace, Priority.ALWAYS);
        VBox panneau = new VBox(8, new HBox(titre, espace, boutonNouvelleCarte), vueMesCartes);
        panneau.getStyleClass().add("panneau");
        panneau.setMinHeight(Region.USE_PREF_SIZE);
        return panneau;
    }

    /**
     * Builds the panel of the battles, with its three filter buttons.
     *
     * @return the panel
     */
    private VBox panneauBattles() {
        filtreBattles = new ToggleGroup();
        ToggleButton enCours = boutonFiltre("En cours", EN_COURS);
        ToggleButton terminees = boutonFiltre("Terminées", TERMINEES);
        ToggleButton mesBattles = boutonFiltre("Mes battles", MES_BATTLES);
        enCours.setSelected(true);
        VBox panneau = panneau("Battles", vueBattles);
        panneau.getChildren().add(1, new HBox(8, enCours, terminees, mesBattles));
        VBox.setVgrow(panneau, Priority.ALWAYS);
        return panneau;
    }

    /**
     * Builds one filter button of the battles.
     *
     * @param libelle text of the button
     * @param filtre name of the filter
     * @return the button
     */
    private ToggleButton boutonFiltre(String libelle, String filtre) {
        ToggleButton bouton = new ToggleButton(libelle);
        bouton.setToggleGroup(filtreBattles);
        bouton.setOnAction(e -> {
            if (bouton.isSelected()) {
                filtrerBattles(filtre);
            } else {
                bouton.setSelected(true);
            }
        });
        return bouton;
    }

    /**
     * Binds each list view to the matching list of the shared state.
     */
    private void lierListes() {
        vueMesCartes.setItems(clientState.getMesCartes());
        vueMesCartes.setCellFactory(liste -> new ListCell<>() {
            {
                // a tile must not be clipped: the style sheet padding of list cells is too big
                setStyle("-fx-padding: 4; -fx-background-color: transparent; -fx-border-color: transparent;");
            }

            @Override
            protected void updateItem(Carte carte, boolean vide) {
                super.updateItem(carte, vide);
                setText(null);
                setGraphic(vide || carte == null ? null : TuileCarte.creerApercu(carte));
            }
        });
        vueMesCartes.setOnMouseClicked(e -> {
            Carte carte = vueMesCartes.getSelectionModel().getSelectedItem();
            if (carte != null) {
                onCarteSelectionnee(carte);
            }
        });

        battlesFiltrees = new FilteredList<>(clientState.getBattles(), Battle::estEnCours);
        vueBattles.setItems(battlesFiltrees);
        vueBattles.setCellFactory(liste -> new ListCell<>() {
            @Override
            protected void updateItem(Battle battle, boolean vide) {
                super.updateItem(battle, vide);
                setText(null);
                setGraphic(vide || battle == null ? null : ligneBattle(battle));
            }
        });

        vueUtilisateurs.setItems(clientState.getUtilisateursConnectes());
        vueUtilisateurs.setCellFactory(liste -> new ListCell<>() {
            @Override
            protected void updateItem(Utilisateur utilisateur, boolean vide) {
                super.updateItem(utilisateur, vide);
                setText(null);
                setGraphic(vide || utilisateur == null ? null : ligneUtilisateur(utilisateur));
            }
        });
    }

    /**
     * Builds the line of a battle: "City A contre City B", the remaining time and the
     * "Ouvrir" button.
     *
     * @param battle battle to show
     * @return the line
     */
    private HBox ligneBattle(Battle battle) {
        Label cartes = new Label(villeCarte(battle.getCarteAId()) + " contre " + villeCarte(battle.getCarteBId()));
        cartes.getStyleClass().add("titre-carte");
        Label temps = new Label(battle.estEnCours()
                ? String.format("Temps restant : %02d:%02d", battle.getTempsRestant() / 60,
                        battle.getTempsRestant() % 60)
                : "Terminée");
        Button ouvrir = new Button("Ouvrir");
        ouvrir.setOnAction(e -> onOuvrirBattleClicked(battle));
        Region espace1 = new Region();
        Region espace2 = new Region();
        HBox.setHgrow(espace1, Priority.ALWAYS);
        HBox.setHgrow(espace2, Priority.ALWAYS);
        return new HBox(12, cartes, espace1, temps, espace2, ouvrir);
    }

    /**
     * Builds the line of a connected user: a marker, the pseudo ("(vous)" for the
     * current user) and the value.
     *
     * @param utilisateur user to show
     * @return the line
     */
    private HBox ligneUtilisateur(Utilisateur utilisateur) {
        Region marque = new Region();
        marque.setPrefSize(10, 10);
        marque.setMinSize(10, 10);
        marque.setStyle("-fx-background-color: #555555;");
        boolean moi = clientState.getUtilisateurCourant() != null
                && clientState.getUtilisateurCourant().equals(utilisateur);
        Label pseudo = new Label(utilisateur.getPseudo() + (moi ? " (vous)" : ""));
        Label valeur = new Label(String.valueOf(utilisateur.getValeur()));
        Region espace = new Region();
        HBox.setHgrow(espace, Priority.ALWAYS);
        HBox ligne = new HBox(8, marque, pseudo, espace, valeur);
        ligne.setAlignment(Pos.CENTER_LEFT);
        return ligne;
    }

    /**
     * Finds the city of a card, or its number if the card is not known.
     *
     * @param carteId id of the card
     * @return the city shown in the list
     */
    private String villeCarte(int carteId) {
        return clientState.getCarte(carteId).map(Carte::getVille).orElse("carte " + carteId);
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
     * Applies the filter of the battles.
     *
     * @param filtre EN_COURS, TERMINEES or MES_BATTLES
     */
    private void filtrerBattles(String filtre) {
        String pseudo = clientState.getUtilisateurCourant() == null ? ""
                : clientState.getUtilisateurCourant().getPseudo();
        switch (filtre) {
            case TERMINEES:
                battlesFiltrees.setPredicate(Battle::estTerminee);
                break;
            case MES_BATTLES:
                battlesFiltrees.setPredicate(b -> b.getCreateur().equals(pseudo)
                        || clientState.getMesCartes().stream().anyMatch(c -> b.concerne(c.getId())));
                break;
            default:
                battlesFiltrees.setPredicate(Battle::estEnCours);
        }
    }

    /**
     * Opens the card creation form.
     */
    private void onNouvelleCarteClicked() {
        application.afficherCreationCarte();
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
     * Opens the selected battle.
     *
     * @param battle selected battle
     */
    private void onOuvrirBattleClicked(Battle battle) {
        application.afficherBattle(battle);
    }

    /**
     * The context is fully received: hides the loading indicator.
     */
    @Override
    public void onContexteRestaure() {
        indicateurChargement.setVisible(false);
    }
}