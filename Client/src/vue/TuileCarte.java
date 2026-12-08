package vue;

import javafx.geometry.Insets;
import javafx.scene.Node;
import javafx.scene.control.Button;
import javafx.scene.control.Label;
import javafx.scene.image.Image;
import javafx.scene.image.ImageView;
import javafx.scene.layout.HBox;
import javafx.scene.layout.Priority;
import javafx.scene.layout.Region;
import javafx.scene.layout.StackPane;
import javafx.scene.layout.VBox;
import model.Carte;

/**
 * Card tile of the mockups (dashboard.png and mes_cartes.png): the image area, then
 * the texts of the card. Shared by the screens that show cards, so the structure is
 * built once. It is not in client.md and is recorded in the Manque notebook.
 */
public final class TuileCarte {

    /** Width of a tile, in pixels. */
    private static final double LARGEUR = 220;

    /** Height of the image area, in pixels. */
    private static final double HAUTEUR_IMAGE = 100;

    /** Utility class: no instance. */
    private TuileCarte() {
    }

    /**
     * Builds the preview tile of the dashboard: image, title, city, country, then the
     * status (with "Authentifiée" if the card is authenticated) and the value.
     *
     * @param carte card to show
     * @return the tile
     */
    public static VBox creerApercu(Carte carte) {
        String statut = libelleStatut(carte) + (carte.isAuthentifiee() ? " · Authentifiée" : "");
        VBox texte = new VBox(titre(carte.getTitre()), secondaire(carte.getVille()),
                secondaire(carte.getPays()), ligne(new Label(statut), valeur(carte)));
        return tuile(carte, texte);
    }

    /**
     * Builds the full tile of "Mes cartes": image, title with the marks "Créée par moi"
     * and "Vérifié", city and country, then the status and the value.
     *
     * @param carte card to show
     * @param pseudoCourant pseudo of the current user
     * @return the tile
     */
    public static VBox creerComplete(Carte carte, String pseudoCourant) {
        HBox entete = new HBox(8, titre(carte.getTitre()));
        if (carte.estCreeePar(pseudoCourant)) {
            Label cree = new Label("Créée par moi");
            cree.getStyleClass().add("badge");
            cree.setStyle("-fx-border-style: dashed;");
            entete.getChildren().add(cree);
        }
        if (carte.isAuthentifiee()) {
            Label verifie = new Label("Vérifié");
            verifie.getStyleClass().addAll("badge", "badge-verifie");
            entete.getChildren().add(verifie);
        }
        VBox texte = new VBox(entete, secondaire(carte.getVille() + ", " + carte.getPays()),
                ligne(new Label(libelleStatut(carte)), valeur(carte)));
        return tuile(carte, texte);
    }

    /**
     * Builds the tile of "Explorer les cartes" (exploration_cartes.png): image, title,
     * "city, country, owner", value, then the Recommend and Detail buttons.
     *
     * @param carte card to show
     * @param peutRecommander whether the Recommend button is enabled (visual help)
     * @param recommander action of the Recommend button
     * @param detail action of the Detail button
     * @return the tile
     */
    public static VBox creerExploration(Carte carte, boolean peutRecommander, Runnable recommander,
            Runnable detail) {
        Label infos = secondaire(carte.getVille() + " · " + carte.getPays() + " · Propriétaire : "
                + carte.getProprietaire());
        infos.setWrapText(true);
        infos.setMinHeight(40);
        infos.setPrefHeight(40);
        Button boutonRecommander = new Button("Recommander");
        boutonRecommander.getStyleClass().add("bouton-primaire");
        boutonRecommander.setDisable(!peutRecommander);
        boutonRecommander.setOnAction(e -> recommander.run());
        Button boutonDetail = new Button("Détail");
        boutonDetail.setOnAction(e -> detail.run());
        VBox texte = new VBox(titre(carte.getTitre()), infos, valeur(carte),
                new HBox(8, boutonRecommander, boutonDetail));
        return tuile(carte, texte);
    }

    /**
     * Assembles a tile around its texts.
     *
     * @param carte card shown
     * @param texte texts of the tile
     * @return the tile
     */
    private static VBox tuile(Carte carte, VBox texte) {
        texte.getStyleClass().add("carte-ville-texte");
        VBox tuile = new VBox(zoneImage(carte), texte);
        tuile.getStyleClass().add("carte-ville");
        tuile.setPrefWidth(LARGEUR);
        tuile.setMaxWidth(LARGEUR);
        return tuile;
    }

    /**
     * Builds the image area: the image of the card if it has one, the word "Image" otherwise.
     *
     * @param carte card shown
     * @return the image area
     */
    private static StackPane zoneImage(Carte carte) {
        StackPane zone = new StackPane();
        zone.getStyleClass().add("zone-image");
        zone.setPrefSize(LARGEUR, HAUTEUR_IMAGE);
        zone.setMinHeight(HAUTEUR_IMAGE);
        if (carte.aUneImage()) {
            ImageView image = new ImageView(new Image(carte.getImageUrl(), true));
            image.setFitWidth(LARGEUR);
            image.setFitHeight(HAUTEUR_IMAGE);
            image.setPreserveRatio(true);
            zone.getChildren().add(image);
        } else {
            zone.getChildren().add(new Label("Image"));
        }
        return zone;
    }

    /**
     * Builds the bold title label of a card.
     *
     * @param texte title of the card
     * @return the label
     */
    private static Label titre(String texte) {
        Label label = new Label(texte);
        label.getStyleClass().add("titre-carte");
        return label;
    }

    /**
     * Builds a secondary text label (city, country).
     *
     * @param texte text to show
     * @return the label
     */
    private static Label secondaire(String texte) {
        Label label = new Label(texte);
        label.getStyleClass().add("texte-secondaire");
        return label;
    }

    /**
     * Builds the label of the value of a card (number of recommendations, RM-12).
     *
     * @param carte card shown
     * @return the label
     */
    private static Label valeur(Carte carte) {
        return new Label("Valeur : " + carte.getNbRecommandations());
    }

    /**
     * Puts two nodes on one line, the second one pushed to the right.
     *
     * @param gauche node on the left
     * @param droite node on the right
     * @return the line
     */
    private static HBox ligne(Node gauche, Node droite) {
        Region espace = new Region();
        HBox.setHgrow(espace, Priority.ALWAYS);
        HBox ligne = new HBox(gauche, espace, droite);
        ligne.setPadding(new Insets(4, 0, 0, 0));
        return ligne;
    }

    /**
     * Gives the text of the status of a card.
     *
     * @param carte card shown
     * @return Active, Inactive or Archivée
     */
    private static String libelleStatut(Carte carte) {
        switch (carte.getStatut()) {
            case ACTIVE:
                return "Active";
            case INACTIVE:
                return "Inactive";
            default:
                return "Archivée";
        }
    }
}