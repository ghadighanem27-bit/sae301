package model;

import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Optional;
import java.util.Set;
import java.util.function.Predicate;
import javafx.collections.FXCollections;
import javafx.collections.ObservableList;
import javafx.collections.transformation.FilteredList;
import reseau.NetworkListener;

/**
 * Shared state of the client (client.md section 2.7).
 * <p>
 * Keeps the model in observable lists shared by every screen, and updates it on
 * each server message. It is registered first on {@code NetworkClient}, so it is
 * up to date before the controllers react. Every method runs on the JavaFX
 * thread, so no lock is needed.
 * <p>
 * When a message describes an object already known, the existing instance is
 * updated in place (screens may hold a reference to it) and put back in its
 * list, which notifies the bound views and refreshes the filtered lists.
 * This class applies no business rule: it only mirrors what the server sent.
 */
public final class ClientState implements NetworkListener {

    /** Every card visible on the platform. */
    private final ObservableList<Carte> cartes = FXCollections.observableArrayList();

    /** Every user known by the client, connected or not. */
    private final ObservableList<Utilisateur> utilisateurs = FXCollections.observableArrayList();

    /** Running or finished battles. */
    private final ObservableList<Battle> battles = FXCollections.observableArrayList();

    /** Known recommendations, given and received. */
    private final ObservableList<Recommandation> recommandations = FXCollections.observableArrayList();

    /** Accepted legitimations, claims and authentications. */
    private final ObservableList<ActionCarte> actions = FXCollections.observableArrayList();

    /** Identifiers of the battles already notified or received during the restoration. */
    private final Set<Integer> battlesNotifiees = new HashSet<>();

    /** Re-evaluates one filtered view whose predicate depends on the current user or on other lists. */
    private final List<Runnable> rafraichissements = new ArrayList<>();

    private final FilteredList<Utilisateur> utilisateursConnectes;
    private final FilteredList<Carte> mesCartes;
    private final FilteredList<Recommandation> recommandationsDonnees;
    private final FilteredList<Recommandation> recommandationsRecues;
    private final FilteredList<Carte> cartesAuthentifiees;
    private final FilteredList<Carte> cartesRevendiquees;
    private final FilteredList<Carte> mesLegitimations;

    /** User connected on this client, {@code null} before the login. */
    private Utilisateur utilisateurCourant;

    /** {@code true} once CONTEXT_END has been received. */
    private boolean contexteRestaure;

    /**
     * Creates an empty state and its filtered views.
     */
    public ClientState() {
        utilisateursConnectes = filtrer(utilisateurs, Utilisateur::isConnecte);
        mesCartes = filtrer(cartes, c -> c.estPossedeePar(pseudo()) || c.estCreeePar(pseudo()));
        recommandationsDonnees = filtrer(recommandations, r -> r.estDonneePar(pseudo()));
        recommandationsRecues = filtrer(recommandations, r -> !r.estDonneePar(pseudo())
                && getCarte(r.getCarteId()).map(c -> c.estPossedeePar(pseudo())).orElse(false));
        cartesAuthentifiees = filtrer(cartes, c -> c.isAuthentifiee()
                && (c.estPossedeePar(pseudo()) || c.estCreeePar(pseudo())));
        cartesRevendiquees = filtrer(cartes, c -> aAction(c.getId(), TypeAction.REVENDICATION));
        mesLegitimations = filtrer(cartes, c -> aAction(c.getId(), TypeAction.LEGITIMATION));
    }

    /**
     * Returns the connected user.
     *
     * @return the current user, or {@code null} before the login
     */
    public Utilisateur getUtilisateurCourant() {
        return utilisateurCourant;
    }

    /**
     * Tells whether the context has been fully received.
     *
     * @return {@code true} after CONTEXT_END
     */
    public boolean isContexteRestaure() {
        return contexteRestaure;
    }

    /**
     * Returns every card, to be bound to the views.
     *
     * @return the cards
     */
    public ObservableList<Carte> getCartes() {
        return cartes;
    }

    /**
     * Returns every known user, to be bound to the views.
     *
     * @return the users
     */
    public ObservableList<Utilisateur> getUtilisateurs() {
        return utilisateurs;
    }

    /**
     * Returns the battles, to be bound to the views.
     *
     * @return the battles
     */
    public ObservableList<Battle> getBattles() {
        return battles;
    }

