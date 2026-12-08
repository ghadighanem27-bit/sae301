package reseau;

import static org.junit.jupiter.api.Assertions.assertAll;
import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertNull;
import static org.junit.jupiter.api.Assertions.assertThrows;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.util.List;
import model.ActionCarte;
import model.Battle;
import model.Carte;
import model.EtatBattle;
import model.Recommandation;
import model.StatutCarte;
import model.TypeAction;
import model.TypeFin;
import model.Utilisateur;
import org.junit.jupiter.api.Test;

/**
 * Unit tests of {@link ProtocoleClient}: encoding of the requests and decoding
 * of every server message of socket.md section 3, without socket.
 */
class ProtocoleClientTest {

    /** Protocol under test. */
    private final ProtocoleClient protocole = new ProtocoleClient();

    /**
     * Decodes a line, shortcut for the tests.
     *
     * @param ligne received line
     * @return the decoded message
     */
    private MessageServeur msg(String ligne) {
        return protocole.decoder(ligne);
    }

    /**
     * A request is encoded as COMMAND|arg1|arg2, and a null argument as an empty field.
     */
    @Test
    void encoderConstruitLaLigne() {
        assertEquals("LOGIN|alice|motdepasse", protocole.encoder(ProtocoleClient.LOGIN, "alice", "motdepasse"));
        assertEquals("GET_CONTEXT", protocole.encoder(ProtocoleClient.GET_CONTEXT));
        assertEquals("CREATE_CARD|Nice|Nice|France|Belle ville||",
                protocole.encoder(ProtocoleClient.CREATE_CARD, "Nice", "Nice", "France", "Belle ville", null, ""));
    }

    /**
     * An argument containing the separator or a control character is rejected.
     */
    @Test
    void encoderRejetteLesCaracteresInterdits() {
        assertThrows(IllegalArgumentException.class, () -> protocole.encoder("LOGIN", "al|ice", "x"));
        assertThrows(IllegalArgumentException.class, () -> protocole.encoder("LOGIN", "alice", "a\nb"));
        assertThrows(IllegalArgumentException.class, () -> protocole.encoder("CREATE_CARD", "tab\there"));
        assertThrows(IllegalArgumentException.class, () -> protocole.encoder(""));
    }

    /**
     * Accents are allowed: only | and control characters are forbidden.
     */
    @Test
    void contientCaractereInterditAccepteLesAccents() {
        assertFalse(ProtocoleClient.contientCaractereInterdit("Évian-les-Bains, été"));
        assertFalse(ProtocoleClient.contientCaractereInterdit(null));
        assertTrue(ProtocoleClient.contientCaractereInterdit("a|b"));
    }

    /**
     * decoder keeps empty fields, ignores a trailing carriage return and rejects an empty line.
     */
    @Test
    void decoderDecoupeLesChamps() {
        MessageServeur message = msg("CARD|1||x\r");

        assertEquals("CARD", message.getCommande());
        assertEquals(List.of("1", "", "x"), message.getArguments());
        assertEquals(0, msg("CONTEXT_END").getNbArguments());
        assertThrows(IllegalArgumentException.class, () -> protocole.decoder(""));
        assertThrows(IllegalArgumentException.class, () -> protocole.decoder(null));
    }

    /**
     * OK_LOGIN gives a connected user; USER carries its own connection flag.
     */
    @Test
    void versUtilisateur() {
        Utilisateur connecte = protocole.versUtilisateur(msg("OK_LOGIN|alice|12"));
        Utilisateur deconnecte = protocole.versUtilisateur(msg("USER|bob|3|false"));

        assertAll(
                () -> assertEquals("alice", connecte.getPseudo()),
                () -> assertEquals(12, connecte.getValeur()),
                () -> assertTrue(connecte.isConnecte()),
                () -> assertEquals("bob", deconnecte.getPseudo()),
                () -> assertFalse(deconnecte.isConnecte()),
                () -> assertTrue(protocole.versUtilisateur(msg("USER|bob|3|1")).isConnecte()));
    }

