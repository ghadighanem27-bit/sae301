package vue;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.util.List;
import org.junit.jupiter.api.Test;

/**
 * Unit tests of {@link ValidateurSaisie}, without JavaFX nor network.
 */
class ValidateurSaisieTest {

    /**
     * Builds a text of the given length.
     *
     * @param longueur number of characters
     * @return a text of {@code longueur} letters
     */
    private static String texte(int longueur) {
        return "a".repeat(longueur);
    }

    /**
     * A pseudo has 3 to 32 allowed characters (RM-07).
     */
    @Test
    void pseudoRespecteLongueurEtCaracteres() {
        assertTrue(ValidateurSaisie.validerPseudo("abc"));
        assertTrue(ValidateurSaisie.validerPseudo("Alice_01.x-y"));
        assertTrue(ValidateurSaisie.validerPseudo(texte(32)));
        assertFalse(ValidateurSaisie.validerPseudo("ab"));
        assertFalse(ValidateurSaisie.validerPseudo(texte(33)));
        assertFalse(ValidateurSaisie.validerPseudo("ali ce"));
        assertFalse(ValidateurSaisie.validerPseudo("alicé"));
        assertFalse(ValidateurSaisie.validerPseudo("ali|ce"));
        assertFalse(ValidateurSaisie.validerPseudo(null));
    }

    /**
     * A password has 8 to 64 characters without separator nor control character (RM-07).
     */
    @Test
    void motDePasseRespecteLongueurEtCaracteres() {
        assertTrue(ValidateurSaisie.validerMotDePasse("motdepasse"));
        assertTrue(ValidateurSaisie.validerMotDePasse("mot de passé!"));
        assertTrue(ValidateurSaisie.validerMotDePasse(texte(64)));
        assertFalse(ValidateurSaisie.validerMotDePasse("1234567"));
        assertFalse(ValidateurSaisie.validerMotDePasse(texte(65)));
        assertFalse(ValidateurSaisie.validerMotDePasse("motdepasse|"));
        assertFalse(ValidateurSaisie.validerMotDePasse("motdepasse\n"));
        assertFalse(ValidateurSaisie.validerMotDePasse(null));
    }

    /**
     * The separator and the control characters are forbidden, other characters are not.
     */
    @Test
    void detecteLesCaracteresInterdits() {
        assertTrue(ValidateurSaisie.contientCaractereInterdit("a|b"));
        assertTrue(ValidateurSaisie.contientCaractereInterdit("a\nb"));
        assertTrue(ValidateurSaisie.contientCaractereInterdit("a\tb"));
        assertFalse(ValidateurSaisie.contientCaractereInterdit("Café, été : 100 %"));
        assertFalse(ValidateurSaisie.contientCaractereInterdit(""));
        assertFalse(ValidateurSaisie.contientCaractereInterdit(null));
    }

    /**
     * A correct card without image gives no error.
     */
    @Test
    void carteCorrecteSansImageNeDonneAucuneErreur() {
        assertTrue(ValidateurSaisie.validerCarte("Nice", "Nice", "France", "Belle ville", "", "").isEmpty());
        assertTrue(ValidateurSaisie.validerCarte("Nice", "Nice", "France", "Belle ville", null, null).isEmpty());
    }

    /**
     * A correct card with an image and its credit gives no error.
     */
    @Test
    void carteCorrecteAvecImageNeDonneAucuneErreur() {
        List<String> erreurs = ValidateurSaisie.validerCarte("Nice", "Nice", "France", "Belle ville",
                "https://exemple.fr/nice.jpg", "Photo : A. Martin");
        assertTrue(erreurs.isEmpty());
    }

    /**
     * Empty or blank required fields are reported, one error per field.
     */
    @Test
    void champsObligatoiresVidesSontSignales() {
        List<String> erreurs = ValidateurSaisie.validerCarte("", " ", null, "   ", "", "");
        assertEquals(4, erreurs.size());
    }

    /**
     * Fields above their limit are reported, a field exactly at the limit is accepted.
     */
    @Test
    void limitesDeLongueurSontAppliquees() {
        assertTrue(ValidateurSaisie.validerCarte(texte(60), texte(60), texte(60), texte(400), "", "").isEmpty());
        assertEquals(1, ValidateurSaisie.validerCarte(texte(61), "v", "p", "d", "", "").size());
        assertEquals(1, ValidateurSaisie.validerCarte("t", "v", "p", texte(401), "", "").size());
        String url = "https://" + texte(193);
        assertEquals(1, ValidateurSaisie.validerCarte("t", "v", "p", "d", url, "c").size());
        assertEquals(1, ValidateurSaisie.validerCarte("t", "v", "p", "d", "https://a.fr/x", texte(101)).size());
    }

    /**
     * The limits count characters, not UTF-16 units: an emoji counts as one.
     */
    @Test
    void limitesCompteLesCaracteresUnicode() {
        String soixante = "😀".repeat(60);
        assertTrue(ValidateurSaisie.validerCarte(soixante, "v", "p", "d", "", "").isEmpty());
    }

    /**
     * The credit is required with an image and forbidden without one.
     */
    @Test
    void creditPresentSiEtSeulementSiImage() {
        assertEquals(1, ValidateurSaisie.validerCarte("t", "v", "p", "d", "https://a.fr/x", "").size());
        assertEquals(1, ValidateurSaisie.validerCarte("t", "v", "p", "d", "", "credit").size());
    }

    /**
     * An image URL must start with http:// or https://.
     */
    @Test
    void urlImageDoitEtreHttp() {
        assertEquals(1, ValidateurSaisie.validerCarte("t", "v", "p", "d", "ftp://a.fr/x", "c").size());
        assertTrue(ValidateurSaisie.validerCarte("t", "v", "p", "d", "http://a.fr/x", "c").isEmpty());
    }

    /**
     * A forbidden character in a field is reported.
     */
    @Test
    void caractereInterditDansUnChampEstSignale() {
        assertEquals(1, ValidateurSaisie.validerCarte("ti|tre", "v", "p", "d", "", "").size());
        assertEquals(1, ValidateurSaisie.validerCarte("t", "v", "p", "ligne1\nligne2", "", "").size());
    }

    /**
     * The estimated size is the UTF-8 size of the serialized action plus the 30-byte margin.
     */
    @Test
    void tailleEstimeeCompteLesOctetsUtf8EtLaMarge() {
        // "CREATE_CARTE|ab||t|v|p|d||" is 26 bytes, plus 30 bytes of margin
        assertEquals(56, ValidateurSaisie.estimerTailleOctets("ab", "t", "v", "p", "d", null, null));
        // "é" takes 2 bytes in UTF-8
        assertEquals(57, ValidateurSaisie.estimerTailleOctets("ab", "é", "v", "p", "d", null, null));
    }

    /**
     * Four hundred accented letters in the description exceed 1023 bytes, as 400 plain letters do not.
     */
    @Test
    void tailleEstimeeDepasseLaLimiteAvecDesCaracteresLarges() {
        int ascii = ValidateurSaisie.estimerTailleOctets("alice", texte(60), texte(60), texte(60),
                texte(400), "", "");
        assertTrue(ascii <= ValidateurSaisie.TAILLE_MAX_OCTETS);
        int accentue = ValidateurSaisie.estimerTailleOctets("alice", texte(60), texte(60), texte(60),
                "é".repeat(400), "", "");
        assertTrue(accentue > ValidateurSaisie.TAILLE_MAX_OCTETS);
    }
}