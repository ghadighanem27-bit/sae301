package controller;

import java.util.ArrayList;
import java.util.List;
import java.util.Optional;
import javafx.geometry.Insets;
import javafx.scene.Parent;
import javafx.scene.control.Button;
import javafx.scene.control.Label;
import javafx.scene.control.TextField;
import javafx.scene.image.Image;
import javafx.scene.image.ImageView;
import javafx.scene.layout.BorderPane;
import javafx.scene.layout.HBox;
import javafx.scene.layout.Priority;
import javafx.scene.layout.Region;
import javafx.scene.layout.StackPane;
import javafx.scene.layout.VBox;
import javafx.stage.Modality;
import javafx.stage.Stage;
import model.ActionCarte;
import model.Battle;
import model.Carte;
import model.ClientState;
import model.StatutCarte;
import model.TypeAction;
import reseau.ErreurReseau;
import reseau.NetworkClient;
import reseau.NetworkListener;
import model.Recommandation;
import vue.AlerteUtil;
import vue.BarreNavigation;

/**
 * "Détail d'une carte" screen (client.md section 4.6, details_cartes.png): image and
 * texts of one card and every action the user may ask on it. The buttons only help the
 * user: the server is the only judge of the rules.
 */
public class DetailCarteController implements NetworkListener {

    /** Application used to change the screen. */
    private final ClientApplication application;

    /** Network layer shared by every screen. */
    private final NetworkClient networkClient;

    /** Shared state. */
    private final ClientState clientState;

    /** Card shown by the screen. */
    private final Carte carteCourante;

    /** Root of the screen. */
    private BorderPane racine;

    /** Side menu and pseudo button. */
    private BarreNavigation barreNavigation;

    /** Image of the card. */
    private ImageView imageCarte;

    /** Replacement text shown when the card has no image or the image fails to load. */
    private Label texteImage;

    /** Texts of the card. */
    private Label labelTitre, labelVille, labelPays, labelDescription, labelCreditImage,
            labelProprietaire, labelCreateur, labelStatut, labelNbRecommandations, labelSceau;

    /** Badge of the authenticated card (disabled button, as in the mockup). */
    private Button badgeVerifie;

    /** Action buttons. */
    private Button boutonRecommander, boutonRepudier, boutonLegitimer, boutonRevendiquer,
            boutonAuthentifier, boutonDesactiver, boutonReactiver, boutonLancerBattle;

