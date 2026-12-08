# Architecture du client Java/JavaFX

Cette partie de la spécification technique décrit l'architecture du client Java/JavaFX de la plateforme de recommandations de villes. Elle répond aux points de vigilance de l'orientation d'architecture : séparer l'interface graphique des traitements réseau et métier, ne jamais bloquer l'interface pendant une communication avec le serveur, centraliser les accès réseau et garder un code lisible et testable.

Le serveur C fait seul autorité sur l'état de la plateforme. Le client se limite à **demander des actions** et à **afficher les résultats** reçus. Il n'accède jamais à PostgreSQL ni à la blockchain, et il n'applique aucune règle métier : lorsqu'il désactive un bouton (carte inactive, vote déjà émis), c'est une aide visuelle, la décision reste celle du serveur.

Les données du client sont alignées sur le modèle relationnel et sur le format des blocs décrits dans la partie serveur : un utilisateur est identifié par son **pseudo**, et une carte est décrite par son **titre**, sa **ville**, son **pays**, sa **description**, l'**URL de son image** et le **crédit** de cette image.

## Conventions de nommage et de langue

Les identifiants (classes, méthodes, attributs) sont en français, comme le domaine métier et le protocole. Les commentaires et les en-têtes de documentation (Javadoc) du code sont rédigés en anglais, y compris dans les tests, conformément au cahier des charges (phase 3).

## 1. Patron d'architecture MVC simplifié

Le patron Modèle-Vue-Contrôleur isole les responsabilités du client. Il est appliqué ici sous une forme simplifiée : chaque contrôleur JavaFX construit lui-même sa scène (la vue et le contrôleur sont réunis dans la même classe), tandis que les données, la communication réseau et la validation de saisie restent dans des composants distincts, et que les règles métier restent côté serveur. Cette séparation pourra être renforcée en phase 3 (une classe de vue par écran) après les cours sur MVC. Le patron est complété par deux éléments propres au client : un **état partagé** qui conserve les données en mémoire pour tous les écrans, et une **couche réseau** qui gère les échanges avec le serveur.

| Composant | Rôle | Classes du projet |
|---|---|---|
| Modèle | Données reçues du serveur, sans code réseau, sans code d'affichage et sans règle métier. | `Carte`, `Utilisateur`, `Battle`, `Recommandation`, `ActionCarte` et leurs énumérations |
| État partagé | Conserve le Modèle sous forme de listes observables, partagées par tous les écrans, et se met à jour à chaque message du serveur. | `ClientState` |
| Vue et Contrôleur | Chaque contrôleur construit sa vue en Java (méthode `construireInterface()`), gère les événements de l'utilisateur et observe `ClientState`. | `ConnexionController`, `InscriptionController`, `DashboardController`, `MesCartesController`, `ListeCartesController`, `RecommandationsController`, `ProfilController`, `DetailCarteController`, `CreationCarteController`, `BattleController`, et le composant de navigation `BarreNavigation` |
| Validation de saisie | Contrôles de forme des champs saisis (aide visuelle), sans JavaFX, testables isolément. | `ValidateurSaisie` |
| Couche réseau | Gère la socket TCP, encode et décode le protocole, notifie les écouteurs. Elle ne connaît ni la Vue ni les événements de l'utilisateur. | `NetworkClient`, `ProtocoleClient`, `NetworkListener` |

Ce découpage a trois intérêts. Le Modèle est composé de classes simples, testables sans interface ni serveur. Une évolution du protocole reste concentrée dans la couche réseau. Enfin, aucun écran ne manipule de socket : tous les appels au serveur passent par un point unique.

## 2. Modèle de données du client

Les classes du Modèle sont des objets Java simples. Elles reflètent temporairement l'état communiqué par le serveur et ne contiennent aucune règle de validation.

Pour alléger les tableaux, les accesseurs simples (`get…`, `is…`, `set…`) et `toString()` ne sont pas listés. Chaque classe redéfinit `equals` et `hashCode` sur son identifiant : `id` pour `Carte` et `Battle`, `pseudo` pour `Utilisateur`, le couple (`utilisateur`, `carteId`) pour `Recommandation` et le triplet (`utilisateur`, `carteId`, `type`) pour `ActionCarte`.

### 2.1. Classe Carte

Une carte représente une ville recommandable. Ses attributs reprennent les données minimales imposées par le cahier des charges (identifiant, propriétaire courant, créateur, statut, données descriptives) et correspondent à la table `CARTE` de la base de données.

| Attribut | Type | Description |
|---|---|---|
| id | int | Identifiant unique, généré par le serveur à la création. |
| titre | String | Titre de la carte, qui l'identifie dans les interfaces. |
| ville | String | Nom de la ville représentée. |
| pays | String | Pays de la ville. |
| description | String | Texte décrivant la ville. |
| imageUrl | String | URL `http(s)` de l'image illustrant la carte, `null` s'il n'y a pas d'image. |
| creditImage | String | Crédit de l'image, renseigné si et seulement si `imageUrl` l'est. |
| proprietaire | String | Pseudo du propriétaire courant. |
| createur | String | Pseudo du créateur d'origine. |
| statut | StatutCarte | ACTIVE, INACTIVE ou ARCHIVEE, tel que déterminé par le serveur. |
| nbRecommandations | int | Nombre de recommandations actives, calculé par le serveur. |
| authentifiee | boolean | Vrai si la carte porte le badge « Vérifié ». |

| Méthode | Retour | Description |
|---|---|---|
| Carte(int id, String titre, String ville, String pays, String description, String imageUrl, String creditImage, String proprietaire, String createur, StatutCarte statut, int nbRecommandations, boolean authentifiee) | - | Constructeur complet, utilisé à la réception des données du serveur. |
| mettreAJour(StatutCarte statut, String proprietaire, int nbRecommandations, boolean authentifiee) | void | Met à jour l'état local à partir d'un message du serveur. |
| estActive() | boolean | Renvoie `statut == ACTIVE`. Sert à activer ou désactiver les boutons (aide visuelle). |
| estPossedeePar(String pseudo) | boolean | Renvoie vrai si le propriétaire est ce pseudo. Sert à construire « mes cartes ». |
| estCreeePar(String pseudo) | boolean | Renvoie vrai si le créateur est ce pseudo. |

### 2.2. Classe Utilisateur

Permet d'afficher les utilisateurs connectés et la valeur de chacun. L'utilisateur est identifié par son pseudo, comme dans la table `UTILISATEUR`.

| Attribut | Type | Description |
|---|---|---|
| pseudo | String | Identifiant unique et nom affiché. |
| valeur | int | Valeur de l'utilisateur, calculée par le serveur. |
| connecte | boolean | Indique si l'utilisateur est actuellement connecté. |

| Méthode | Retour | Description |
|---|---|---|
| Utilisateur(String pseudo) | - | Constructeur minimal. |
| Utilisateur(String pseudo, int valeur, boolean connecte) | - | Constructeur complet, utilisé à la réception des données du serveur. |
| mettreAJour(int valeur, boolean connecte) | void | Met à jour la valeur et l'état de connexion. |

### 2.3. Classe Battle

Une battle est une confrontation entre deux cartes. La durée du vote est un paramètre du serveur (60 secondes par défaut) : le client utilise la valeur `temps` reçue, exprimée en secondes restantes. Chaque utilisateur dispose d'un seul vote. En cas d'égalité, le serveur relance la battle automatiquement, puis procède à un tirage au sort lorsque la limite de cinq égalités est atteinte (RM-16) : le client reçoit simplement les nouveaux états.

| Attribut | Type | Description |
|---|---|---|
| id | int | Identifiant unique de la battle. |
| carteAId, carteBId | int | Identifiants des deux cartes confrontées. |
| createur | String | Pseudo de l'utilisateur qui a lancé la battle. |
| votesA, votesB | int | Votes reçus par chaque carte. |
| tempsRestant | int | Secondes restantes avant la clôture du vote : valeur `temps` du dernier message reçu, décomptée ensuite localement. |
| etat | EtatBattle | EN_COURS ou TERMINEE. |
| typeFin | TypeFin | VICTOIRE, TIRAGE_AU_SORT, EGALITE ou ANNULATION ; `null` tant que la battle est en cours. |
| idBattlePrecedente | Integer | Battle précédente si celle-ci a été ouverte après une égalité, `null` sinon. |
| idGagnant | Integer | Carte gagnante (`VICTOIRE` ou `TIRAGE_AU_SORT`), `null` si la battle est en cours, annulée ou terminée sur une égalité. |
| aDejaVote | boolean | Vrai si l'utilisateur courant a déjà voté (désactive les boutons de vote). Passe à vrai à réception de `OK_VOTE`, ou du message `VOTE` envoyé avec le contexte après une reconnexion (`socket.md` §3.2). Si le serveur refuse malgré tout le vote avec `409 « Vote déjà enregistré »`, `BattleController` passe `aDejaVote` à vrai (aide visuelle). |

