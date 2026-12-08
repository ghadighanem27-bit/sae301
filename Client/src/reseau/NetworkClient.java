package reseau;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.io.Writer;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.List;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executor;
import java.util.concurrent.Executors;
import model.Battle;
import model.StatutCarte;
import model.Utilisateur;

/**
 * TCP connection to the C server (client.md section 3.2).
 * Reading runs on a dedicated thread, writes go through a single-thread
 * executor, and listeners are notified on the injected notification executor
 * ({@code Platform::runLater} in production), so the JavaFX thread never blocks.
 */
public class NetworkClient {

    /** Socket to the server, or {@code null} when not connected. */
    private Socket socket;

    /** IP address of the server. */
    private String adresseIp;

    /** Port of the server. */
    private int port;

    /** Whether the socket is open. */
    private volatile boolean connecte;

    /** Pseudo of the logged user, kept after the login. */
    private volatile String pseudoCourant;

    /** Thread reading the incoming messages. */
    private Thread threadEcoute;

    /** Single-thread executor used for every write on the socket. */
    private final ExecutorService executeurEnvoi = Executors.newSingleThreadExecutor(r -> {
        Thread thread = new Thread(r, "network-envoi");
        thread.setDaemon(true);
        return thread;
    });

    /** Executor on which the listeners are notified. */
    private final Executor executeurNotification;

    /** Encoding and decoding of the messages. */
    private final ProtocoleClient protocole = new ProtocoleClient();

    /** Registered listeners (observer pattern). */
    private final List<NetworkListener> ecouteurs = new CopyOnWriteArrayList<>();

    /**
     * Creates a client that is not connected yet.
     *
     * @param executeurNotification executor used to notify the listeners
     */
    public NetworkClient(Executor executeurNotification) {
        this.executeurNotification = executeurNotification;
    }

    /**
     * Closes any open socket, opens a new one and starts the reading thread.
     *
     * @param adresseIp IP address of the server
     * @param port port of the server
     * @return {@code true} if the connection succeeded
     */
    public boolean connecter(String adresseIp, int port) {
        deconnecter();
        try {
            Socket nouvelle = new Socket(adresseIp, port);
            this.socket = nouvelle;
            this.adresseIp = adresseIp;
            this.port = port;
            this.connecte = true;
            this.threadEcoute = new Thread(() -> boucleLecture(nouvelle), "network-ecoute");
            this.threadEcoute.setDaemon(true);
            this.threadEcoute.start();
            return true;
        } catch (IOException e) {
            this.socket = null;
            this.connecte = false;
            return false;
        }
    }

    /**
     * Closes the socket on purpose: this does not trigger onConnexionPerdue.
     */
    public void deconnecter() {
        connecte = false;
        pseudoCourant = null;
        if (socket != null) {
            try {
                socket.close();
            } catch (IOException e) {
                // nothing to do: the socket is dropped anyway
            }
            socket = null;
        }
    }

    /**
     * Tells whether the socket is open.
     *
     * @return {@code true} if connected
     */
    public boolean estConnecte() {
        return connecte;
    }

    /**
     * Registers a listener.
     *
     * @param ecouteur listener to add
     */
    public void ajouterEcouteur(NetworkListener ecouteur) {
        ecouteurs.add(ecouteur);
    }

    /**
     * Unregisters a listener.
     *
     * @param ecouteur listener to remove
     */
    public void retirerEcouteur(NetworkListener ecouteur) {
        ecouteurs.remove(ecouteur);
    }

    /**
     * Reads the messages line by line on the reading thread. If the socket
     * closes without a voluntary closing, onConnexionPerdue is notified.
     *
     * @param lue socket to read from
     */
    private void boucleLecture(Socket lue) {
        try (BufferedReader lecteur = new BufferedReader(
                new InputStreamReader(lue.getInputStream(), StandardCharsets.UTF_8))) {
            String ligne;
            while ((ligne = lecteur.readLine()) != null) {
                traiterMessageEntrant(ligne);
            }
        } catch (IOException e) {
            // closed socket: handled below like an end of stream
        }
        if (connecte && socket == lue) {
            connecte = false;
            notifier(NetworkListener::onConnexionPerdue);
        }
    }

    /**
     * Decodes a received line and notifies the matching listeners.
     * A line that cannot be decoded is ignored.
     *
     * @param ligne received line, without the end of line
     */
    void traiterMessageEntrant(String ligne) {
        try {
            MessageServeur message = protocole.decoder(ligne);
            dispatcher(message);
        } catch (IllegalArgumentException e) {
            // malformed message: ignored
        }
    }