    /**
     * Builds the screen for a card and registers as a listener.
     *
     * @param application application used to change the screen
     * @param networkClient network layer
     * @param clientState shared state
     * @param carte card to show
     */
    public DetailCarteController(ClientApplication application, NetworkClient networkClient,
            ClientState clientState, Carte carte) {
        this.application = application;
        this.networkClient = networkClient;
        this.clientState = clientState;
        this.carteCourante = carte;
        construireInterface();
        afficherCarte(carte);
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
        barreNavigation = new BarreNavigation(application, clientState, BarreNavigation.MES_CARTES);
        Label titreEcran = new Label("Détail d'une carte");
        titreEcran.getStyleClass().add("titre-ecran");
        Button boutonRetour = new Button("Retour");
        boutonRetour.setOnAction(e -> onRetourClicked());
        Region espace = new Region();
        HBox.setHgrow(espace, Priority.ALWAYS);
        HBox entete = new HBox(12, titreEcran, espace, boutonRetour, barreNavigation.getBoutonPseudo());
        entete.setPadding(new Insets(16, 20, 16, 20));

        imageCarte = new ImageView();
        imageCarte.setFitWidth(380);
        imageCarte.setFitHeight(300);
        imageCarte.setPreserveRatio(true);
        texteImage = new Label("Image");
        StackPane cadreImage = new StackPane(texteImage, imageCarte);
        cadreImage.getStyleClass().add("zone-image");
        cadreImage.setMinSize(380, 300);
        cadreImage.setPrefSize(380, 300);
        cadreImage.setMaxSize(380, 300);
        labelCreditImage = new Label();
        labelCreditImage.getStyleClass().add("texte-secondaire");
        VBox colonneImage = new VBox(6, cadreImage, labelCreditImage);

        labelTitre = new Label();
        labelTitre.getStyleClass().add("titre-carte");
        labelTitre.setWrapText(true);
        badgeVerifie = new Button("Authentifiée");
        badgeVerifie.setDisable(true);
        boutonRevendiquer = new Button("Revendiquée");
        boutonRevendiquer.setOnAction(e -> onRevendiquerClicked());
        boutonDesactiver = new Button("Désactiver");
        boutonDesactiver.setOnAction(e -> onDesactiverClicked());
        boutonReactiver = new Button("Réactiver");
        boutonReactiver.setOnAction(e -> onReactiverClicked());
        Region espaceTitre = new Region();
        HBox.setHgrow(espaceTitre, Priority.ALWAYS);
        HBox ligneTitre = new HBox(8, labelTitre, espaceTitre, badgeVerifie, boutonRevendiquer,
                boutonDesactiver, boutonReactiver);

        labelVille = new Label();
        labelPays = new Label();
        labelDescription = new Label();
        labelDescription.setWrapText(true);
        labelCreateur = new Label();
        labelProprietaire = new Label();
        labelStatut = new Label();
        labelNbRecommandations = new Label();
        labelSceau = new Label();
        labelSceau.getStyleClass().add("texte-secondaire");
        labelSceau.setWrapText(true);

        boutonRecommander = new Button("Recommander");
        boutonRecommander.getStyleClass().add("bouton-primaire");
        boutonRecommander.setOnAction(e -> onRecommanderClicked());
        boutonRepudier = new Button("Répudier");
        boutonRepudier.setOnAction(e -> onRepudierClicked());
        boutonLegitimer = new Button("Légitimer");
        boutonLegitimer.setOnAction(e -> onLegitimerClicked());
        boutonAuthentifier = new Button("Authentifier");
        boutonAuthentifier.setOnAction(e -> onAuthentifierClicked());
        boutonLancerBattle = new Button("Lancer une battle");
        boutonLancerBattle.setOnAction(e -> onLancerBattleClicked());
        for (Button b : new Button[] {boutonRecommander, boutonRepudier, boutonLegitimer,
                boutonAuthentifier, boutonLancerBattle, boutonRevendiquer, boutonDesactiver,
                boutonReactiver}) {
            b.setMinWidth(Region.USE_PREF_SIZE);
        }
        HBox actions = new HBox(8, boutonRecommander, boutonRepudier, boutonLegitimer,
                boutonAuthentifier, boutonLancerBattle);

        VBox colonneTexte = new VBox(10, ligneTitre, new HBox(8, labelVille, labelPays),
                labelDescription, ligne("Créateur", labelCreateur), ligne("Propriétaire", labelProprietaire),
                ligne("Statut", labelStatut), ligne("Valeur", labelNbRecommandations), labelSceau, actions);
        HBox.setHgrow(colonneTexte, Priority.ALWAYS);

        HBox contenu = new HBox(24, colonneImage, colonneTexte);
        contenu.getStyleClass().add("zone-contenu");
        racine = new BorderPane();
        racine.setLeft(barreNavigation.getMenuLateral());
        racine.setCenter(new VBox(entete, contenu));
    }