    /**
     * Returns the known recommendations.
     *
     * @return the recommendations
     */
    public ObservableList<Recommandation> getRecommandations() {
        return recommandations;
    }

    /**
     * Returns the accepted card actions.
     *
     * @return the actions
     */
    public ObservableList<ActionCarte> getActions() {
        return actions;
    }

    /**
     * Returns the connected users, for the dashboard panel.
     *
     * @return the users whose {@code connecte} flag is true
     */
    public FilteredList<Utilisateur> getUtilisateursConnectes() {
        return utilisateursConnectes;
    }

    /**
     * Finds a card by its identifier. A card referenced by a battle or a
     * recommendation may not be loaded yet.
     *
     * @param id identifier of the card
     * @return the card, or an empty optional if it is not known yet
     */
    public Optional<Carte> getCarte(int id) {
        return cartes.stream().filter(c -> c.getId() == id).findFirst();
    }

    /**
     * Finds a battle by its identifier.
     *
     * @param id identifier of the battle
     * @return the battle, or an empty optional if it is not known
     */
    public Optional<Battle> getBattle(int id) {
        return battles.stream().filter(b -> b.getId() == id).findFirst();
    }

    /**
     * Returns the cards created or owned by the current user.
     *
     * @return my cards
     */
    public ObservableList<Carte> getMesCartes() {
        return mesCartes;
    }

    /**
     * Returns the recommendations given by the current user.
     *
     * @return the given recommendations
     */
    public ObservableList<Recommandation> getRecommandationsDonnees() {
        return recommandationsDonnees;
    }

    /**
     * Returns the recommendations received by the cards of the current user.
     *
     * @return the received recommendations
     */
    public ObservableList<Recommandation> getRecommandationsRecues() {
        return recommandationsRecues;
    }

    /**
     * Returns my cards carrying the "Verified" badge.
     *
     * @return the authenticated cards
     */
    public ObservableList<Carte> getCartesAuthentifiees() {
        return cartesAuthentifiees;
    }

    /**
     * Returns the cards claimed by the current user.
     *
     * @return the claimed cards
     */
    public ObservableList<Carte> getCartesRevendiquees() {
        return cartesRevendiquees;
    }

    /**
     * Returns the cards on which the current user is legitimated.
     *
     * @return the legitimations
     */
    public ObservableList<Carte> getMesLegitimations() {
        return mesLegitimations;
    }

    /**
     * Tells whether the current user is legitimated on a card (visual help).
     *
     * @param carteId identifier of the card
     * @return {@code true} if a legitimation of the current user is known
     */
    public boolean estLegitime(int carteId) {
        return aAction(carteId, TypeAction.LEGITIMATION);
    }

    /**
     * Tells whether the current user actively recommends a card (visual help).
     *
     * @param carteId identifier of the card
     * @return {@code true} if an active recommendation of the current user is known
     */
    public boolean aRecommande(int carteId) {
        return recommandations.stream().anyMatch(r -> r.getCarteId() == carteId
                && r.isActive() && r.estDonneePar(pseudo()));
    }

    /**
     * Tells, once per battle, whether a new battle was started on a card of the
     * current user by someone else. A battle reopened after a tie, or received
     * during the context restoration, is remembered without being reported.
     *
     * @param battle the received battle
     * @return {@code true} only the first time such a battle is seen
     */
    public boolean estNouvelleBattleMeConcernant(Battle battle) {
        if (!contexteRestaure || battle.getIdBattlePrecedente() != null
                || battle.getCreateur() != null && battle.getCreateur().equals(pseudo())) {
            battlesNotifiees.add(battle.getId());
            return false;
        }
        boolean meConcerne = possede(battle.getCarteAId()) || possede(battle.getCarteBId());
        return meConcerne && battlesNotifiees.add(battle.getId());
    }

    /**
     * Empties every list and forgets the current user (logout or reconnection).
     */
    public void reinitialiser() {
        utilisateurCourant = null;
        contexteRestaure = false;
        battlesNotifiees.clear();
        cartes.clear();
        utilisateurs.clear();
        battles.clear();
        recommandations.clear();
        actions.clear();
        rafraichirFiltres();
    }