    /**
     * Chooses the notification matching the command of a message.
     *
     * @param message decoded message
     */
    private void dispatcher(MessageServeur message) {
        switch (message.getCommande()) {
            case ProtocoleClient.OK_LOGIN:
                Utilisateur utilisateur = protocole.versUtilisateur(message);
                pseudoCourant = utilisateur.getPseudo();
                notifier(e -> e.onLoginReussi(utilisateur));
                break;
            case ProtocoleClient.OK_REGISTER:
                String pseudo = message.getArgument(0);
                notifier(e -> e.onInscriptionReussie(pseudo));
                break;
            case ProtocoleClient.CONTEXT_END:
                notifier(NetworkListener::onContexteRestaure);
                break;
            case ProtocoleClient.ERROR:
                ErreurReseau erreur = protocole.versErreur(message);
                notifier(e -> e.onErreurRecue(erreur));
                break;
            case ProtocoleClient.SERVER_SHUTDOWN:
                arreterServeur();
                break;
            default:
                dispatcherDonnees(message);
        }
    }

    /**
     * Handles the messages about cards, users, recommendations, battles and votes.
     *
     * @param message decoded message
     */
    private void dispatcherDonnees(MessageServeur message) {
        switch (message.getCommande()) {
            case ProtocoleClient.OK_CARD:
                var creee = protocole.versCarte(message);
                notifier(e -> e.onCarteCreee(creee));
                break;
            case ProtocoleClient.CARD:
                var recue = protocole.versCarte(message);
                notifier(e -> e.onCarteRecue(recue));
                break;
            case ProtocoleClient.USER:
                Utilisateur utilisateur = protocole.versUtilisateur(message);
                notifier(e -> e.onUtilisateurMisAJour(utilisateur));
                break;
            case ProtocoleClient.OK_RECOMMEND:
            case ProtocoleClient.OK_REPUDIATE:
            case ProtocoleClient.REC:
                var recommandation = protocole.versRecommandation(message, pseudoCourant);
                Integer valeur = protocole.versNouvelleValeur(message);
                notifier(e -> e.onRecommandationMiseAJour(recommandation, valeur));
                break;
            case ProtocoleClient.OK_BATTLE:
            case ProtocoleClient.BATTLE:
                Battle battle = protocole.versBattle(message, pseudoCourant);
                notifier(e -> {
                    if (battle.estTerminee()) {
                        e.onBattleTerminee(battle);
                    } else {
                        e.onBattleMiseAJour(battle);
                    }
                });
                break;
            default:
                dispatcherActions(message);
        }
    }

    /**
     * Handles the messages about votes, card actions and card statuses.
     *
     * @param message decoded message
     */
    private void dispatcherActions(MessageServeur message) {
        switch (message.getCommande()) {
            case ProtocoleClient.OK_VOTE:
                ResultatVote vote = protocole.versVote(message);
                notifier(e -> e.onVoteEnregistre(vote.getBattleId(), vote.getVotesA(), vote.getVotesB()));
                break;
            case ProtocoleClient.VOTE:
                int battleId = message.getEntier(0);
                int carteId = message.getEntier(1);
                notifier(e -> e.onVoteRestaure(battleId, carteId));
                break;
            case ProtocoleClient.OK_LEGITIMATE:
            case ProtocoleClient.OK_CLAIM:
            case ProtocoleClient.OK_AUTHENTICATE:
            case ProtocoleClient.ACTION:
                var action = protocole.versActionCarte(message, pseudoCourant);
                notifier(e -> e.onActionCarteAcceptee(action));
                break;
            case ProtocoleClient.OK_DEACTIVATE:
                int desactivee = message.getEntier(0);
                notifier(e -> e.onStatutCarteModifie(desactivee, StatutCarte.INACTIVE));
                break;
            case ProtocoleClient.OK_ACTIVATE:
                int reactivee = message.getEntier(0);
                notifier(e -> e.onStatutCarteModifie(reactivee, StatutCarte.ACTIVE));
                break;
            default:
                // unknown command: ignored
        }
    }

    /**
     * Notifies the listeners of a server shutdown, then closes the socket
     * without notifying a lost connection.
     */
    private void arreterServeur() {
        notifier(NetworkListener::onServeurArrete);
        deconnecter();
    }

    /**
     * Calls an action on every listener, on the notification executor.
     *
     * @param action call to make on each listener
     */
    private void notifier(java.util.function.Consumer<NetworkListener> action) {
        executeurNotification.execute(() -> {
            for (NetworkListener ecouteur : ecouteurs) {
                action.accept(ecouteur);
            }
        });
    }

    /**
     * Sends LOGIN.
     *
     * @param pseudo pseudo of the user
     * @param motDePasse password of the user
     */
    public void envoyerLogin(String pseudo, String motDePasse) {
        envoyer(ProtocoleClient.LOGIN, pseudo, motDePasse);
    }

