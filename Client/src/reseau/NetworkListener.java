package reseau;

import model.ActionCarte;
import model.Battle;
import model.Carte;
import model.Recommandation;
import model.StatutCarte;
import model.Utilisateur;

/**
 * Notification contract between {@code NetworkClient} and its listeners
 * (observer pattern, client.md section 3.3).
 * <p>
 * Every method is called on the JavaFX thread and has an empty default body:
 * each listener only overrides the events it is interested in.
 */
public interface NetworkListener {

    /**
     * The login was accepted (OK_LOGIN).
     *
     * @param utilisateur the connected user
     */
    default void onLoginReussi(Utilisateur utilisateur) {
    }

    /**
     * The account was created (OK_REGISTER).
     *
     * @param pseudo pseudo of the new account
     */
    default void onInscriptionReussie(String pseudo) {
    }

    /**
     * The context was fully received (CONTEXT_END).
     */
    default void onContexteRestaure() {
    }

    /**
     * The server confirmed the card created by this client (OK_CARD).
     *
     * @param carte the created card
     */
    default void onCarteCreee(Carte carte) {
    }

    /**
     * A card was created or modified, possibly by another user (CARD).
     *
     * @param carte the card
     */
    default void onCarteRecue(Carte carte) {
    }

    /**
     * A user connected, disconnected or changed value (USER).
     *
     * @param utilisateur the user
     */
    default void onUtilisateurMisAJour(Utilisateur utilisateur) {
    }

    /**
     * A recommendation was given or repudiated (OK_RECOMMEND, OK_REPUDIATE, REC).
     *
     * @param recommandation          the recommendation
     * @param nbRecommandationsCarte new value of the card for OK_*, {@code null} for REC
     */
    default void onRecommandationMiseAJour(Recommandation recommandation, Integer nbRecommandationsCarte) {
    }

    /**
     * A legitimation, claim or authentication was accepted
     * (OK_LEGITIMATE, OK_CLAIM, OK_AUTHENTICATE, ACTION).
     *
     * @param action the accepted action
     */
    default void onActionCarteAcceptee(ActionCarte action) {
    }

    /**
     * A card was deactivated or reactivated (OK_DEACTIVATE, OK_ACTIVATE).
     *
     * @param carteId identifier of the card
     * @param statut  new status
     */
    default void onStatutCarteModifie(int carteId, StatutCarte statut) {
    }

    /**
     * A battle was started or changed (OK_BATTLE, running BATTLE).
     *
     * @param battle the battle
     */
    default void onBattleMiseAJour(Battle battle) {
    }

    /**
     * The server confirmed the vote of this client (OK_VOTE).
     *
     * @param battleId identifier of the battle
     * @param votesA   votes of card A
     * @param votesB   votes of card B
     */
    default void onVoteEnregistre(int battleId, int votesA, int votesB) {
    }

    /**
     * The vote already cast by this user in a battle, sent during the
     * context restoration (VOTE, socket.md section 3.2).
     *
     * @param battleId identifier of the battle
     * @param carteId  card the user voted for
     */
    default void onVoteRestaure(int battleId, int carteId) {
    }

    /**
     * A battle was closed (finished BATTLE).
     *
     * @param battle the finished battle
     */
    default void onBattleTerminee(Battle battle) {
    }

    /**
     * The server refused a request (ERROR), or a local error was detected before sending.
     *
     * @param erreur the error
     */
    default void onErreurRecue(ErreurReseau erreur) {
    }

    /**
     * The server announced its shutdown (SERVER_SHUTDOWN).
     */
    default void onServeurArrete() {
    }

    /**
     * The socket was closed without a request from the client nor a shutdown announcement.
     */
    default void onConnexionPerdue() {
    }
}