    /**
     * Stores the connected user.
     *
     * @param utilisateur the user accepted by the server
     */
    @Override
    public void onLoginReussi(Utilisateur utilisateur) {
        utilisateurCourant = fusionnerUtilisateur(utilisateur);
        rafraichirFiltres();
    }

    /**
     * Marks the context as fully received.
     */
    @Override
    public void onContexteRestaure() {
        contexteRestaure = true;
    }

    /**
     * Adds the card created by this client.
     *
     * @param carte the created card
     */
    @Override
    public void onCarteCreee(Carte carte) {
        fusionnerCarte(carte);
    }

    /**
     * Adds or updates a card.
     *
     * @param carte the received card
     */
    @Override
    public void onCarteRecue(Carte carte) {
        fusionnerCarte(carte);
    }

    /**
     * Adds or updates a user, including the current one.
     *
     * @param utilisateur the received user
     */
    @Override
    public void onUtilisateurMisAJour(Utilisateur utilisateur) {
        fusionnerUtilisateur(utilisateur);
    }

    /**
     * Adds or updates a recommendation, and the value of its card when it is given.
     *
     * @param recommandation         the received recommendation
     * @param nbRecommandationsCarte new value of the card, or {@code null}
     */
    @Override
    public void onRecommandationMiseAJour(Recommandation recommandation, Integer nbRecommandationsCarte) {
        int index = recommandations.indexOf(recommandation);
        if (index < 0) {
            recommandations.add(recommandation);
        } else {
            Recommandation existante = recommandations.get(index);
            existante.setActive(recommandation.isActive());
            recommandations.set(index, existante);
        }
        if (nbRecommandationsCarte != null) {
            getCarte(recommandation.getCarteId()).ifPresent(c -> modifierCarte(c,
                    c.getStatut(), c.getProprietaire(), nbRecommandationsCarte, c.isAuthentifiee()));
        }
    }

    /**
     * Records an accepted action and mirrors its effect on the card:
     * new owner for a claim, "Verified" badge for an authentication.
     *
     * @param action the accepted action
     */
    @Override
    public void onActionCarteAcceptee(ActionCarte action) {
        int index = actions.indexOf(action);
        if (index < 0) {
            actions.add(action);
        } else if (action.getSceau() != null) {
            actions.set(index, action);
        }
        getCarte(action.getCarteId()).ifPresent(c -> {
            if (action.getType() == TypeAction.REVENDICATION) {
                modifierCarte(c, c.getStatut(), action.getUtilisateur(), c.getNbRecommandations(),
                        c.isAuthentifiee());
            } else if (action.getType() == TypeAction.AUTHENTIFICATION) {
                modifierCarte(c, c.getStatut(), c.getProprietaire(), c.getNbRecommandations(), true);
            }
        });
        rafraichirFiltres();
    }

    /**
     * Updates the status of a card after a deactivation or reactivation.
     *
     * @param carteId identifier of the card
     * @param statut  new status
     */
    @Override
    public void onStatutCarteModifie(int carteId, StatutCarte statut) {
        getCarte(carteId).ifPresent(c -> modifierCarte(c, statut, c.getProprietaire(),
                c.getNbRecommandations(), c.isAuthentifiee()));
    }

    /**
     * Adds or updates a running battle. A battle received during the context
     * restoration is remembered so that it is never reported as new.
     *
     * @param battle the received battle
     */
    @Override
    public void onBattleMiseAJour(Battle battle) {
        if (!contexteRestaure) {
            battlesNotifiees.add(battle.getId());
        }
        fusionnerBattle(battle);
    }

    /**
     * Updates a finished battle.
     *
     * @param battle the finished battle
     */
    @Override
    public void onBattleTerminee(Battle battle) {
        battlesNotifiees.add(battle.getId());
        fusionnerBattle(battle);
    }

    /**
     * Updates the votes of a battle and marks the vote of the current user.
     *
     * @param battleId identifier of the battle
     * @param votesA   votes of card A
     * @param votesB   votes of card B
     */
    @Override
    public void onVoteEnregistre(int battleId, int votesA, int votesB) {
        getBattle(battleId).ifPresent(b -> {
            b.mettreAJourVotes(votesA, votesB);
            b.setADejaVote(true);
            battles.set(battles.indexOf(b), b);
        });
    }