    /**
     * CARD is converted field by field, in the order of the protocol.
     */
    @Test
    void versCarte() {
        Carte carte = protocole.versCarte(msg(
                "CARD|42|Nice la belle|Nice|France|Baie des Anges|https://ex.org/n.jpg|Photo Alice|bob|alice|INACTIVE|5|true"));

        assertAll(
                () -> assertEquals(42, carte.getId()),
                () -> assertEquals("Nice la belle", carte.getTitre()),
                () -> assertEquals("Nice", carte.getVille()),
                () -> assertEquals("France", carte.getPays()),
                () -> assertEquals("Baie des Anges", carte.getDescription()),
                () -> assertEquals("https://ex.org/n.jpg", carte.getImageUrl()),
                () -> assertEquals("Photo Alice", carte.getCreditImage()),
                () -> assertEquals("bob", carte.getProprietaire()),
                () -> assertEquals("alice", carte.getCreateur()),
                () -> assertEquals(StatutCarte.INACTIVE, carte.getStatut()),
                () -> assertEquals(5, carte.getNbRecommandations()),
                () -> assertTrue(carte.isAuthentifiee()));
    }

    /**
     * Empty image URL and credit become null in OK_CARD.
     */
    @Test
    void versCarteSansImage() {
        Carte carte = protocole.versCarte(msg("OK_CARD|7|Lyon|Lyon|France|Gaules|||alice|alice|ACTIVE|0|false"));

        assertNull(carte.getImageUrl());
        assertNull(carte.getCreditImage());
        assertFalse(carte.aUneImage());
    }

    /**
     * OK_BATTLE has no creator field: the creator is the current user.
     */
    @Test
    void versBattleOkBattleAvecCreateurCourant() {
        Battle battle = protocole.versBattle(msg("OK_BATTLE|3|1|2|60"), "alice");

        assertAll(
                () -> assertEquals(3, battle.getId()),
                () -> assertEquals(1, battle.getCarteAId()),
                () -> assertEquals(2, battle.getCarteBId()),
                () -> assertEquals("alice", battle.getCreateur()),
                () -> assertEquals(60, battle.getTempsRestant()),
                () -> assertTrue(battle.estEnCours()),
                () -> assertNull(battle.getTypeFin()));
    }

    /**
     * A running BATTLE has empty winner, outcome and previous battle.
     */
    @Test
    void versBattleEnCours() {
        Battle battle = protocole.versBattle(msg("BATTLE|3|1|2|bob|4|2|35|EN_COURS|||"), "alice");

        assertAll(
                () -> assertEquals("bob", battle.getCreateur()),
                () -> assertEquals(4, battle.getVotesA()),
                () -> assertEquals(2, battle.getVotesB()),
                () -> assertEquals(35, battle.getTempsRestant()),
                () -> assertEquals(EtatBattle.EN_COURS, battle.getEtat()),
                () -> assertNull(battle.getIdGagnant()),
                () -> assertNull(battle.getTypeFin()),
                () -> assertNull(battle.getIdBattlePrecedente()));
    }

    /**
     * A finished BATTLE carries its winner and outcome; a reopened one its previous battle.
     */
    @Test
    void versBattleTermineeEtRelance() {
        Battle fin = protocole.versBattle(msg("BATTLE|3|1|2|bob|4|2|0|TERMINEE|1|VICTOIRE|"), "alice");
        Battle relance = protocole.versBattle(msg("BATTLE|4|1|2|SERVEUR|0|0|60|EN_COURS|||3"), "alice");

        assertAll(
                () -> assertTrue(fin.estTerminee()),
                () -> assertEquals(TypeFin.VICTOIRE, fin.getTypeFin()),
                () -> assertEquals(1, fin.getIdGagnant()),
                () -> assertEquals(3, relance.getIdBattlePrecedente()));
    }

