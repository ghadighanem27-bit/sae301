package vue;

import javafx.scene.image.Image;
import javafx.scene.image.ImageView;

/**
 * Logo of the application (file {@code logo.png}, next to {@code styles.css}).
 * Static method only, no state.
 */
public final class Logo {

    /** Not instantiable: static method only. */
    private Logo() {
    }

    /**
     * Builds an image view of the logo.
     *
     * @param largeur width in pixels, the height follows the image ratio
     * @return the logo, ready to add to a layout
     */
    public static ImageView creer(double largeur) {
        Image image = new Image(Logo.class.getResource("/vue/logo.png").toExternalForm(),
                largeur * 2, 0, true, true);
        ImageView logo = new ImageView(image);
        logo.setFitWidth(largeur);
        logo.setPreserveRatio(true);
        logo.setSmooth(true);
        return logo;
    }
}