    /**
     * Marks the vote already cast by the current user, received with the context.
     *
     * @param battleId identifier of the battle
     * @param carteId  card the user voted for
     */
    @Override
    public void onVoteRestaure(int battleId, int carteId) {
        getBattle(battleId).ifPresent(b -> {
            b.setADejaVote(true);
            battles.set(battles.indexOf(b), b);
        });
    }

    /**
     * Returns the pseudo of the current user.
     *
     * @return the pseudo, or {@code null} before the login
     */
    private String pseudo() {
        return utilisateurCourant == null ? null : utilisateurCourant.getPseudo();
    }

    /**
     * Tells whether the current user owns a known card.
     *
     * @param carteId identifier of the card
     * @return {@code true} if the card is known and owned by the current user
     */
    private boolean possede(int carteId) {
        return getCarte(carteId).map(c -> c.estPossedeePar(pseudo())).orElse(false);
    }

    /**
     * Tells whether the current user has an accepted action of a type on a card.
     *
     * @param carteId identifier of the card
     * @param type    kind of action
     * @return {@code true} if such an action is known
     */
    private boolean aAction(int carteId, TypeAction type) {
        String pseudo = pseudo();
        return pseudo != null && actions.stream().anyMatch(a -> a.getCarteId() == carteId
                && a.getType() == type && pseudo.equals(a.getUtilisateur()));
    }

    /**
     * Creates a filtered view whose predicate is re-evaluated by {@link #rafraichirFiltres()}.
     *
     * @param source    list to filter
     * @param predicat  filter
     * @param <T>       type of the elements
     * @return the filtered view
     */
    private <T> FilteredList<T> filtrer(ObservableList<T> source, Predicate<T> predicat) {
        FilteredList<T> vue = new FilteredList<>(source, predicat);
        // A new predicate instance is needed: setting the same one does not re-filter.
        rafraichissements.add(() -> vue.setPredicate(element -> predicat.test(element)));
        return vue;
    }

    /**
     * Re-evaluates every filtered view, after a change of the current user or of
     * data used by another list (owner of a card, actions).
     */
    private void rafraichirFiltres() {
        rafraichissements.forEach(Runnable::run);
    }

    /**
     * Adds a card, or updates the evolving fields of the known instance.
     *
     * @param carte the received card
     */
    private void fusionnerCarte(Carte carte) {
        Optional<Carte> existante = getCarte(carte.getId());
        if (existante.isPresent()) {
            Carte c = existante.get();
            modifierCarte(c, carte.getStatut(), carte.getProprietaire(), carte.getNbRecommandations(),
                    carte.isAuthentifiee());
        } else {
            cartes.add(carte);
            rafraichirFiltres();
        }
    }

    /**
     * Updates a known card in place and notifies the views.
     *
     * @param carte             the known card
     * @param statut            new status
     * @param proprietaire      new owner
     * @param nbRecommandations new value
     * @param authentifiee      new badge
     */
    private void modifierCarte(Carte carte, StatutCarte statut, String proprietaire,
                               int nbRecommandations, boolean authentifiee) {
        carte.mettreAJour(statut, proprietaire, nbRecommandations, authentifiee);
        cartes.set(cartes.indexOf(carte), carte);
        rafraichirFiltres();
    }

    /**
     * Adds a user, or updates the known instance.
     *
     * @param utilisateur the received user
     * @return the instance kept in the list
     */
    private Utilisateur fusionnerUtilisateur(Utilisateur utilisateur) {
        int index = utilisateurs.indexOf(utilisateur);
        if (index < 0) {
            utilisateurs.add(utilisateur);
            return utilisateur;
        }
        Utilisateur existant = utilisateurs.get(index);
        existant.mettreAJour(utilisateur.getValeur(), utilisateur.isConnecte());
        utilisateurs.set(index, existant);
        return existant;
    }

    /**
     * Adds a battle, or updates the known instance (keeping the vote flag).
     *
     * @param battle the received battle
     */
    private void fusionnerBattle(Battle battle) {
        int index = battles.indexOf(battle);
        if (index < 0) {
            battles.add(battle);
            return;
        }
        Battle existante = battles.get(index);
        existante.mettreAJour(battle.getVotesA(), battle.getVotesB(), battle.getTempsRestant(),
                battle.getEtat(), battle.getTypeFin(), battle.getIdGagnant());
        battles.set(index, existante);
    }
}