    /**
     * OK_VOTE gives the battle and both vote counts.
     */
    @Test
    void versVote() {
        ResultatVote vote = protocole.versVote(msg("OK_VOTE|3|5|4"));

        assertEquals(3, vote.getBattleId());
        assertEquals(5, vote.getVotesA());
        assertEquals(4, vote.getVotesB());
    }

    /**
     * OK_RECOMMEND and OK_REPUDIATE belong to the current user and carry the new value;
     * REC carries its own author and state and no value.
     */
    @Test
    void versRecommandation() {
        Recommandation donnee = protocole.versRecommandation(msg("OK_RECOMMEND|42|6"), "alice");
        Recommandation repudiee = protocole.versRecommandation(msg("OK_REPUDIATE|42|5"), "alice");
        Recommandation poussee = protocole.versRecommandation(msg("REC|bob|42|false"), "alice");

        assertAll(
                () -> assertEquals(new Recommandation("alice", 42), donnee),
                () -> assertTrue(donnee.isActive()),
                () -> assertFalse(repudiee.isActive()),
                () -> assertEquals("bob", poussee.getUtilisateur()),
                () -> assertFalse(poussee.isActive()),
                () -> assertEquals(6, protocole.versNouvelleValeur(msg("OK_RECOMMEND|42|6"))),
                () -> assertNull(protocole.versNouvelleValeur(msg("REC|bob|42|true"))));
    }

    /**
     * The four action messages give the right user, card, type and seal.
     */
    @Test
    void versActionCarte() {
        ActionCarte legitimation = protocole.versActionCarte(msg("OK_LEGITIMATE|42"), "alice");
        ActionCarte revendication = protocole.versActionCarte(msg("OK_CLAIM|42|alice"), "alice");
        ActionCarte authentification = protocole.versActionCarte(msg("OK_AUTHENTICATE|42|00ab12"), "alice");
        ActionCarte poussee = protocole.versActionCarte(msg("ACTION|AUTHENTIFICATION|bob|7"), "alice");

        assertAll(
                () -> assertEquals(new ActionCarte("alice", 42, TypeAction.LEGITIMATION), legitimation),
                () -> assertEquals(new ActionCarte("alice", 42, TypeAction.REVENDICATION), revendication),
                () -> assertEquals("00ab12", authentification.getSceau()),
                () -> assertEquals(new ActionCarte("bob", 7, TypeAction.AUTHENTIFICATION), poussee),
                () -> assertNull(poussee.getSceau()));
    }

    /**
     * ERROR gives its code and message.
     */
    @Test
    void versErreur() {
        ErreurReseau erreur = protocole.versErreur(msg("ERROR|422|Carte non active"));

        assertEquals(422, erreur.getCode());
        assertEquals("Carte non active", erreur.getMessage());
        assertEquals("[422] Carte non active", erreur.toString());
    }

    /**
     * Malformed messages are rejected: wrong number of fields, non-numeric field,
     * unknown enum value, unexpected command.
     */
    @Test
    void messagesMalFormesRejetes() {
        assertAll(
                () -> assertThrows(IllegalArgumentException.class, () -> protocole.versCarte(msg("CARD|1|x"))),
                () -> assertThrows(IllegalArgumentException.class, () -> protocole.versVote(msg("OK_VOTE|a|1|2"))),
                () -> assertThrows(IllegalArgumentException.class,
                        () -> protocole.versCarte(msg("CARD|1|t|v|p|d|||a|a|PERDUE|0|false"))),
                () -> assertThrows(IllegalArgumentException.class,
                        () -> protocole.versUtilisateur(msg("USER|bob|3|peut-etre"))),
                () -> assertThrows(IllegalArgumentException.class, () -> protocole.versErreur(msg("CARD|1"))),
                () -> assertThrows(IllegalArgumentException.class,
                        () -> protocole.versActionCarte(msg("OK_VOTE|1|2|3"), "alice")));
    }
}