    /**
     * Builds a "name : value" row.
     *
     * @param nom name of the row
     * @param valeur label holding the value
     * @return the row
     */
    private static HBox ligne(String nom, Label valeur) {
        Label libelle = new Label(nom);
        libelle.setMinWidth(110);
        libelle.getStyleClass().add("texte-secondaire");
        return new HBox(8, libelle, valeur);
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
     * Fills the texts and the image with a card, then updates the buttons.
     *
     * @param carte card to show
     */
    private void afficherCarte(Carte carte) {
        labelTitre.setText(carte.getTitre());
        labelVille.setText(carte.getVille());
        labelPays.setText(carte.getPays());
        labelDescription.setText(carte.getDescription());
        labelCreateur.setText(carte.getCreateur());
        labelProprietaire.setText(carte.getProprietaire());
        labelStatut.setText(libelleStatut(carte.getStatut()));
        labelNbRecommandations.setText(carte.getNbRecommandations() + " recommandations actives");
        String credit = carte.getCreditImage();
        labelCreditImage.setText(credit == null || credit.isEmpty() ? "" : "Crédit : " + credit);
        chargerImage(carte);
        Optional<ActionCarte> sceau = clientState.getActions().stream()
                .filter(a -> a.getCarteId() == carte.getId()
                        && a.getType() == TypeAction.AUTHENTIFICATION && a.getSceau() != null)
                .findFirst();
        labelSceau.setText(sceau.map(a -> "Sceau : " + a.getSceau()).orElse(""));
        mettreAJourBoutons();
    }

    /**
     * Loads the image in the background. If there is none or if the loading fails, a
     * replacement text stays visible.
     *
     * @param carte card whose image is shown
     */
    private void chargerImage(Carte carte) {
        imageCarte.setImage(null);
        texteImage.setVisible(true);
        if (!carte.aUneImage()) {
            return;
        }
        Image image = new Image(carte.getImageUrl(), true);
        image.errorProperty().addListener((obs, ancien, erreur) -> {
            if (erreur) {
                imageCarte.setImage(null);
                texteImage.setVisible(true);
            }
        });
        imageCarte.setImage(image);
        texteImage.setVisible(false);
    }

    /**
     * Enables each action button according to what the user may ask (visual help).
     */
    private void mettreAJourBoutons() {
        Carte c = carteCourante;
        boolean active = c.getStatut() == StatutCarte.ACTIVE;
        boolean possede = c.estPossedeePar(pseudo());
        boolean legitime = clientState.estLegitime(c.getId());
        boolean recommandee = clientState.aRecommande(c.getId());
        badgeVerifie.setVisible(c.isAuthentifiee());
        badgeVerifie.setManaged(c.isAuthentifiee());
        boutonRecommander.setDisable(!active || recommandee);
        boutonRepudier.setDisable(!recommandee);
        boutonLegitimer.setDisable(!active || legitime);
        boutonRevendiquer.setDisable(!(active && legitime && !possede));
        boutonAuthentifier.setDisable(!(active && legitime && !c.isAuthentifiee()));
        boutonDesactiver.setDisable(!(active && possede && legitime));
        boutonReactiver.setDisable(!(c.getStatut() == StatutCarte.INACTIVE && possede));
        boutonLancerBattle.setDisable(!(active && possede));
    }

    /**
     * Returns the pseudo of the current user.
     *
     * @return pseudo, empty if nobody is logged in
     */
    private String pseudo() {
        return clientState.getUtilisateurCourant() == null ? ""
                : clientState.getUtilisateurCourant().getPseudo();
    }

    /**
     * Returns the French label of a status.
     *
     * @param statut status of a card
     * @return label shown to the user
     */
    private static String libelleStatut(StatutCarte statut) {
        return switch (statut) {
            case ACTIVE -> "Active";
            case INACTIVE -> "Inactive";
            default -> "Archivée";
        };
    }

    /** Recommends the card. */
    private void onRecommanderClicked() {
        networkClient.envoyerRecommandation(carteCourante.getId());
    }

    /** Repudiates the recommendation of the user on the card. */
    private void onRepudierClicked() {
        networkClient.envoyerRepudiation(carteCourante.getId());
    }

    /** Asks to be legitimated on the card. */
    private void onLegitimerClicked() {
        networkClient.envoyerDemandeLegitimation(carteCourante.getId());
    }

    /** Claims the card after confirmation. */
    private void onRevendiquerClicked() {
        if (AlerteUtil.afficherConfirmation("Revendication",
                "Voulez-vous revendiquer la carte « " + carteCourante.getTitre() + " » ?")) {
            networkClient.envoyerRevendication(carteCourante.getId());
        }
    }

    /** Authenticates the card after confirmation. */
    private void onAuthentifierClicked() {
        if (AlerteUtil.afficherConfirmation("Authentification",
                "Voulez-vous authentifier la carte « " + carteCourante.getTitre() + " » ?")) {
            networkClient.envoyerAuthentification(carteCourante.getId());
        }
    }

    /** Deactivates the card. */
    private void onDesactiverClicked() {
        networkClient.envoyerDesactivation(carteCourante.getId());
    }

    /** Reactivates the card. */
    private void onReactiverClicked() {
        networkClient.envoyerReactivation(carteCourante.getId());
    }

    /**
     * Opens the dialog of selection_carte_battle.png: the user picks the opposing card
     * (active, same country, other owner) and starts the battle.
     */
    private void onLancerBattleClicked() {
        List<Carte> candidates = new ArrayList<>();
        for (Carte c : clientState.getCartes()) {
            if (c.estActive() && c.getId() != carteCourante.getId()
                    && !c.getProprietaire().equals(carteCourante.getProprietaire())
                    && memePays(c, carteCourante)) {
                candidates.add(c);
            }
        }
        Stage fenetre = new Stage();
        fenetre.initModality(Modality.APPLICATION_MODAL);
        fenetre.setTitle("Choisir la carte à affronter");
        Label titre = new Label("Choisir la carte à affronter");
        titre.getStyleClass().add("titre-ecran");
        Label consigne = new Label("Choisissez la carte adverse à affronter (propriétaire différent, hors battle en cours)");
        consigne.getStyleClass().add("texte-secondaire");
        TextField recherche = new TextField();
        recherche.setPromptText("Nom de ville");
        VBox lignes = new VBox(6);
        Carte[] choix = new Carte[1];
        Button boutonLancer = new Button("Lancer la battle");
        boutonLancer.getStyleClass().add("bouton-primaire");
        boutonLancer.setDisable(true);
        Runnable remplir = () -> {
            lignes.getChildren().clear();
            String texte = recherche.getText().trim().toLowerCase();
            for (Carte c : candidates) {
                if (!texte.isEmpty() && !c.getVille().toLowerCase().contains(texte)) {
                    continue;
                }
                boolean enBattle = clientState.getBattles().stream()
                        .anyMatch(b -> b.estEnCours() && b.concerne(c.getId()));
                Button boutonChoisir = new Button(enBattle ? "En battle" : "Choisir");
                boutonChoisir.setDisable(enBattle);
                boutonChoisir.setMinWidth(90);
                boutonChoisir.setOnAction(e -> {
                    choix[0] = c;
                    boutonLancer.setDisable(false);
                    boutonLancer.setText("Lancer la battle (" + c.getVille() + ")");
                });
                Label texteCarte = new Label(c.getTitre() + " " + c.getVille() + " · " + c.getPays());
                Label proprietaire = new Label(c.getProprietaire());
                proprietaire.getStyleClass().add("texte-secondaire");
                Label valeur = new Label("Valeur : " + c.getNbRecommandations());
                Region espace = new Region();
                HBox.setHgrow(espace, Priority.ALWAYS);
                lignes.getChildren().add(new HBox(12, boutonChoisir, texteCarte, espace, proprietaire, valeur));
            }
        };
        recherche.textProperty().addListener((obs, ancien, nouveau) -> remplir.run());
        remplir.run();
        Button boutonAnnuler = new Button("Annuler");
        boutonAnnuler.setOnAction(e -> fenetre.close());
        boutonLancer.setOnAction(e -> {
            networkClient.envoyerLancementBattle(carteCourante.getId(), choix[0].getId());
            fenetre.close();
        });
        HBox boutons = new HBox(8, boutonAnnuler, boutonLancer);
        VBox contenu = new VBox(10, titre, consigne, new Label("Rechercher une carte"), recherche,
                lignes, boutons);
        contenu.setPadding(new Insets(20));
        javafx.scene.Scene scene = new javafx.scene.Scene(contenu, 760, 520);
        scene.getStylesheets().add(AlerteUtil.FEUILLE_DE_STYLE);
        fenetre.setScene(scene);
        fenetre.show();
    }

    /**
     * Tells whether two cards are in the same country (trimmed, ASCII case-insensitive).
     *
     * @param a first card
     * @param b second card
     * @return {@code true} if both countries are equal
     */
    private static boolean memePays(Carte a, Carte b) {
        return a.getPays().trim().equalsIgnoreCase(b.getPays().trim());
    }

    /** Goes back to the previous screen. */
    private void onRetourClicked() {
        application.revenirEcranPrecedent();
    }

    /**
     * Opens the battle when it was started by the current user on the shown card.
     *
     * @param battle battle received
     */
    @Override
    public void onBattleMiseAJour(Battle battle) {
        if (battle.concerne(carteCourante.getId()) && pseudo().equals(battle.getCreateur())
                && battle.getIdBattlePrecedente() == null && battle.estEnCours()) {
            application.afficherBattle(battle);
        }
    }

    /**
     * Refreshes the screen when the shown card is received again.
     *
     * @param carte card received
     */
    @Override
    public void onCarteRecue(Carte carte) {
        if (carte.getId() == carteCourante.getId()) {
            afficherCarte(carteCourante);
        }
    }

    /**
     * Refreshes the screen after a recommendation change.
     *
     * @param recommandation recommendation changed
     * @param nbRecommandations new value of the card, if given
     */
    @Override
    public void onRecommandationMiseAJour(Recommandation recommandation, Integer nbRecommandations) {
        if (recommandation.getCarteId() == carteCourante.getId()) {
            afficherCarte(carteCourante);
        }
    }

    /**
     * Refreshes the screen after a legitimation, claim or authentication.
     *
     * @param action accepted action
     */
    @Override
    public void onActionCarteAcceptee(ActionCarte action) {
        if (action.getCarteId() == carteCourante.getId()) {
            afficherCarte(carteCourante);
        }
    }

    /**
     * Refreshes the screen after a deactivation or reactivation.
     *
     * @param carteId card concerned
     * @param statut new status
     */
    @Override
    public void onStatutCarteModifie(int carteId, StatutCarte statut) {
        if (carteId == carteCourante.getId()) {
            afficherCarte(carteCourante);
        }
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