| Méthode | Retour | Description |
|---|---|---|
| Battle(int id, int carteAId, int carteBId, String createur, int tempsRestant) | - | Constructeur au lancement : votes à 0, état EN_COURS. Le créateur est `pseudoCourant` pour `OK_BATTLE` et le champ `createur` pour `BATTLE`. |
| Battle(int id, int carteAId, int carteBId, String createur, int tempsRestant, Integer idBattlePrecedente) | - | Constructeur d'une battle ouverte après une égalité (`idBattlePrecedente` non vide dans `BATTLE`). |
| decrementerTemps() | void | Retire une seconde sans descendre sous zéro. Appelée par le compte à rebours local de la vue. |
| mettreAJourVotes(int votesA, int votesB), setADejaVote(boolean) | void | Mise à jour des seuls votes et de l'indicateur de vote (`OK_VOTE`, `VOTE`). |
| concerne(int carteId) | boolean | Vrai si la carte est l'une des deux cartes de la battle. |
| getTypeFin(), getIdBattlePrecedente() | TypeFin / Integer | Issue de la battle (`null` en cours) et battle précédente (`null` si la battle n'a pas été ouverte après une égalité). Le contrôleur retrouve la nouvelle battle d'une égalité en cherchant, dans `clientState.getBattles()`, celle dont `idBattlePrecedente` est l'identifiant de la battle terminée. |
| estEnCours(), estTerminee() | boolean | Comparent `etat` à EN_COURS et TERMINEE. |
| estEgalite() | boolean | Vrai si `typeFin` vaut EGALITE (la battle est close, une nouvelle battle la remplace). |
| mettreAJour(int votesA, int votesB, int tempsRestant, EtatBattle etat, TypeFin typeFin, Integer idGagnant) | void | Met à jour l'état complet à chaque message du serveur. |

### 2.4. Classe Recommandation

Lie un utilisateur à une carte. Côté client, elle n'a pas d'identifiant propre : seule la recommandation du couple (utilisateur, carte) est connue, active ou répudiée. La table `RECOMMANDATION` du serveur conserve en plus chaque recommandation distincte (clé `bloc_creation`, `pseudo`, `id_carte`), ce qui garde l'historique d'un utilisateur qui recommande de nouveau après une répudiation. Une recommandation répudiée reste connue mais ne contribue plus à la valeur de la carte, son historique restant dans la blockchain.

| Attribut | Type | Description |
|---|---|---|
| utilisateur | String | Pseudo de l'utilisateur qui a recommandé. |
| carteId | int | Carte recommandée. |
| active | boolean | Faux si la recommandation a été répudiée. |

| Méthode | Retour | Description |
|---|---|---|
| Recommandation(String utilisateur, int carteId) | - | Constructeur ; `active` vaut vrai par défaut. |
| Recommandation(String utilisateur, int carteId, boolean active) | - | Constructeur à partir d'un message `REC`, `OK_RECOMMEND` ou `OK_REPUDIATE`. |
| setActive(boolean active) | void | Reprend l'état reçu du serveur. |
| repudier() | void | Passe `active` à faux, à réception de la confirmation du serveur. |
| estDonneePar(String pseudo) | boolean | Vrai si la recommandation a été émise par ce pseudo. Sert à séparer « données » et « reçues ». |

### 2.5. Classe ActionCarte

La légitimation, la revendication et l'authentification sont trois actions proches. Elles sont regroupées dans une seule classe distinguée par un attribut de type énuméré, ce qui évite trois classes quasi identiques et permet de les afficher dans une même liste. Ces actions étant acceptées automatiquement par le serveur, et un refus n'étant jamais enregistré (il est signalé par un message d'erreur), la classe ne représente que des actions **acceptées** : elle n'a pas de statut.

Le sceau d'authenticité (hash du bloc qui enregistre l'authentification, RM-21) est transmis par `OK_AUTHENTICATE` : il n'est donc connu que du demandeur, car le message poussé `ACTION` ne le transporte pas. Il vaut `null` dans tous les autres cas.

| Attribut | Type | Description |
|---|---|---|
| utilisateur | String | Pseudo de l'utilisateur concerné. |
| carteId | int | Carte concernée. |
| type | TypeAction | LEGITIMATION, REVENDICATION ou AUTHENTIFICATION. |
| sceau | String | Sceau d'authenticité (authentification du demandeur uniquement), `null` sinon. |

| Méthode | Retour | Description |
|---|---|---|
| ActionCarte(String utilisateur, int carteId, TypeAction type) | - | Constructeur sans sceau, utilisé à la réception d'une confirmation ou d'un message `ACTION`. |
| ActionCarte(String utilisateur, int carteId, TypeAction type, String sceau) | - | Constructeur avec sceau, utilisé à la réception de `OK_AUTHENTICATE`. |

### 2.6. Énumérations du modèle

Les énumérations remplacent les chaînes libres : elles évitent les fautes de saisie et permettent au compilateur de vérifier l'exhaustivité des `switch`. Leurs valeurs correspondent aux domaines de la base de données.

| Énumération | Valeurs | Utilisée par | Description |
|---|---|---|---|
| StatutCarte | ACTIVE, INACTIVE, ARCHIVEE | Carte | État d'une carte tel que déterminé par le serveur. |
| EtatBattle | EN_COURS, TERMINEE | Battle | Indique si la battle accepte encore des votes. |
| TypeFin | VICTOIRE, TIRAGE_AU_SORT, EGALITE, ANNULATION | Battle | Issue d'une battle terminée (RM-16). |
| TypeAction | LEGITIMATION, REVENDICATION, AUTHENTIFICATION | ActionCarte | Distingue les trois actions gérées par une même classe. |

### 2.7. Classe ClientState (état partagé)

`ClientState` conserve le Modèle en mémoire afin que tous les écrans partagent les mêmes données : par exemple, l'écran de battle retrouve ici le titre, la ville, le propriétaire et l'image de chaque carte engagée. Elle implémente `NetworkListener` et s'enregistre en premier auprès de `NetworkClient` : elle est donc toujours à jour avant que les contrôleurs ne réagissent. Toutes ses méthodes s'exécutent sur le thread JavaFX, ce qui évite tout verrouillage. Une carte référencée par une battle ou une recommandation peut ne pas encore être chargée ; les vues tolèrent donc l'absence d'une carte (`getCarte` renvoie un `Optional` vide) et se rafraîchissent à l'arrivée du `CARD`.

| Attribut | Type | Description |
|---|---|---|
| utilisateurCourant | Utilisateur | Utilisateur connecté sur ce client. |
| cartes | ObservableList\<Carte\> | Toutes les cartes visibles sur la plateforme. |
| utilisateurs | ObservableList\<Utilisateur\> | Tous les utilisateurs connus du client, connectés ou non (selon leur attribut `connecte`). |
| battles | ObservableList\<Battle\> | Battles en cours ou terminées. |
| recommandations | ObservableList\<Recommandation\> | Recommandations connues, données et reçues. |
| actions | ObservableList\<ActionCarte\> | Légitimations, revendications et authentifications. |
| contexteRestaure | boolean | Vrai une fois le contexte entièrement reçu (`CONTEXT_END`). |
| battlesNotifiees | Set\<Integer\> | Identifiants des battles déjà signalées à l'utilisateur ou reçues pendant la restauration du contexte. |

| Méthode | Retour | Description |
|---|---|---|
| getUtilisateurCourant() | Utilisateur | Retourne l'utilisateur connecté. |
| getCartes(), getUtilisateurs(), getBattles() | ObservableList | Listes brutes, destinées à être liées aux vues. |
| getUtilisateursConnectes() | FilteredList\<Utilisateur\> | Utilisateurs dont `connecte` est vrai, destinée au panneau « Utilisateurs connectés » du tableau de bord. |
| getCarte(int id) | Optional\<Carte\> | Retrouve une carte par son identifiant. |
| getMesCartes() | ObservableList\<Carte\> | Cartes créées ou possédées par l'utilisateur courant. |
| getRecommandationsDonnees() | ObservableList\<Recommandation\> | Recommandations émises par l'utilisateur courant. |
| getRecommandationsRecues() | ObservableList\<Recommandation\> | Recommandations reçues par les cartes de l'utilisateur courant. |
| getCartesAuthentifiees(), getCartesRevendiquees() | ObservableList\<Carte\> | Cartes authentifiées, cartes revendiquées par l'utilisateur. |
| getMesLegitimations() | ObservableList\<Carte\> | Cartes sur lesquelles l'utilisateur courant est légitimé (affichées dans le profil). |
| estLegitime(int carteId) | boolean | Vrai si l'utilisateur courant est légitimé sur cette carte (aide visuelle). |
| aRecommande(int carteId) | boolean | Vrai si l'utilisateur courant a une recommandation active sur cette carte. |
| estNouvelleBattleMeConcernant(Battle battle) | boolean | Vrai une seule fois par battle, si l'utilisateur courant possède l'une des deux cartes sans être le créateur, si la battle n'est pas une relance après égalité (`idBattlePrecedente` vide : une relance porte un nouvel identifiant mais la même confrontation), et seulement après la restauration du contexte. Mémorise la battle dans `battlesNotifiees` (pendant la restauration, la battle est mémorisée sans être signalée). |
| getBattle(int id) | Optional\<Battle\> | Retrouve une battle par son identifiant. |
| reinitialiser() | void | Vide toutes les listes et remet `contexteRestaure` à faux (déconnexion ou reconnexion). |
| callbacks de NetworkListener | void | Insère ou met à jour les objets du Modèle à chaque message reçu. `onVoteEnregistre` met à jour les votes de la battle et passe `aDejaVote` à vrai ; `onRecommandationMiseAJour` met à jour `nbRecommandations` de la carte lorsque le compteur est fourni. |

## 3. Couche réseau

Cette couche rassemble tout ce qui concerne la communication avec le serveur. Elle ne fait partie d'aucun des trois éléments du MVC : elle ne connaît ni la Vue ni les événements de l'utilisateur, et ne contient aucune règle métier.

### 3.1. Messages du protocole utilisés par le client

Le client utilise toutes les requêtes et tous les messages poussés décrits dans [`socket.md`](./socket.md) §3 ; ils ne sont pas recopiés ici. Le format (une ligne par message, champs séparés par `|`, sans échappement) y est justifié en §2. Quelques points concernent seulement le client :

- un `imageUrl` ou un `creditImage` vide est converti en `null` dans `Carte` ;
- `OK_BATTLE` ne contient pas le créateur de la battle : c'est `pseudoCourant` ;
- la `nouvelleValeur` de `OK_RECOMMEND` et `OK_REPUDIATE` met à jour `nbRecommandations` ; pour un `REC` poussé, c'est le `CARD` qui suit qui met à jour le compteur ;
- le sceau de `OK_AUTHENTICATE` n'est connu que du demandeur (section 2.5).

### 3.2. Classe NetworkClient

`NetworkClient` gère la socket TCP vers le serveur C : envoi des demandes et réception des réponses. Elle ne bloque jamais le thread JavaFX : la lecture se fait sur un thread dédié, les écritures passent par un exécuteur mono-thread, et les résultats sont publiés aux écouteurs via un exécuteur de notification (`Platform::runLater` en production, exécution directe dans les tests, ce qui permet de la tester sans toolkit JavaFX). Elle centralise tous les échanges réseau du client en un point unique.

| Attribut | Type | Description |
|---|---|---|
| socket | Socket | Connexion TCP vers le serveur C (port 8000 par défaut). |
| adresseIp | String | Adresse IP du serveur. |
| port | int | Port du serveur. |
| connecte | boolean | Indique si la socket est ouverte. |
| pseudoCourant | String | Pseudo de l'utilisateur connecté, mémorisé après le login. |
| threadEcoute | Thread | Thread dédié à la lecture des messages entrants. |
| executeurEnvoi | ExecutorService | Exécuteur mono-thread pour les écritures sur la socket. |
| executeurNotification | Executor | Exécuteur sur lequel les écouteurs sont notifiés (`Platform::runLater` en production). |
| protocole | ProtocoleClient | Encodage et décodage des messages. |
| ecouteurs | List\<NetworkListener\> | Écouteurs enregistrés (patron observateur). |

| Méthode | Retour | Description |
|---|---|---|
| NetworkClient(Executor executeurNotification) | - | Constructeur : l'exécuteur de notification est injecté. |
| connecter(String adresseIp, int port) | boolean | Ferme d'abord toute socket déjà ouverte, puis ouvre la socket et démarre le thread d'écoute. Exécutée dans une `Task`. |
| deconnecter() | void | Ferme la socket, arrête le thread et libère les ressources. Une fermeture volontaire ne déclenche pas `onConnexionPerdue()`. |
| estConnecte() | boolean | Indique si la socket est ouverte. |
| envoyerLogin(String pseudo, String motDePasse) | void | Envoie `LOGIN`. |
| envoyerInscription(String pseudo, String motDePasse) | void | Envoie `REGISTER`. |
| envoyerDemandeContexte() | void | Envoie `GET_CONTEXT`, après le login et après les demandes de listes (`LIST_CARDS`, `LIST_USERS`). |
| envoyerDemandeListeCartes() | void | Envoie `LIST_CARDS`. |
| envoyerDemandeListeUtilisateurs() | void | Envoie `LIST_USERS`. |
| envoyerCreationCarte(String titre, String ville, String pays, String description, String imageUrl, String creditImage) | void | Envoie `CREATE_CARD`. |
| envoyerRecommandation(int carteId) | void | Envoie `RECOMMEND`. |
| envoyerRepudiation(int carteId) | void | Envoie `REPUDIATE`. |
| envoyerLancementBattle(int carteAId, int carteBId) | void | Envoie `START_BATTLE`. |
| envoyerVoteBattle(int battleId, int carteId) | void | Envoie `VOTE_BATTLE`. |
| envoyerDemandeLegitimation(int carteId) | void | Envoie `LEGITIMATE`. |
| envoyerRevendication(int carteId) | void | Envoie `CLAIM`. |
| envoyerAuthentification(int carteId) | void | Envoie `AUTHENTICATE`. |
| envoyerDesactivation(int carteId), envoyerReactivation(int carteId) | void | Envoient `DEACTIVATE` et `ACTIVATE`. |
| ajouterEcouteur(NetworkListener ecouteur), retirerEcouteur(NetworkListener ecouteur) | void | Gèrent la liste des écouteurs. Un contrôleur se désinscrit en quittant son écran pour éviter les fuites mémoire et les notifications en double. |
| boucleLecture() | void | Lit les messages ligne par ligne sur `threadEcoute`. Appelle `onConnexionPerdue()` si la socket se ferme sans que la fermeture soit volontaire. |
| traiterMessageEntrant(String ligne) | void | Fait décoder la ligne par `ProtocoleClient`, puis notifie les écouteurs concernés via `executeurNotification`. Pour `OK_BATTLE`, le créateur est `pseudoCourant`. Pour `SERVER_SHUTDOWN`, appelle `onServeurArrete()` puis ferme la socket sans appeler `onConnexionPerdue()`. |
| envoyerMessageBrut(String ligne) | void | Écrit la ligne, terminée par `\n`, sur la socket via `executeurEnvoi`. |

Si l'encodage d'une requête échoue (argument contenant `|` ou un caractère de contrôle), `NetworkClient` n'envoie rien et notifie `onErreurRecue` avec une `ErreurReseau` locale (code 422, « Caractère interdit »), sans lever d'exception vers l'interface.

### 3.3. Interface NetworkListener

Cette interface définit le contrat de notification entre `NetworkClient` et ses écouteurs (`ClientState`, `ClientApplication` et contrôleurs). `NetworkClient` notifie ainsi sans connaître le type concret des écouteurs (patron observateur). Toutes les méthodes renvoient `void`, sont appelées sur le thread JavaFX et ont un corps vide par défaut : chaque écouteur ne redéfinit que les événements qui le concernent.

| Méthode | Appelée quand | Effet sur l'interface |
|---|---|---|
| onLoginReussi(Utilisateur utilisateur) | Le login est accepté (`OK_LOGIN`). | Passage au tableau de bord. |
| onInscriptionReussie(String pseudo) | Le compte est créé (`OK_REGISTER`). | Fermeture de la socket d'inscription, retour à l'écran de connexion. |
| onContexteRestaure() | Le contexte est entièrement reçu (`CONTEXT_END`). | Les listes sont complètes, l'indicateur de chargement disparaît. |
| onCarteCreee(Carte carte) | Le serveur confirme la création demandée par ce client (`OK_CARD`). | Ajout de la carte, fermeture de l'écran de création. |
| onCarteRecue(Carte carte) | Une carte est créée ou modifiée, y compris par un autre utilisateur (`CARD`). | Ajout ou mise à jour de la carte, sans effet sur l'écran de création. |
| onUtilisateurMisAJour(Utilisateur utilisateur) | Un utilisateur se connecte, se déconnecte ou change de valeur (`USER`). | Mise à jour de la liste des utilisateurs connectés. |
| onRecommandationMiseAJour(Recommandation recommandation, Integer nbRecommandationsCarte) | Une recommandation est donnée ou répudiée (`OK_RECOMMEND`, `OK_REPUDIATE`, `REC`). `nbRecommandationsCarte` vaut `nouvelleValeur` pour les `OK_*` et `null` pour `REC`. | Valeur de la carte mise à jour, bouton basculé entre Recommander et Répudier. |
| onActionCarteAcceptee(ActionCarte action) | Une légitimation, revendication ou authentification est acceptée (`OK_LEGITIMATE`, `OK_CLAIM`, `OK_AUTHENTICATE`, `ACTION`). | Boutons mis à jour, badge « Vérifié », sceau affiché s'il est connu, carte ajoutée à « Mes cartes ». |
| onStatutCarteModifie(int carteId, StatutCarte statut) | Une carte est désactivée ou réactivée (`OK_DEACTIVATE`, `OK_ACTIVATE`). | Statut mis à jour, boutons Désactiver et Réactiver basculés. |
| onBattleMiseAJour(Battle battle) | Une battle est lancée ou évolue (`OK_BATTLE`, `BATTLE` en cours). | Scores et temps restant mis à jour ; notification par `ClientApplication` si une battle est lancée sur une carte de l'utilisateur. |
| onVoteEnregistre(int battleId, int votesA, int votesB) | Le serveur confirme le vote de ce client (`OK_VOTE`). | Scores mis à jour, boutons de vote désactivés. |
| onVoteRestaure(int battleId, int carteId) | Le contexte restaure un vote déjà émis par ce client (`VOTE`). | Boutons de vote désactivés. |
| onBattleTerminee(Battle battle) | Une battle passe à l'état TERMINEE (`BATTLE` terminée). | Affichage de l'issue : gagnante, égalité (la nouvelle battle est ouverte à part) ou annulation. |
| onErreurRecue(ErreurReseau erreur) | Le serveur refuse une demande (`ERROR`), ou une erreur locale est détectée avant l'envoi. | Popup ou message d'erreur non bloquant. |
| onServeurArrete() | Le serveur annonce son arrêt (`SERVER_SHUTDOWN`). | Message « Le serveur s'arrête », retour à l'écran de connexion, `ClientState` réinitialisé (par `ClientApplication`, depuis n'importe quel écran). |
| onConnexionPerdue() | La socket se ferme sans demande du client ni annonce d'arrêt. | Retour à l'écran de connexion avec un message de connexion perdue. |

### 3.4. Classe ErreurReseau

Représente le format unique des erreurs, `ERROR|code|message`. Les familles d'erreurs du serveur (`socket.md`, §5) se recouvrent : le code 422 appartient à deux d'entre elles. Le client ne classe donc pas les erreurs par famille. Il les traite toutes de la même façon : une notification non bloquante, sans jamais faire planter l'application, avec un traitement propre à l'écran de connexion pour 401 (identifiants), 408 (délai dépassé), 409 (utilisateur déjà connecté) et 503 (serveur complet ou en arrêt). Une erreur peut aussi être créée localement par le client, par exemple un code 422 pour un caractère interdit détecté avant l'envoi.

| Attribut | Type | Description |
|---|---|---|
| code | int | Code d'erreur (par exemple 422). |
| message | String | Message affichable (par exemple « Carte non active »). |

| Méthode | Retour | Description |
|---|---|---|
| ErreurReseau(int code, String message) | - | Constructeur. |
| getCode(), getMessage() | int / String | Accesseurs. |
| toString() | String | « [code] message ». |

### 3.5. Classe ProtocoleClient

Équivalent côté client du module Protocole du serveur. Elle isole l'encodage et le décodage des messages, ce qui évite de disperser la syntaxe du protocole dans le code et permet de la tester sans socket. `MessageServeur` et `ResultatVote` (identifiant de battle, votes de A et de B) sont de simples objets de transfert.

| Méthode | Retour | Description |
|---|---|---|
| encoder(String commande, String... arguments) | String | Construit la ligne `COMMANDE\|arg1\|arg2`. Il n'y a aucun échappement : un argument contenant `\|` ou un caractère de contrôle est rejeté (`IllegalArgumentException`, interceptée par `NetworkClient`). |
| decoder(String ligne) | MessageServeur | Découpe une ligne reçue en commande et arguments, séparés par `\|`. |
| versUtilisateur(MessageServeur message) | Utilisateur | Convertit `OK_LOGIN` ou `USER`. |
| versCarte(MessageServeur message) | Carte | Convertit `OK_CARD` ou `CARD`. Un `imageUrl` ou un `creditImage` vide devient `null`. |
| versBattle(MessageServeur message, String pseudoCourant) | Battle | Convertit `OK_BATTLE` (le créateur est `pseudoCourant`) ou `BATTLE`. |
| versVote(MessageServeur message) | ResultatVote | Convertit `OK_VOTE`. |
| versRecommandation(MessageServeur message, String pseudoCourant) | Recommandation | Convertit `OK_RECOMMEND`, `OK_REPUDIATE` ou `REC`. |
| versActionCarte(MessageServeur message, String pseudoCourant) | ActionCarte | Convertit `OK_LEGITIMATE`, `OK_CLAIM`, `OK_AUTHENTICATE` (avec le sceau) ou `ACTION`. |
| versNouvelleValeur(MessageServeur message) | Integer | `nouvelleValeur` de `OK_RECOMMEND` et `OK_REPUDIATE`, `null` pour toute autre commande. |
| versErreur(MessageServeur message) | ErreurReseau | Convertit `ERROR`. |
| contientCaractereInterdit(String texte) | boolean | Méthode statique : vrai si le texte contient `\|` ou un caractère de contrôle. |

Les noms des commandes sont des constantes de `ProtocoleClient` (`LOGIN`, `OK_CARD`, `CARD`…), afin que la syntaxe du protocole ne soit écrite qu'à un seul endroit. Un booléen est transmis `true` ou `false` (`1` ou `0` sont aussi acceptés). Toute méthode `vers…` lève `IllegalArgumentException` sur un message mal formé (nombre de champs, entier, valeur d'énumération ou booléen invalide), que `NetworkClient` intercepte.

## 4. Contrôleurs et interfaces graphiques

Chaque contrôleur construit lui-même sa vue en Java (instanciation des composants, mise en page, gestionnaires d'événements), puis délègue les échanges avec le serveur à `NetworkClient` et affiche les données de `ClientState`. Aucun contrôleur n'accède à la socket ni n'applique de règle métier. Lorsqu'il quitte son écran, un contrôleur se retire de la liste des écouteurs.

**Éléments communs.** Pour ne pas les répéter, les tableaux qui suivent omettent ce que possède chaque contrôleur :

- les attributs `racine` (conteneur de la vue, `VBox` ou `BorderPane`), `application` (navigation), `networkClient` et, sauf pour la connexion, l'inscription et la création de carte, `clientState` ;
- les méthodes `construireInterface()`, qui assemble les composants, et `getRacine()`, qui renvoie la racine à placer dans la Scene ;
- le callback `onErreurRecue(ErreurReseau)`, qui affiche une popup via `AlerteUtil`, sauf lorsqu'un traitement particulier est indiqué.

### 4.0. Correspondance entre les écrans de la maquette et les classes

Les maquettes et la charte graphique fixent un menu latéral à **quatre entrées** : Dashboard, Mes cartes, Explorer les cartes, Mes recommandations. Le profil s'ouvre depuis le bouton pseudo situé en haut à droite de chaque écran. Chaque entrée correspond à un contrôleur distinct ; le menu et le bouton pseudo sont fournis par le composant `BarreNavigation` (section 4.11), commun à tous ces écrans.

| Écran de la maquette | Fichier de `maquettage/` | Classe |
|---|---|---|
| Login | `page_connexion_inscription.png` | `ConnexionController` |
| Inscription et confirmation de création de compte | `page_connexion_inscription.png`, `page_inscription.png` | `InscriptionController` |
| **Dashboard** : aperçu de mes cartes, battles, utilisateurs connectés | `dashboard.png` | `DashboardController` |
| Dashboard, panneau « Utilisateurs connectés » | `dashboard.png` | Panneau de `DashboardController` |
| Dashboard, panneau « Battles » avec filtres En cours / Terminées / Mes battles | `dashboard.png` | Panneau de `DashboardController` |
| **Mes cartes** : filtres Toutes / Créées par moi / Authentifiées / Revendiquées, bouton Nouvelle carte | `mes_cartes.png` | `MesCartesController` |
| **Explorer les cartes** : recherche, boutons Recommander et Détail par carte | `exploration_cartes.png` | `ListeCartesController` |
| **Mes recommandations** : tableau Carte / Propriétaire / Statut / Action | `recommendation.png` | `RecommandationsController` |
| Profil (ouvert depuis le pseudo) | `profil.png` | `ProfilController` |
| Détail d'une carte | `details_cartes.png` | `DetailCarteController` |
| Créer une carte | `creation_carte.png` | `CreationCarteController` |
| Choix de la carte à affronter | `selection_carte_battle.png` | `DetailCarteController` (boîte de dialogue) |
| Battle (vote en cours) | `dashboard_vote.png`, `battle_en_cours.png` | `BattleController` |
| Résultat de battle (victoire, égalité, annulation) | `resultat_battle.png`, `battle_egalite.png`, `battle_annulee.png` | `BattleController` |
| Revendication, authentification | `revendication.png`, `authentification.png` | `DetailCarteController` (confirmation via `AlerteUtil`) |
| Déconnexion | `deconnexion.png` | `ProfilController` (confirmation via `AlerteUtil`) |
| Modale d'erreur | - | `AlerteUtil` |

Le tableau de bord n'est donc plus un conteneur à onglets : chaque entrée du menu ouvre son propre écran. Les informations exigées par le cahier des charges se répartissent ainsi : cartes créées et possédées (Mes cartes), cartes authentifiées et revendiquées (Mes cartes, filtres), recommandations données et reçues (Mes recommandations), utilisateurs connectés et battles en cours ou terminées (Dashboard), valeur de l'utilisateur (Profil).

Trois écrans ou éléments des maquettes n'ont pas de classe, faute de message de protocole ou de règle métier pour fournir leurs données : la suppression du compte (`suppression_compte.png` ; RM-09 ne prévoit pas de suppression), l'historique des blocs d'une carte (`details_cartes.png`) et l'écran de restauration du contexte (`restauration_contexte.png`). Il n'existe pas non plus de vue « Blockchain » : aucun message du protocole ne transmet les blocs au client, qui n'a pas accès à la blockchain. Le profil (`profil.png`) est réduit aux informations déjà présentes dans `ClientState` (pseudo, valeur, compteurs de cartes et de recommandations, légitimations), sans classement (RM-13), sans l'« Activité récente (blocs) » ni le bouton « Supprimer le compte ». Pendant la restauration du contexte, le tableau de bord affiche un indicateur de chargement indéterminé entre `OK_LOGIN` et `CONTEXT_END`. Ces maquettes seront mises à jour en conséquence.

Le bouton « Lancer une battle » n'est pas proposé dans l'écran Explorer : conformément à `details_cartes.png`, une battle se lance depuis le détail d'une carte (`DetailCarteController`), car le choix de la seconde carte dépend de la première (RM-14).

### 4.1. Classe ClientApplication

Point d'entrée du client. Elle démarre l'application, ouvre la fenêtre principale et gère la navigation en changeant la Scene affichée. Elle instancie un unique `NetworkClient` et un unique `ClientState`, ce qui garantit une seule connexion par client. Elle implémente aussi `NetworkListener` et reste enregistrée comme écouteur permanent, juste après `ClientState`, sans jamais se retirer : elle gère ainsi l'arrêt du serveur, la coupure réseau et la notification de nouvelle battle quel que soit l'écran affiché, alors que les contrôleurs se retirent en quittant leur écran. Quand l'écran courant est la connexion ou l'inscription, elle laisse ces deux contrôleurs gérer leurs propres messages.

| Attribut | Type | Description |
|---|---|---|
| stage | Stage | Fenêtre principale, réutilisée pour tous les écrans. |
| networkClient | NetworkClient | Instance unique de la couche réseau. |
| clientState | ClientState | Instance unique de l'état partagé, enregistrée en premier comme écouteur. |

| Méthode | Retour | Description |
|---|---|---|
| start(Stage stage) | void | Instancie `NetworkClient` (avec `Platform::runLater` comme exécuteur de notification) et `ClientState`, puis affiche l'écran de connexion. |
| stop() | void | Ferme proprement la connexion à la fermeture de la fenêtre. |
| afficherEcran(Parent racine, String titre) | void | Remplace le contenu de la Scene courante. |
| afficherConnexion(), afficherInscription() | void | Affichent les écrans d'accès. |
| afficherDashboard() | void | Affiche le tableau de bord. L'utilisateur courant est dans `ClientState`. |
| afficherMesCartes() | void | Affiche l'écran « Mes cartes ». |
| afficherListeCartes() | void | Affiche l'écran « Explorer les cartes » (toutes les cartes). |
| afficherMesRecommandations() | void | Affiche l'écran « Mes recommandations ». |
| afficherProfil() | void | Affiche le profil de l'utilisateur courant. |
| afficherDetailCarte(Carte carte) | void | Affiche le détail d'une carte. |
| afficherCreationCarte() | void | Affiche le formulaire de création. |
| afficherBattle(Battle battle) | void | Affiche la battle sélectionnée. |
| onServeurArrete() | void | Callback permanent : réinitialise `ClientState`, appelle `deconnecter()`, revient à l'écran de connexion et affiche « Le serveur s'arrête » (`AlerteUtil.afficherInfo`). Sans effet si l'écran courant est la connexion ou l'inscription. |
| onConnexionPerdue() | void | Callback permanent : même traitement avec un message de connexion perdue. Sans effet si l'écran courant est la connexion ou l'inscription. |
| onBattleMiseAJour(Battle battle) | void | Callback permanent : si `clientState.estNouvelleBattleMeConcernant(battle)` est vrai, affiche « Une battle a été lancée sur votre carte » (`AlerteUtil.afficherInfo`). Un seul appelant, car la méthode ne répond « vrai » qu'une fois par battle. |
| main(String[] args) | void | Appelle `Application.launch(...)`. |

### 4.2. Classe ConnexionController

Écran d'accueil : saisie de l'adresse IP, du port, du pseudo et du mot de passe, puis connexion. Le port est pré-rempli à 8000 mais reste modifiable, car le client doit fournir l'adresse et le port du serveur.

| Attribut | Type | Description |
|---|---|---|
| champAdresseIp | TextField | Adresse IP du serveur. |
| champPort | TextField | Port du serveur, pré-rempli à 8000. |
| champPseudo | TextField | Pseudo. |
| champMotDePasse | PasswordField | Mot de passe. |
| labelErreur | Label | Message d'erreur ou de refus (par exemple serveur plein). |
| boutonConnecter | Button | Lance la connexion. |
| lienInscription | Hyperlink | Ouvre l'écran d'inscription. |

| Méthode | Retour | Description |
|---|---|---|
| ConnexionController(ClientApplication application, NetworkClient networkClient) | - | Construit l'interface et s'enregistre comme écouteur. |
| onConnecterClicked() | void | Lit les champs et déclenche la connexion. |
| validerChampsConnexion() | boolean | Contrôle de forme uniquement, via `ValidateurSaisie` : champs non vides, port numérique, absence de `\|` et de caractère de contrôle. |
| lancerConnexionAsync(String ip, int port, String pseudo, String motDePasse) | void | Dans une `Task` : `connecter(ip, port)` (qui ferme toute socket déjà ouverte) puis `envoyerLogin(...)`, sans bloquer l'interface. |
| onInscriptionClicked() | void | Retire l'écouteur et affiche l'écran d'inscription. |
| onLoginReussi(Utilisateur utilisateur) | void | Callback : demande d'abord la liste des cartes et la liste des utilisateurs, puis le contexte (`GET_CONTEXT`), retire l'écouteur, affiche le tableau de bord. Le serveur traitant les requêtes dans l'ordre sur une socket, `CONTEXT_END` arrive après les cartes. |
| onErreurRecue(ErreurReseau erreur) | void | Callback : affiche le message dans `labelErreur`, puis appelle `deconnecter()` si la connexion n'a pas abouti (401, 408, 409, 503), afin de libérer la socket avant un nouvel essai. |
| onServeurArrete() | void | Callback : affiche « Le serveur s'arrête ». |
| onConnexionPerdue() | void | Callback : affiche un message de connexion perdue, sans écraser un message d'erreur déjà affiché (par exemple « Serveur complet »). |

### 4.3. Classe InscriptionController

Écran de création de compte. Il valide la forme des champs avant envoi (mot de passe identique à sa confirmation) ; l'unicité du pseudo est contrôlée par le serveur.

| Attribut | Type | Description |
|---|---|---|
| champAdresseIp, champPort | TextField | Adresse et port du serveur. |
| champPseudo | TextField | Pseudo souhaité. |
| champMotDePasse, champConfirmation | PasswordField | Mot de passe et confirmation. |
| labelErreur | Label | Message d'erreur (par exemple pseudo déjà utilisé). |
| boutonInscrire | Button | Lance l'inscription. |

| Méthode | Retour | Description |
|---|---|---|
| InscriptionController(ClientApplication application, NetworkClient networkClient) | - | Construit l'interface et s'enregistre comme écouteur. |
| onInscrireClicked() | void | Lit les champs et lance l'inscription. |
| validerChampsInscription() | boolean | Via `ValidateurSaisie` : champs non vides, mot de passe identique à sa confirmation, motif du pseudo et longueur du mot de passe (RM-07), absence de `\|` et de caractère de contrôle. |
| lancerInscriptionAsync(String ip, int port, String pseudo, String motDePasse) | void | Dans une `Task` : `connecter(...)` puis `envoyerInscription(...)`. |
| onInscriptionReussie(String pseudo) | void | Callback : appelle `deconnecter()` (la socket d'inscription n'est pas réutilisée pour la connexion), puis retourne à l'écran de connexion. |
| onErreurRecue(ErreurReseau erreur) | void | Callback : affiche l'erreur dans `labelErreur`, puis appelle `deconnecter()`. |
| onRetourConnexionClicked() | void | Retourne à l'écran de connexion. |

### 4.4. Classe DashboardController

Vue d'ensemble affichée après la connexion (`dashboard.png`). Elle regroupe trois panneaux : un aperçu de **Mes cartes** avec le bouton « Nouvelle carte », les **Battles** avec leurs trois filtres (En cours, Terminées, Mes battles) et les **Utilisateurs connectés** avec leur valeur. Les listes complètes des cartes et des recommandations ont leurs propres écrans (`MesCartesController`, `RecommandationsController`), accessibles par le menu latéral.

| Attribut | Type | Description |
|---|---|---|
| barreNavigation | BarreNavigation | Menu latéral et bouton pseudo (entrée active : Dashboard). |
| vueMesCartes | ListView\<Carte\> | Aperçu lié à `clientState.getMesCartes()`. |
| vueBattles | ListView\<Battle\> | Liée à `clientState.getBattles()` à travers un filtre. |
| filtreBattles | ToggleGroup | Choix du filtre des battles : en cours, terminées ou « mes battles ». |
| vueUtilisateurs | ListView\<Utilisateur\> | Liée à `clientState.getUtilisateursConnectes()`. |
| indicateurChargement | ProgressIndicator | Indicateur indéterminé affiché jusqu'à la réception du contexte (`CONTEXT_END`). |
| boutonNouvelleCarte | Button | Ouvre la création de carte. |

| Méthode | Retour | Description |
|---|---|---|
| DashboardController(ClientApplication application, NetworkClient networkClient, ClientState clientState) | - | Construit l'interface, lie les listes et s'enregistre comme écouteur. Lit `clientState.isContexteRestaure()` pour afficher ou masquer l'indicateur de chargement : le callback `onContexteRestaure` seul serait perdu si `CONTEXT_END` arrivait pendant qu'un autre écran est affiché. |
| lierListes() | void | Lie chaque `ListView` à la liste correspondante de `ClientState`. |
| filtrerBattles(String filtre) | void | Applique le filtre des battles (« EN_COURS », « TERMINEES » ou « MES_BATTLES »). |
| onNouvelleCarteClicked() | void | Affiche le formulaire de création. |
| onCarteSelectionnee(Carte carte) | void | Affiche le détail de la carte. |
| onOuvrirBattleClicked(Battle battle) | void | Affiche la battle sélectionnée. |
| onContexteRestaure() | void | Callback : masque l'indicateur de chargement. |

### 4.5. Classe ListeCartesController

Écran « Explorer les cartes » (`exploration_cartes.png`) : toutes les cartes visibles sur la plateforme, parmi lesquelles l'utilisateur choisit celles qu'il recommande. Chaque carte affiche son image, son titre, sa ville, son pays, son propriétaire et sa valeur, avec deux boutons : **Recommander** et **Détail**. Un champ de recherche (« Nom de ville ») filtre la liste par ville ou pays ; il n'y a pas d'autre filtre. Aucun bouton « Battle » n'est proposé ici : la battle se lance depuis le détail de la carte (section 4.0).

| Attribut | Type | Description |
|---|---|---|
| barreNavigation | BarreNavigation | Menu latéral et bouton pseudo (entrée active : Explorer les cartes). |
| champRecherche | TextField | Filtre par ville ou pays. |
| listeFiltree | FilteredList\<Carte\> | Vue filtrée de `clientState.getCartes()`. |
| vueCartes | ListView\<Carte\> | Affichage des cartes, avec un bouton Recommander et un bouton Détail par carte. |

| Méthode | Retour | Description |
|---|---|---|
| ListeCartesController(ClientApplication application, NetworkClient networkClient, ClientState clientState) | - | Construit l'interface, s'enregistre et demande la liste des cartes. |
| filtrerCartes(String texte) | void | Met à jour le filtre de `listeFiltree`. |
| onDetailClicked(Carte carte) | void | Affiche le détail de la carte. |
| onRecommanderClicked(Carte carte) | void | Appelle `envoyerRecommandation(carte.getId())`. Bouton désactivé si la carte n'est pas active ou déjà recommandée par l'utilisateur (aide visuelle). |

### 4.6. Classe DetailCarteController

Écran regroupant les actions possibles sur une carte : recommander, répudier, demander une légitimation, revendiquer, authentifier, désactiver, réactiver et lancer une battle. L'état des boutons est mis à jour à partir de `ClientState` pour guider l'utilisateur, mais c'est le serveur qui accepte ou refuse chaque action.

L'image de la carte est chargée en arrière-plan (`new Image(url, true)`) pour ne jamais bloquer le thread JavaFX ; une image de remplacement s'affiche si le chargement échoue, et le crédit de l'image est toujours affiché.

| Attribut | Type | Description |
|---|---|---|
| carteCourante | Carte | Carte affichée. |
| imageCarte | ImageView | Image de la carte, chargée en arrière-plan. |
| labelTitre, labelVille, labelPays, labelDescription, labelCreditImage | Label | Données descriptives et crédit de l'image. |
| labelProprietaire, labelCreateur | Label | Pseudos du propriétaire et du créateur. |
| labelNbRecommandations | Label | Nombre de recommandations. |
| badgeStatut, badgeVerifie | Label | Statut de la carte et badge « Vérifié ». |
| labelSceau | Label | Sceau d'authenticité, affiché s'il est connu (authentification faite par l'utilisateur courant). |
| boutonRecommander, boutonRepudier | Button | Actions de recommandation. |
| boutonLegitimer, boutonRevendiquer, boutonAuthentifier | Button | Actions liées à la légitimité. |
| boutonDesactiver, boutonReactiver | Button | Désactivation (propriétaire légitimé) et réactivation (propriétaire) de la carte. |
| boutonLancerBattle | Button | Lance une battle contre une autre carte. |

| Méthode | Retour | Description |
|---|---|---|
| DetailCarteController(ClientApplication application, NetworkClient networkClient, ClientState clientState, Carte carte) | - | Construit l'interface et s'enregistre comme écouteur. |
| afficherCarte(Carte carte) | void | Met à jour tous les champs à partir de la carte. |
| mettreAJourBoutons() | void | Active ou désactive les boutons selon l'état de la carte et de l'utilisateur (aide visuelle). |
| onRecommanderClicked(), onRepudierClicked() | void | Appellent `envoyerRecommandation` ou `envoyerRepudiation`. |
| onLegitimerClicked() | void | Appelle `envoyerDemandeLegitimation(...)`. |
| onRevendiquerClicked() | void | Demande confirmation (`AlerteUtil.afficherConfirmation`), puis appelle `envoyerRevendication(...)`. |
| onAuthentifierClicked() | void | Demande confirmation (`AlerteUtil.afficherConfirmation`), puis appelle `envoyerAuthentification(...)`. |
| onDesactiverClicked(), onReactiverClicked() | void | Appellent `envoyerDesactivation(...)` ou `envoyerReactivation(...)`. Le bouton Désactiver est actif si l'utilisateur est propriétaire, légitimé (`estLegitime`) et la carte `ACTIVE` (RM-22) ; le bouton Réactiver est actif si l'utilisateur est propriétaire et la carte `INACTIVE` (aide visuelle). |
| onLancerBattleClicked() | void | Propose le choix d'une seconde carte, puis appelle `envoyerLancementBattle(...)`. La liste proposée est filtrée à partir de `ClientState.getCartes()` : cartes actives, du même pays (comparaison sans tenir compte des espaces superflus ni de la casse ASCII), d'un autre propriétaire et non engagées dans une battle en cours (RM-14, aide visuelle). |
| onBattleMiseAJour(Battle battle) | void | Callback : si la battle concerne la carte courante et que son créateur est l'utilisateur courant (réponse à `START_BATTLE`), appelle `application.afficherBattle(battle)`. |
| onCarteRecue(Carte carte) | void | Callback : rafraîchit l'affichage si c'est la carte courante. |
| onRecommandationMiseAJour(Recommandation recommandation, Integer nbRecommandationsCarte) | void | Callback : met à jour le compteur et les boutons. |
| onActionCarteAcceptee(ActionCarte action) | void | Callback : met à jour les boutons, le badge et le sceau si connu. |
| onStatutCarteModifie(int carteId, StatutCarte statut) | void | Callback : met à jour le statut affiché et les boutons. |
| onRetourClicked() | void | Se retire des écouteurs et revient à l'écran précédent. |

### 4.7. Classe CreationCarteController

Formulaire de création d'une carte. Il reste ouvert en cas de refus pour permettre une correction, et se ferme automatiquement dès que le serveur confirme la création.

| Attribut | Type | Description |
|---|---|---|
| champTitre, champVille, champPays | TextField | Titre, ville et pays. |
| champDescription | TextArea | Description. Un `TextFormatter` supprime à la saisie les retours à la ligne et les `\|`, interdits par RM-01. |
| champImageUrl | TextField | URL `http(s)` de l'image (facultative). |
| champCreditImage | TextField | Crédit de l'image, obligatoire si une image est fournie. |
| labelErreur | Label | Refus renvoyé par le serveur. |
| boutonValider, boutonAnnuler | Button | Validation et annulation. |

| Méthode | Retour | Description |
|---|---|---|
| CreationCarteController(ClientApplication application, NetworkClient networkClient) | - | Construit l'interface et s'enregistre comme écouteur. |
| onValiderCreationClicked() | void | Lit les champs et lance l'envoi. |
| validerChampsSaisie() | boolean | Contrôle de forme (aide visuelle) via `ValidateurSaisie` : champs obligatoires renseignés, limites par champ de RM-01 respectées, crédit présent si et seulement si une image est fournie, absence de `\|` et de caractère de contrôle, et taille estimée de l'action sérialisée inférieure ou égale à 1023 octets UTF-8 (compteur d'octets). L'estimation ajoute 30 octets de marge pour la fonction, l'identifiant de carte attribué par le serveur et les séparateurs, ainsi que la longueur du pseudo : le serveur reste seul juge. |
| envoyerDemandeCreationAsync(String titre, String ville, String pays, String description, String imageUrl, String creditImage) | void | Appelle `envoyerCreationCarte(...)` sans bloquer l'interface. |
| onCarteCreee(Carte carte) | void | Callback (`OK_CARD`) : ferme la vue, la carte reçue étant la réponse à la demande de cet écran. |
| onErreurRecue(ErreurReseau erreur) | void | Callback : met à jour `labelErreur` sans fermer la vue. |
| onAnnulerClicked() | void | Se retire des écouteurs et revient à l'écran précédent. |

### 4.8. Classe BattleController

Affiche une battle, permet de voter et présente le résultat. Les deux cartes sont retrouvées dans `ClientState`. Le compte à rebours est géré localement par une `Timeline` JavaFX, à partir de la valeur `temps` reçue (la durée est configurable, 60 secondes par défaut), plutôt que par un message du serveur à chaque seconde (le serveur ne pousse le temps restant que ponctuellement, par exemple avec chaque message `BATTLE`) ; le décompte est resynchronisé à chaque message `BATTLE` reçu, et le serveur reste seul à décider de la clôture et du résultat.

| Attribut | Type | Description |
|---|---|---|
| battleCourante | Battle | Battle affichée. |
| labelCarteA, labelCarteB | Label | Titre, ville et pays des deux cartes (les doublons de ville étant autorisés, la ville seule ne suffit pas à les distinguer). |
| labelProprietaireA, labelProprietaireB | Label | Propriétaires des deux cartes. |
| imageCarteA, imageCarteB | ImageView | Images des deux cartes, chargées en arrière-plan. |
| labelCreateurBattle | Label | Pseudo de l'utilisateur qui a lancé la battle. |
| labelVotesA, labelVotesB | Label | Votes de chaque carte. |
| labelTempsRestant | Label | Temps restant avant clôture. |
| labelMessageVote | Label | Raison pour laquelle le vote est impossible (« Vous avez déjà voté », « Vous ne pouvez pas voter, vous possédez l'une des cartes », vote hors délai). |
| labelResultat | Label | Carte gagnante ou égalité, visible à la fin. |
| boutonVoterA, boutonVoterB | Button | Votes pour la carte A ou B. |
| compteARebours | Timeline | Décrémente le temps restant chaque seconde. |

| Méthode | Retour | Description |
|---|---|---|
| BattleController(ClientApplication application, NetworkClient networkClient, ClientState clientState, Battle battle) | - | Construit l'interface et s'enregistre comme écouteur. |
| afficherBattle(Battle battle) | void | Met à jour cartes, propriétaires, images, scores, temps restant et boutons. |
| demarrerCompteARebours() | void | Lance la `Timeline` (un tick par seconde, appelle `decrementerTemps()`). |
| mettreAJourBoutonsVote() | void | Désactive les boutons si l'utilisateur a déjà voté, si la battle est terminée ou si l'utilisateur possède l'une des deux cartes engagées (RM-15, aide visuelle), et renseigne `labelMessageVote`. |
| onVoterCarteAClicked(), onVoterCarteBClicked() | void | Appellent `envoyerVoteBattle(...)`. |
| onBattleMiseAJour(Battle battle) | void | Callback : met à jour scores et temps restant. |
| onVoteEnregistre(int battleId, int votesA, int votesB) | void | Callback : met à jour les scores et désactive les boutons de vote si la battle affichée est concernée. |
| onBattleTerminee(Battle battle) | void | Callback : arrête le compte à rebours et affiche l'issue (`typeFin`) : gagnante, égalité avec renvoi vers la nouvelle battle, ou annulation. |
| onErreurRecue(ErreurReseau erreur) | void | Callback : popup (par exemple vote hors délai). Pour le code 409 « Vote déjà enregistré » sur la battle affichée, passe `aDejaVote` à vrai, désactive les boutons de vote et renseigne `labelMessageVote` (« Vous avez déjà voté »). |
| onRetourClicked() | void | Arrête la `Timeline`, se retire des écouteurs et revient à l'écran précédent. |

### 4.9. Classe utilitaire AlerteUtil

Centralise l'affichage des refus, des erreurs et des confirmations, afin de ne pas dupliquer le même code dans chaque contrôleur. Les notifications sont non bloquantes : l'application continue de fonctionner après un refus.

| Méthode | Retour | Description |
|---|---|---|
| afficherErreur(ErreurReseau erreur) | void | Affiche une popup avec le code et le message. |
| afficherInfo(String message) | void | Affiche une information. |
| afficherConfirmation(String titre, String message) | boolean | Affiche une fenêtre de confirmation (revendiquer, authentifier, se déconnecter) et renvoie vrai si l'utilisateur confirme. |

### 4.10. Classe utilitaire ValidateurSaisie

Regroupe les contrôles de forme des champs saisis. Elle ne dépend ni de JavaFX ni du réseau et se teste donc avec JUnit seul. Ces contrôles sont une aide visuelle : le serveur reste seul juge.

| Méthode | Retour | Description |
|---|---|---|
| validerPseudo(String pseudo) | boolean | 3 à 32 caractères parmi `A-Z a-z 0-9 _ . -` (RM-07). |
| validerMotDePasse(String motDePasse) | boolean | 8 à 64 caractères, sans `\|` ni caractère de contrôle (RM-07). |
| contientCaractereInterdit(String texte) | boolean | Vrai si le texte contient `\|` ou un caractère de contrôle. |
| validerCarte(String titre, String ville, String pays, String description, String imageUrl, String creditImage) | List\<String\> | Liste des erreurs de saisie (vide si la saisie est correcte) : champs obligatoires, limites de RM-01, crédit présent si et seulement si une image est fournie, caractères interdits. |
| estimerTailleOctets(String pseudo, String titre, String ville, String pays, String description, String imageUrl, String creditImage) | int | Estimation de la taille sérialisée de l'action de création, en octets UTF-8, marge de 30 octets comprise. |

### 4.11. Classe BarreNavigation

Composant commun aux écrans Dashboard, Mes cartes, Explorer les cartes, Mes recommandations et Profil (et réutilisé par le détail d'une carte). Il fournit le menu latéral à quatre entrées et le bouton pseudo qui ouvre le profil. Il ne contient aucune logique réseau : chaque clic appelle une méthode de navigation de `ClientApplication`.

| Attribut | Type | Description |
|---|---|---|
| menuLateral | VBox | Menu latéral : Dashboard, Mes cartes, Explorer les cartes, Mes recommandations. |
| boutonPseudo | Button | Affiche le pseudo de l'utilisateur courant et ouvre le profil. |
| entreeActive | String | Entrée mise en évidence selon l'écran affiché. |

| Méthode | Retour | Description |
|---|---|---|
| BarreNavigation(ClientApplication application, ClientState clientState, String entreeActive) | - | Construit le menu et le bouton pseudo. |
| getMenuLateral() | VBox | Retourne le menu latéral à placer à gauche de l'écran. |
| getBoutonPseudo() | Button | Retourne le bouton pseudo à placer dans l'en-tête. |
| onEntreeClicked(String entree) | void | Appelle `afficherDashboard()`, `afficherMesCartes()`, `afficherListeCartes()` ou `afficherMesRecommandations()`. |
| onPseudoClicked() | void | Appelle `afficherProfil()`. |

### 4.12. Classe MesCartesController

Écran « Mes cartes » (`mes_cartes.png`). Il liste les cartes créées ou possédées par l'utilisateur, avec quatre filtres : **Toutes**, **Créées par moi**, **Authentifiées** et **Revendiquées**, et le bouton « Nouvelle carte ». Chaque carte affiche son titre, la mention « Créée par moi » le cas échéant, le badge « Vérifié », sa ville, son pays, son statut et sa valeur.

| Attribut | Type | Description |
|---|---|---|
| barreNavigation | BarreNavigation | Menu latéral et bouton pseudo (entrée active : Mes cartes). |
| filtreCartes | ToggleGroup | Choix du filtre : toutes, créées par moi, authentifiées, revendiquées. |
| vueCartes | ListView\<Carte\> | Cartes filtrées. |
| boutonNouvelleCarte | Button | Ouvre la création de carte. |

| Méthode | Retour | Description |
|---|---|---|
| MesCartesController(ClientApplication application, NetworkClient networkClient, ClientState clientState) | - | Construit l'interface et s'enregistre comme écouteur. |
| filtrerCartes(String filtre) | void | « TOUTES » : `getMesCartes()` ; « CREEES_PAR_MOI » : cartes de `getMesCartes()` pour lesquelles `estCreeePar(pseudo)` est vrai ; « AUTHENTIFIEES » : `getCartesAuthentifiees()` ; « REVENDIQUEES » : `getCartesRevendiquees()`. |
| onCarteSelectionnee(Carte carte) | void | Affiche le détail de la carte. |
| onNouvelleCarteClicked() | void | Affiche le formulaire de création. |

### 4.13. Classe RecommandationsController

Écran « Mes recommandations » (`recommendation.png`). Un tableau présente, pour chaque recommandation de l'utilisateur, la carte (titre et ville), son propriétaire, le statut de la recommandation (« Active » ou « Répudiée ») et le bouton **Répudier**, absent lorsque la recommandation est déjà répudiée. Une bascule **Données / Reçues** permet aussi de consulter les recommandations reçues par les cartes de l'utilisateur (exigées par le cahier des charges) : la colonne Propriétaire affiche alors le recommandeur et aucune action n'est proposée.

| Attribut | Type | Description |
|---|---|---|
| barreNavigation | BarreNavigation | Menu latéral et bouton pseudo (entrée active : Mes recommandations). |
| bascule | ToggleGroup | Choix entre recommandations données et reçues. |
| tableRecommandations | TableView\<Recommandation\> | Colonnes Carte, Propriétaire (ou recommandeur), Statut, Action. |

| Méthode | Retour | Description |
|---|---|---|
| RecommandationsController(ClientApplication application, NetworkClient networkClient, ClientState clientState) | - | Construit l'interface et s'enregistre comme écouteur. |
| afficherDonnees(), afficherRecues() | void | Lient le tableau à `getRecommandationsDonnees()` ou `getRecommandationsRecues()`. |
| onRepudierClicked(Recommandation recommandation) | void | Appelle `envoyerRepudiation(recommandation.getCarteId())`. |
| onCarteSelectionnee(Carte carte) | void | Affiche le détail de la carte. |

### 4.14. Classe ProfilController

Écran « Mon profil » (`profil.png`), ouvert depuis le bouton pseudo. Il affiche uniquement des données déjà présentes dans `ClientState` : pseudo, valeur de l'utilisateur, nombres de cartes créées, possédées, authentifiées et revendiquées, nombres de recommandations données (actives) et reçues, liste des légitimations, et le bouton **Déconnexion**. Le bouton « Supprimer le compte » et l'« Activité récente (blocs) » des maquettes ne sont pas réalisés (section 4.0).

| Attribut | Type | Description |
|---|---|---|
| barreNavigation | BarreNavigation | Menu latéral et bouton pseudo. |
| labelPseudo, labelValeur | Label | Pseudo et valeur de l'utilisateur courant. |
| labelNbCartesCreees, labelNbCartesPossedees, labelNbCartesAuthentifiees, labelNbCartesRevendiquees | Label | Compteurs de cartes. |
| labelNbRecommandationsDonnees, labelNbRecommandationsRecues | Label | Compteurs de recommandations (actives pour les données). |
| vueLegitimations | ListView\<Carte\> | Liée à `clientState.getMesLegitimations()`. |
| boutonDeconnexion | Button | Déconnexion après confirmation. |

| Méthode | Retour | Description |
|---|---|---|
| ProfilController(ClientApplication application, NetworkClient networkClient, ClientState clientState) | - | Construit l'interface, lie les compteurs et s'enregistre comme écouteur. |
| mettreAJourCompteurs() | void | Recalcule les compteurs à partir de `ClientState`. |
| onDeconnexionClicked() | void | Demande confirmation (`AlerteUtil.afficherConfirmation`), puis déconnecte, réinitialise `ClientState` et retourne à la connexion. |

## 5. Concurrence et fluidité de l'interface

Le client utilise quatre types d'exécution, avec une règle simple : **les données du Modèle ne sont modifiées que sur le thread JavaFX**.

| Exécution | Rôle | Interaction avec l'interface |
|---|---|---|
| Thread JavaFX | Affichage, événements, `ClientState`, contrôleurs. | Ne fait jamais d'appel réseau bloquant. |
| `threadEcoute` | Lit les messages du serveur ligne par ligne. | Publie chaque résultat via l'exécuteur de notification (`Platform::runLater` en production). |
| `executeurEnvoi` | Écrit les requêtes sur la socket, dans l'ordre. | Les contrôleurs reviennent immédiatement après l'appel. |
| `Task` JavaFX | Établit la connexion (opération lente). | Le résultat revient sur le thread JavaFX. |

Comme `ClientState` n'est touchée que par le thread JavaFX, aucun verrou n'est nécessaire côté client. Les images des cartes sont chargées en arrière-plan par JavaFX (`new Image(url, true)`) et n'occupent jamais le thread JavaFX.

## 6. Gestion des erreurs et déconnexions

| Situation | Détection | Comportement du client |
|---|---|---|
| Message mal formé ou commande inconnue (erreur de protocole) | `ERROR` | Popup non bloquante. |
| Règle non respectée : carte inactive, droits insuffisants, vote déjà émis (erreur métier) | `ERROR` | Popup ou message dans le formulaire concerné, l'écran reste utilisable. |
| Identifiants invalides ou connexion requise (401) | `ERROR` | Message dans `labelErreur` de l'écran de connexion ; `deconnecter()` libère la socket avant un nouvel essai. |
| Délai d'authentification dépassé (408) | `ERROR` puis fermeture de la socket | Message dans `labelErreur`, retour à l'écran de connexion, socket libérée. |
| Utilisateur déjà connecté (409) | `ERROR` puis fermeture de la socket côté client | Message dans `labelErreur` de l'écran de connexion, socket libérée par `deconnecter()`. |
| Serveur plein ou refus de connexion (503) | `ERROR` à la connexion | Message dans `labelErreur` de l'écran de connexion, conservé malgré la fermeture de socket qui suit. |
| Argument contenant `\|` ou un caractère de contrôle | Exception à l'encodage | Aucun envoi ; notification locale (code 422, « Caractère interdit »). |
| Arrêt du serveur | `SERVER_SHUTDOWN` | `onServeurArrete()` de `ClientApplication` : message « Le serveur s'arrête », fermeture de la socket, retour à l'écran de connexion, `ClientState` réinitialisé. |
| Coupure réseau | Fermeture de la socket sans `SERVER_SHUTDOWN` | `onConnexionPerdue()` de `ClientApplication` : message de connexion perdue puis retour à l'écran de connexion, `ClientState` réinitialisé. |
| Fermeture volontaire | Action de l'utilisateur | `deconnecter()` libère la socket et arrête les threads, sans déclencher `onConnexionPerdue()`. |

## 7. Tests

Le Modèle, `ProtocoleClient` et `ValidateurSaisie` ne dépendent ni de JavaFX ni du réseau. `ClientState` utilise les collections observables de JavaFX (`javafx.collections`) mais pas le toolkit graphique. `NetworkClient` reçoit son exécuteur de notification par son constructeur, ce qui permet de le tester sans toolkit. Tous sont testés avec JUnit sans lancer d'interface ni de serveur.

| Classe testée | Cas à couvrir |
|---|---|
| Carte, Utilisateur, Battle, Recommandation, ActionCarte | Constructeurs (dont `ActionCarte` avec sceau), `mettreAJour`, `equals` et `hashCode`, `estEgalite()`, `decrementerTemps()` |
| ProtocoleClient | Encodage de chaque commande, décodage de chaque réponse (dont `versVote`, `OK_BATTLE` avec créateur, `OK_AUTHENTICATE` avec sceau, champs d'image vides), rejet d'un argument contenant `\|`, message mal formé |
| ValidateurSaisie | Pseudo et mot de passe conformes ou non, caractères interdits, limites de RM-01, crédit sans image, estimation de la taille en octets avec accents |
| ClientState | Filtres « mes cartes », recommandations données et reçues, `getUtilisateursConnectes`, `estLegitime`, `estNouvelleBattleMeConcernant` (une seule fois, jamais pendant la restauration), `onVoteEnregistre`, `reinitialiser` |
| NetworkClient | Avec une fausse socket et un exécuteur direct : envoi des commandes, réception, appel des écouteurs, ordre des messages rapides, restauration du contexte (`GET_CONTEXT` jusqu'à `CONTEXT_END`), `SERVER_SHUTDOWN`, déconnexion brutale, déconnexion volontaire, reconnexion, erreur d'encodage |
| Contrôleurs | Avec un faux `NetworkClient` : validation des champs, réaction aux callbacks, affichage des refus `ERROR` |

## 8. Diagrammes

Trois diagrammes décrivent le client : le diagramme de classes (structure et dépendances entre le Modèle, l'état partagé, la couche réseau et les contrôleurs), le parcours utilisateur (enchaînement des écrans) et un diagramme de séquence (recommander une carte : échange entre la vue, la couche réseau, le serveur et l'état partagé). Leur code Mermaid est donné en annexe (section 9).

## 9. Annexe

### Code UML

Modèle et état partagé :

```mermaid
classDiagram
    direction LR

    class StatutCarte {
        <<enumeration>>
        ACTIVE
        INACTIVE
        ARCHIVEE
    }
    class EtatBattle {
        <<enumeration>>
        EN_COURS
        TERMINEE
    }
    class TypeFin {
        <<enumeration>>
        VICTOIRE
        TIRAGE_AU_SORT
        EGALITE
        ANNULATION
    }
    class TypeAction {
        <<enumeration>>
        LEGITIMATION
        REVENDICATION
        AUTHENTIFICATION
    }

    class Carte {
        -int id
        -String titre
        -String ville
        -String pays
        -String description
        -String imageUrl
        -String creditImage
        -String proprietaire
        -String createur
        -int nbRecommandations
        -boolean authentifiee
        +mettreAJour(statut, proprietaire, nb, authentifiee)
        +estActive() boolean
        +estPossedeePar(pseudo) boolean
        +estCreeePar(pseudo) boolean
    }

    class Utilisateur {
        -String pseudo
        -int valeur
        -boolean connecte
        +mettreAJour(valeur, connecte)
        +isConnecte() boolean
    }

    class Battle {
        -int id
        -int carteAId
        -int carteBId
        -String createur
        -int votesA
        -int votesB
        -int tempsRestant
        -Integer idBattlePrecedente
        -Integer idGagnant
        -boolean aDejaVote
        +decrementerTemps()
        +estEgalite() boolean
        +estEnCours() boolean
        +mettreAJour(votesA, votesB, temps, etat, typeFin, idGagnant)
    }

    class Recommandation {
        -String utilisateur
        -int carteId
        -boolean active
        +repudier()
        +estDonneePar(pseudo) boolean
    }

    class ActionCarte {
        -String utilisateur
        -int carteId
        -String sceau
        +getSceau() String
    }

    class ClientState {
        -Utilisateur utilisateurCourant
        -boolean contexteRestaure
        -Set~Integer~ battlesNotifiees
        +getCarte(id) Optional~Carte~
        +getMesCartes() ObservableList
        +getRecommandationsDonnees() ObservableList
        +getRecommandationsRecues() ObservableList
        +getUtilisateursConnectes() FilteredList
        +estLegitime(carteId) boolean
        +aRecommande(carteId) boolean
        +estNouvelleBattleMeConcernant(battle) boolean
        +reinitialiser()
    }

    class NetworkListener {
        <<interface>>
    }

    Carte --> StatutCarte : statut
    Battle --> EtatBattle : etat
    Battle --> TypeFin : typeFin
    ActionCarte --> TypeAction : type

    ClientState "1" o-- "*" Carte : cartes
    ClientState "1" o-- "*" Utilisateur : utilisateurs
    ClientState "1" o-- "*" Battle : battles
    ClientState "1" o-- "*" Recommandation : recommandations
    ClientState "1" o-- "*" ActionCarte : actions

    ClientState ..|> NetworkListener : implements
```

Couche réseau, contrôleurs et utilitaires :

```mermaid
classDiagram
    direction TB

    class Application {
        <<javafx>>
    }

    class NetworkListener {
        <<interface>>
        +onLoginReussi(Utilisateur)
        +onInscriptionReussie(String)
        +onContexteRestaure()
        +onCarteCreee(Carte)
        +onCarteRecue(Carte)
        +onUtilisateurMisAJour(Utilisateur)
        +onRecommandationMiseAJour(Recommandation, Integer)
        +onActionCarteAcceptee(ActionCarte)
        +onStatutCarteModifie(int, StatutCarte)
        +onBattleMiseAJour(Battle)
        +onVoteEnregistre(int, int, int)
        +onBattleTerminee(Battle)
        +onErreurRecue(ErreurReseau)
        +onServeurArrete()
        +onConnexionPerdue()
    }

    class NetworkClient {
        -Socket socket
        -String adresseIp
        -int port
        -boolean connecte
        -String pseudoCourant
        -Thread threadEcoute
        -ExecutorService executeurEnvoi
        -Executor executeurNotification
        +connecter(ip, port) boolean
        +deconnecter()
        +envoyerLogin(pseudo, mdp)
        +envoyerInscription(pseudo, mdp)
        +envoyerDemandeContexte()
        +envoyerCreationCarte(...)
        +envoyerRecommandation(carteId)
        +envoyerRepudiation(carteId)
        +envoyerLancementBattle(a, b)
        +envoyerVoteBattle(battleId, carteId)
        +envoyerRevendication(carteId)
        +envoyerAuthentification(carteId)
        +ajouterEcouteur(NetworkListener)
        +retirerEcouteur(NetworkListener)
    }

    class ProtocoleClient {
        +encoder(commande, arguments) String
        +decoder(ligne) MessageServeur
        +versUtilisateur(msg) Utilisateur
        +versCarte(msg) Carte
        +versBattle(msg, pseudo) Battle
        +versVote(msg) ResultatVote
        +versRecommandation(msg, pseudo) Recommandation
        +versActionCarte(msg, pseudo) ActionCarte
        +versErreur(msg) ErreurReseau
    }

    class MessageServeur {
        <<transfert>>
        -String commande
        -List~String~ arguments
    }
    class ResultatVote {
        <<transfert>>
        -int battleId
        -int votesA
        -int votesB
    }
    class ErreurReseau {
        -int code
        -String message
        +getCode() int
        +getMessage() String
    }

    class ClientApplication {
        -Stage stage
        +start(Stage)
        +stop()
        +afficherConnexion()
        +afficherDashboard()
        +afficherMesCartes()
        +afficherListeCartes()
        +afficherMesRecommandations()
        +afficherProfil()
        +afficherDetailCarte(Carte)
        +afficherBattle(Battle)
    }

    class ConnexionController
    class InscriptionController
    class DashboardController
    class MesCartesController
    class ListeCartesController
    class RecommandationsController
    class ProfilController
    class BarreNavigation
    class DetailCarteController
    class CreationCarteController
    class BattleController

    class AlerteUtil {
        <<utilitaire>>
        +afficherErreur(ErreurReseau)
        +afficherInfo(String)
        +afficherConfirmation(titre, message) boolean
    }
    class ValidateurSaisie {
        <<utilitaire>>
        +validerPseudo(String) boolean
        +validerMotDePasse(String) boolean
        +contientCaractereInterdit(String) boolean
        +validerCarte(...) List~String~
        +estimerTailleOctets(...) int
    }

    %% Couche réseau
    NetworkClient "1" o-- "*" NetworkListener : ecouteurs
    NetworkClient --> ProtocoleClient : protocole
    ProtocoleClient ..> MessageServeur : decode
    ProtocoleClient ..> ResultatVote : produit
    ProtocoleClient ..> ErreurReseau : produit

    %% Héritage (extends)
    ClientApplication --|> Application : extends

    %% Implémentation (implements)
    ClientApplication ..|> NetworkListener : implements
    ConnexionController ..|> NetworkListener : implements
    InscriptionController ..|> NetworkListener : implements
    DashboardController ..|> NetworkListener : implements
    MesCartesController ..|> NetworkListener : implements
    ListeCartesController ..|> NetworkListener : implements
    RecommandationsController ..|> NetworkListener : implements
    ProfilController ..|> NetworkListener : implements
    DetailCarteController ..|> NetworkListener : implements
    CreationCarteController ..|> NetworkListener : implements
    BattleController ..|> NetworkListener : implements

    %% Composition
    DashboardController --> BarreNavigation : utilise
    MesCartesController --> BarreNavigation : utilise
    ListeCartesController --> BarreNavigation : utilise
    RecommandationsController --> BarreNavigation : utilise
    ProfilController --> BarreNavigation : utilise

    note for ConnexionController "Chaque contrôleur reçoit ClientApplication,\nNetworkClient (et ClientState sauf Connexion,\nInscription, Création) par son constructeur."
    note for AlerteUtil "Utilisée par ClientApplication, DashboardController,\nMesCartesController, ListeCartesController,\nRecommandationsController, ProfilController,\nDetailCarteController et BattleController."
    note for ValidateurSaisie "Utilisée par ConnexionController,\nInscriptionController et CreationCarteController."
```

Parcours utilisateur :

```mermaid
flowchart TB
    Connexion -->|lien Créer un compte| Inscription
    Inscription -->|OK_REGISTER ou Retour| Connexion
    Connexion -->|OK_LOGIN| Dashboard
    Profil -->|Déconnexion confirmée| Connexion

    Dashboard -->|menu latéral| MesCartes
    Dashboard -->|menu latéral| ListeCartes
    Dashboard -->|menu latéral| MesRecommandations
    MesCartes -->|menu latéral| Dashboard
    ListeCartes -->|menu latéral| Dashboard
    MesRecommandations -->|menu latéral| Dashboard
    Dashboard -->|pseudo| Profil
    MesCartes -->|pseudo| Profil
    ListeCartes -->|pseudo| Profil
    MesRecommandations -->|pseudo| Profil
    Profil -->|menu latéral| Dashboard
    Dashboard --> CreationCarte
    MesCartes --> CreationCarte
    CreationCarte -->|OK_CARD ou Annuler| Dashboard
    Dashboard --> DetailCarte
    MesCartes --> DetailCarte
    ListeCartes --> DetailCarte
    MesRecommandations --> DetailCarte
    DetailCarte -->|Retour| Dashboard
    DetailCarte -->|Lancer une battle| Battle
    Dashboard -->|Ouvrir une battle| Battle
    Battle -->|Retour| Dashboard
    Battle -->|égalité : nouvelle battle| Battle

    Arret{{SERVER_SHUTDOWN ou connexion perdue}} -->|depuis tout écran| Connexion
```

Diagramme de séquence : recommander une carte.

```mermaid
sequenceDiagram
    autonumber
    actor U as Utilisateur
    participant V as DetailCarteController
    participant N as NetworkClient
    participant S as Serveur C
    participant C as ClientState

    U->>V: Clic sur Recommander
    V->>N: envoyerRecommandation(id)
    N->>S: RECOMMEND|id (executeurEnvoi)

    alt Recommandation acceptée
        S-->>N: OK_RECOMMEND|id|nouvelleValeur (threadEcoute)
        N->>C: onRecommandationMiseAJour (thread JavaFX)
        N->>V: onRecommandationMiseAJour (thread JavaFX)
        V-->>U: Compteur mis à jour, bouton Répudier
    else Recommandation refusée
        S-->>N: ERROR|code|message
        N->>V: onErreurRecue
        V-->>U: Popup via AlerteUtil, écran inchangé
    end
```

Pour éviter de surcharger le diagramme, les dépendances vers les trois collaborateurs communs (ClientApplication, NetworkClient et ClientState) ne sont pas dessinées une par une : elles auraient ajouté une vingtaine de flèches qui se croisent. Elles sont décrites ci-dessous.