    /**
     * Sends REGISTER.
     *
     * @param pseudo pseudo of the new user
     * @param motDePasse password of the new user
     */
    public void envoyerInscription(String pseudo, String motDePasse) {
        envoyer(ProtocoleClient.REGISTER, pseudo, motDePasse);
    }

    /**
     * Sends GET_CONTEXT.
     */
    public void envoyerDemandeContexte() {
        envoyer(ProtocoleClient.GET_CONTEXT);
    }

    /**
     * Sends LIST_CARDS.
     */
    public void envoyerDemandeListeCartes() {
        envoyer(ProtocoleClient.LIST_CARDS);
    }

    /**
     * Sends LIST_USERS.
     */
    public void envoyerDemandeListeUtilisateurs() {
        envoyer(ProtocoleClient.LIST_USERS);
    }

    /**
     * Sends CREATE_CARD.
     *
     * @param titre title of the card
     * @param ville city of the card
     * @param pays country of the card
     * @param description description of the card
     * @param imageUrl image URL, or {@code null}
     * @param creditImage image credit, or {@code null}
     */
    public void envoyerCreationCarte(String titre, String ville, String pays, String description,
            String imageUrl, String creditImage) {
        envoyer(ProtocoleClient.CREATE_CARD, titre, ville, pays, description, imageUrl, creditImage);
    }

    /**
     * Sends RECOMMEND.
     *
     * @param carteId id of the card
     */
    public void envoyerRecommandation(int carteId) {
        envoyer(ProtocoleClient.RECOMMEND, String.valueOf(carteId));
    }

    /**
     * Sends REPUDIATE.
     *
     * @param carteId id of the card
     */
    public void envoyerRepudiation(int carteId) {
        envoyer(ProtocoleClient.REPUDIATE, String.valueOf(carteId));
    }

    /**
     * Sends START_BATTLE.
     *
     * @param carteAId id of the first card
     * @param carteBId id of the second card
     */
    public void envoyerLancementBattle(int carteAId, int carteBId) {
        envoyer(ProtocoleClient.START_BATTLE, String.valueOf(carteAId), String.valueOf(carteBId));
    }

    /**
     * Sends VOTE_BATTLE.
     *
     * @param battleId id of the battle
     * @param carteId id of the voted card
     */
    public void envoyerVoteBattle(int battleId, int carteId) {
        envoyer(ProtocoleClient.VOTE_BATTLE, String.valueOf(battleId), String.valueOf(carteId));
    }

    /**
     * Sends LEGITIMATE.
     *
     * @param carteId id of the card
     */
    public void envoyerDemandeLegitimation(int carteId) {
        envoyer(ProtocoleClient.LEGITIMATE, String.valueOf(carteId));
    }

    /**
     * Sends CLAIM.
     *
     * @param carteId id of the card
     */
    public void envoyerRevendication(int carteId) {
        envoyer(ProtocoleClient.CLAIM, String.valueOf(carteId));
    }

    /**
     * Sends AUTHENTICATE.
     *
     * @param carteId id of the card
     */
    public void envoyerAuthentification(int carteId) {
        envoyer(ProtocoleClient.AUTHENTICATE, String.valueOf(carteId));
    }

    /**
     * Sends DEACTIVATE.
     *
     * @param carteId id of the card
     */
    public void envoyerDesactivation(int carteId) {
        envoyer(ProtocoleClient.DEACTIVATE, String.valueOf(carteId));
    }

    /**
     * Sends ACTIVATE.
     *
     * @param carteId id of the card
     */
    public void envoyerReactivation(int carteId) {
        envoyer(ProtocoleClient.ACTIVATE, String.valueOf(carteId));
    }

    /**
     * Encodes a request and sends it. If the encoding fails, nothing is sent
     * and a local error 422 is notified.
     *
     * @param commande command of the request
     * @param arguments arguments of the request
     */
    private void envoyer(String commande, String... arguments) {
        try {
            envoyerMessageBrut(protocole.encoder(commande, arguments));
        } catch (IllegalArgumentException e) {
            ErreurReseau erreur = new ErreurReseau(ErreurReseau.CODE_CARACTERE_INTERDIT, "Caractère interdit");
            notifier(ecouteur -> ecouteur.onErreurRecue(erreur));
        }
    }

    /**
     * Writes a line, ended by a newline, on the socket through the send executor.
     *
     * @param ligne line to write, without the end of line
     */
    public void envoyerMessageBrut(String ligne) {
        Socket cible = socket;
        if (cible == null || !connecte) {
            return;
        }
        executeurEnvoi.execute(() -> {
            try {
                Writer ecrivain = new OutputStreamWriter(cible.getOutputStream(), StandardCharsets.UTF_8);
                ecrivain.write(ligne + "\n");
                ecrivain.flush();
            } catch (IOException e) {
                // the reading thread detects the lost connection
            }
        });
    }
}