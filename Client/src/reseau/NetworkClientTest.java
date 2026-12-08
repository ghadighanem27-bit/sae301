package reseau;

import static org.junit.jupiter.api.Assertions.assertEquals;
import static org.junit.jupiter.api.Assertions.assertFalse;
import static org.junit.jupiter.api.Assertions.assertNull;
import static org.junit.jupiter.api.Assertions.assertTrue;

import java.io.BufferedReader;
import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.io.Writer;
import java.net.ServerSocket;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.util.concurrent.BlockingQueue;
import java.util.concurrent.LinkedBlockingQueue;
import java.util.concurrent.TimeUnit;
import model.Utilisateur;
import org.junit.jupiter.api.Test;

/**
 * Tests of {@link NetworkClient} against a local {@link ServerSocket}.
 * The notification executor is direct, so events are recorded on the reading thread.
 */
class NetworkClientTest {

    /** Maximum wait for a network event, in seconds. */
    private static final int ATTENTE_SECONDES = 3;

    /** Events received by the listener, as short texts. */
    private final BlockingQueue<String> evenements = new LinkedBlockingQueue<>();

    /** Client under test, with a direct notification executor. */
    private final NetworkClient client = new NetworkClient(Runnable::run);

    /** Local server standing for the C server. */
    private ServerSocket serveur;

    /** Server side of the connection. */
    private Socket cote;

    /** Reader on the server side. */
    private BufferedReader lecteurServeur;

    /** Writer on the server side. */
    private Writer ecrivainServeur;

    /**
     * Starts the local server, connects the client and records its events.
     *
     * @throws IOException if the local server cannot be started
     */
    private void demarrer() throws IOException {
        serveur = new ServerSocket(0);
        client.ajouterEcouteur(new NetworkListener() {
            @Override
            public void onLoginReussi(Utilisateur utilisateur) {
                evenements.add("login:" + utilisateur.getPseudo());
            }

            @Override
            public void onErreurRecue(ErreurReseau erreur) {
                evenements.add("erreur:" + erreur.getCode());
            }

            @Override
            public void onServeurArrete() {
                evenements.add("arret");
            }

            @Override
            public void onConnexionPerdue() {
                evenements.add("perdue");
            }
        });
        assertTrue(client.connecter("127.0.0.1", serveur.getLocalPort()));
        cote = serveur.accept();
        lecteurServeur = new BufferedReader(new InputStreamReader(cote.getInputStream(), StandardCharsets.UTF_8));
        ecrivainServeur = new OutputStreamWriter(cote.getOutputStream(), StandardCharsets.UTF_8);
    }

    /**
     * Closes everything opened by a test.
     *
     * @throws IOException if a socket cannot be closed
     */
    private void arreter() throws IOException {
        client.deconnecter();
        cote.close();
        serveur.close();
    }

    /**
     * Makes the local server send a line.
     *
     * @param ligne line to send, without the end of line
     * @throws IOException if the write fails
     */
    private void serveurEnvoie(String ligne) throws IOException {
        ecrivainServeur.write(ligne + "\n");
        ecrivainServeur.flush();
    }

    /**
     * Waits for the next event of the listener.
     *
     * @return the event, or {@code null} if none arrived in time
     * @throws InterruptedException if the wait is interrupted
     */
    private String prochainEvenement() throws InterruptedException {
        return evenements.poll(ATTENTE_SECONDES, TimeUnit.SECONDS);
    }

    /**
     * A request is written as one line COMMAND|arg1|arg2 ended by a newline.
     *
     * @throws Exception if the local server fails
     */
    @Test
    void envoyerLoginEcritUneLigne() throws Exception {
        demarrer();
        client.envoyerLogin("alice", "secret1234");
        assertEquals("LOGIN|alice|secret1234", lecteurServeur.readLine());
        arreter();
    }

    /**
     * Requests with an integer argument use the protocol command names.
     *
     * @throws Exception if the local server fails
     */
    @Test
    void envoyerVoteEtBattleEcritLesBonnesCommandes() throws Exception {
        demarrer();
        client.envoyerLancementBattle(3, 5);
        client.envoyerVoteBattle(1, 3);
        assertEquals("START_BATTLE|3|5", lecteurServeur.readLine());
        assertEquals("VOTE_BATTLE|1|3", lecteurServeur.readLine());
        arreter();
    }

    /**
     * A forbidden character sends nothing and notifies the local error 422.
     *
     * @throws Exception if the local server fails
     */
    @Test
    void caractereInterditNotifieLErreur422SansEnvoyer() throws Exception {
        demarrer();
        client.envoyerLogin("al|ice", "secret1234");
        assertEquals("erreur:422", prochainEvenement());
        client.envoyerDemandeContexte();
        assertEquals("GET_CONTEXT", lecteurServeur.readLine());
        arreter();
    }

    /**
     * A message of the server is decoded and sent to the listeners.
     *
     * @throws Exception if the local server fails
     */
    @Test
    void okLoginNotifieLEcouteur() throws Exception {
        demarrer();
        serveurEnvoie("OK_LOGIN|alice|12");
        assertEquals("login:alice", prochainEvenement());
        arreter();
    }

    /**
     * A malformed line is ignored and the following messages are still handled.
     *
     * @throws Exception if the local server fails
     */
    @Test
    void ligneInvalideEstIgnoree() throws Exception {
        demarrer();
        serveurEnvoie("OK_LOGIN|alice");
        serveurEnvoie("OK_LOGIN|bob|3");
        assertEquals("login:bob", prochainEvenement());
        arreter();
    }

    /**
     * SERVER_SHUTDOWN notifies onServeurArrete and not onConnexionPerdue.
     *
     * @throws Exception if the local server fails
     */
    @Test
    void serverShutdownNeNotifiePasConnexionPerdue() throws Exception {
        demarrer();
        serveurEnvoie("SERVER_SHUTDOWN");
        assertEquals("arret", prochainEvenement());
        cote.close();
        assertNull(evenements.poll(500, TimeUnit.MILLISECONDS));
        assertFalse(client.estConnecte());
        arreter();
    }

    /**
     * A socket closed by the server notifies onConnexionPerdue.
     *
     * @throws Exception if the local server fails
     */
    @Test
    void fermetureParLeServeurNotifieConnexionPerdue() throws Exception {
        demarrer();
        cote.close();
        assertEquals("perdue", prochainEvenement());
        assertFalse(client.estConnecte());
        serveur.close();
    }

    /**
     * A voluntary disconnection does not notify onConnexionPerdue.
     *
     * @throws Exception if the local server fails
     */
    @Test
    void deconnexionVolontaireNeNotifiePas() throws Exception {
        demarrer();
        assertTrue(client.estConnecte());
        client.deconnecter();
        assertFalse(client.estConnecte());
        assertNull(evenements.poll(500, TimeUnit.MILLISECONDS));
        arreter();
    }
}