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
| Vue et Contrôleur | Chaque contrôleur construit sa vue en Java (méthode `construireInterface()`), gère les événements de l'utilisateur et observe `ClientState`. | `ConnexionController`, `InscriptionController`, `DashboardController`, `ListeCartesController`, `DetailCarteController`, `CreationCarteController`, `BattleController` |
| Validation de saisie | Contrôles de forme des champs saisis (aide visuelle), sans JavaFX, testables isolément. | `ValidateurSaisie` |
| Couche réseau | Gère la socket TCP, encode et décode le protocole, notifie les écouteurs. Elle ne connaît ni la Vue ni les événements de l'utilisateur. | `NetworkClient`, `ProtocoleClient`, `NetworkListener` |

Ce découpage a trois intérêts. Le Modèle est composé de classes simples, testables sans interface ni serveur. Une évolution du protocole reste concentrée dans la couche réseau. Enfin, aucun écran ne manipule de socket : tous les appels au serveur passent par un point unique.

## 2. Modèle de données du client

Les classes du Modèle sont des objets Java simples. Elles reflètent temporairement l'état communiqué par le serveur et ne contiennent aucune règle de validation.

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
| getId(), getTitre(), getVille(), getPays(), getDescription(), getImageUrl(), getCreditImage() | int / String | Accesseurs des données descriptives. |
| getProprietaire(), getCreateur() | String | Pseudos du propriétaire courant et du créateur. |
| getStatut() | StatutCarte | Statut courant. |
| getNbRecommandations() | int | Nombre de recommandations actives. |
| estAuthentifiee() | boolean | Indique si la carte est authentifiée. |
| mettreAJour(StatutCarte statut, String proprietaire, int nbRecommandations, boolean authentifiee) | void | Met à jour l'état local à partir d'un message du serveur. |
| estActive() | boolean | Renvoie `statut == ACTIVE`. Sert à activer ou désactiver les boutons (aide visuelle). |
| estPossedeePar(String pseudo) | boolean | Renvoie vrai si le propriétaire est ce pseudo. Sert à construire « mes cartes ». |
| estCreeePar(String pseudo) | boolean | Renvoie vrai si le créateur est ce pseudo. |
| equals(Object o), hashCode() | boolean / int | Basés uniquement sur `id`. |
| toString() | String | Représentation lisible : « titre (ville, pays) ». |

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
| getPseudo(), getValeur(), isConnecte() | String / int / boolean | Accesseurs. |
| mettreAJour(int valeur, boolean connecte) | void | Met à jour la valeur et l'état de connexion. |
| equals(Object o), hashCode() | boolean / int | Basés uniquement sur `pseudo`. |
| toString() | String | Pseudo et statut de connexion. |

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
| aDejaVote | boolean | Vrai si l'utilisateur courant a déjà voté (désactive les boutons de vote). Passe à vrai à réception de `OK_VOTE`. Le serveur n'envoyant pas le vote déjà émis lors de la restauration du contexte, la valeur est fausse après une reconnexion : le serveur refuse alors le vote avec `409 « Vote déjà enregistré »` et `BattleController` passe `aDejaVote` à vrai (aide visuelle). |

| Méthode | Retour | Description |
|---|---|---|
| Battle(int id, int carteAId, int carteBId, String createur, int tempsRestant) | - | Constructeur au lancement : votes à 0, état EN_COURS. Le créateur est `pseudoCourant` pour `OK_BATTLE` et le champ `createur` pour `BATTLE`. |
| Battle(int id, int carteAId, int carteBId, String createur, int tempsRestant, Integer idBattlePrecedente) | - | Constructeur d'une battle ouverte après une égalité (`idBattlePrecedente` non vide dans `BATTLE`). |
| getId(), getCarteAId(), getCarteBId(), getCreateur() | int / String | Accesseurs. |
| getVotesA(), getVotesB(), getVotesTotal() | int | Votes de chaque carte et leur somme. |
| getTempsRestant() | int | Secondes restantes. |
| decrementerTemps() | void | Retire une seconde sans descendre sous zéro. Appelée par le compte à rebours local de la vue. |
| getEtat() | EtatBattle | État courant. |
| getTypeFin(), getIdBattlePrecedente() | TypeFin / Integer | Issue de la battle (`null` en cours) et battle précédente (`null` si la battle n'a pas été ouverte après une égalité). Le contrôleur retrouve la nouvelle battle d'une égalité en cherchant, dans `clientState.getBattles()`, celle dont `idBattlePrecedente` est l'identifiant de la battle terminée. |
| getIdGagnant() | Integer | Carte gagnante, ou `null`. |
| isADejaVote(), setADejaVote(boolean aDejaVote) | boolean / void | Mémorise le vote de l'utilisateur courant. |
| estEnCours(), estTerminee() | boolean | Comparent `etat` à EN_COURS et TERMINEE. |
| estEgalite() | boolean | Vrai si `typeFin` vaut EGALITE (la battle est close, une nouvelle battle la remplace). |
| mettreAJour(int votesA, int votesB, int tempsRestant, EtatBattle etat, TypeFin typeFin, Integer idGagnant) | void | Met à jour l'état complet à chaque message du serveur. |
| equals(Object o), hashCode() | boolean / int | Basés uniquement sur `id`. |
| toString() | String | Cartes engagées, score et état. |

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
| getUtilisateur(), getCarteId() | String / int | Accesseurs. |
| isActive() | boolean | Indique si la recommandation contribue encore à la valeur de la carte. |
| setActive(boolean active) | void | Met à jour l'état. |
| repudier() | void | Passe `active` à faux, à réception de la confirmation du serveur. |
| estDonneePar(String pseudo) | boolean | Vrai si la recommandation a été émise par ce pseudo. Sert à séparer « données » et « reçues ». |
| equals(Object o), hashCode() | boolean / int | Basés sur le couple (`utilisateur`, `carteId`). |
| toString() | String | Représentation lisible. |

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
| getUtilisateur(), getCarteId(), getType(), getSceau() | String / int / TypeAction | Accesseurs. |
| equals(Object o), hashCode() | boolean / int | Basés sur (`utilisateur`, `carteId`, `type`). |
| toString() | String | Représentation lisible, incluant le type. |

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
| getUtilisateursConnectes() | FilteredList\<Utilisateur\> | Utilisateurs dont `connecte` est vrai, destinée à l'onglet « utilisateurs connectés ». |
| getCarte(int id) | Optional\<Carte\> | Retrouve une carte par son identifiant. |
| getMesCartes() | ObservableList\<Carte\> | Cartes créées ou possédées par l'utilisateur courant. |
| getRecommandationsDonnees() | ObservableList\<Recommandation\> | Recommandations émises par l'utilisateur courant. |
| getRecommandationsRecues() | ObservableList\<Recommandation\> | Recommandations reçues par les cartes de l'utilisateur courant. |
| getCartesAuthentifiees(), getCartesRevendiquees() | ObservableList\<Carte\> | Cartes authentifiées, cartes revendiquées par l'utilisateur. |
| estLegitime(int carteId) | boolean | Vrai si l'utilisateur courant est légitimé sur cette carte (aide visuelle). |
| aRecommande(int carteId) | boolean | Vrai si l'utilisateur courant a une recommandation active sur cette carte. |
| estNouvelleBattleMeConcernant(Battle battle) | boolean | Vrai une seule fois par battle, si l'utilisateur courant possède l'une des deux cartes sans être le créateur, si la battle n'est pas une relance après égalité (`idBattlePrecedente` vide : une relance porte un nouvel identifiant mais la même confrontation), et seulement après la restauration du contexte. Mémorise la battle dans `battlesNotifiees` (pendant la restauration, la battle est mémorisée sans être signalée). |
| reinitialiser() | void | Vide toutes les listes et remet `contexteRestaure` à faux (déconnexion ou reconnexion). |
| callbacks de NetworkListener | void | Insère ou met à jour les objets du Modèle à chaque message reçu. `onVoteEnregistre` met à jour les votes de la battle et passe `aDejaVote` à vrai ; `onRecommandationMiseAJour` met à jour `nbRecommandations` de la carte lorsque le compteur est fourni. |

## 3. Couche réseau

Cette couche rassemble tout ce qui concerne la communication avec le serveur. Elle ne fait partie d'aucun des trois éléments du MVC : elle ne connaît ni la Vue ni les événements de l'utilisateur, et ne contient aucune règle métier.

### 3.1. Messages du protocole utilisés par le client

Le protocole est textuel : un message est une ligne terminée par un retour à la ligne (`\n`), composée d'une commande et d'arguments séparés par le symbole `|`. Le symbole `|` et les caractères de contrôle sont interdits dans les arguments (RM-01) : **aucun échappement n'existe**, la ligne est la simple juxtaposition des arguments. Le retour à la ligne est nécessaire car TCP transporte un flux d'octets sans frontière de messages.

La colonne « Origine » indique si le message figure dans le dictionnaire de base du protocole ou s'il en est un complément nécessaire au client (identification par pseudo, mot de passe, listes, contexte).

| Action | Requête du client | Réponse du serveur | Origine |
|---|---|---|---|
| Connexion | `LOGIN\|pseudo\|motDePasse` | `OK_LOGIN\|pseudo\|valeur` | Base, adaptée |
| Inscription | `REGISTER\|pseudo\|motDePasse` | `OK_REGISTER\|pseudo` | Complément |
| Restauration du contexte | `GET_CONTEXT` | Suite de messages `CARD`, `REC`, `BATTLE`, `ACTION`, terminée par `CONTEXT_END` | Complément |
| Liste des cartes | `LIST_CARDS` | Suite de messages `CARD` | Complément |
| Liste des utilisateurs | `LIST_USERS` | Suite de messages `USER` | Complément |
| Création d'une carte | `CREATE_CARD\|titre\|ville\|pays\|description\|imageUrl\|creditImage` (`imageUrl` et `creditImage` vides s'il n'y a pas d'image) | `OK_CARD\|idCarte\|titre\|ville\|pays\|description\|imageUrl\|creditImage\|proprietaire\|createur\|statut\|nbRecommandations\|authentifiee` | Base, étendue |
| Recommandation | `RECOMMEND\|idCarte` | `OK_RECOMMEND\|idCarte\|nouvelleValeur` | Base |
| Répudiation | `REPUDIATE\|idCarte` | `OK_REPUDIATE\|idCarte\|nouvelleValeur` | Base |
| Lancement d'une battle | `START_BATTLE\|carteAId\|carteBId` | `OK_BATTLE\|idBattle\|carteAId\|carteBId\|temps` | Base |
| Vote | `VOTE_BATTLE\|idBattle\|idCarte` | `OK_VOTE\|idBattle\|votesA\|votesB` | Base |
| Légitimation | `LEGITIMATE\|idCarte` | `OK_LEGITIMATE\|idCarte` | Base |
| Revendication | `CLAIM\|idCarte` | `OK_CLAIM\|idCarte\|nouveauProprietaire` | Base, adaptée |
| Authentification | `AUTHENTICATE\|idCarte` | `OK_AUTHENTICATE\|idCarte\|sceauAuthenticite` | Base |
| Désactivation d'une carte | `DEACTIVATE\|idCarte` | `OK_DEACTIVATE\|idCarte` | Complément |
| Réactivation d'une carte | `ACTIVATE\|idCarte` | `OK_ACTIVATE\|idCarte` | Complément |
| Refus ou erreur | (toute requête) | `ERROR\|code\|message` | Base |

Le serveur peut aussi envoyer, sans sollicitation, des messages d'état qui décrivent un objet complet. Ils servent à tenir à jour l'affichage lorsqu'un **autre** utilisateur agit (nouveau vote, carte recommandée, connexion) et à transmettre le contexte restauré.

| Message poussé | Contenu |
|---|---|
| `CARD\|id\|titre\|ville\|pays\|description\|imageUrl\|creditImage\|proprietaire\|createur\|statut\|nbRecommandations\|authentifiee` | Une carte complète, créée ou modifiée (y compris par désactivation ou réactivation). |
| `USER\|pseudo\|valeur\|connecte` | Un utilisateur : connexion, déconnexion ou changement de valeur. |
| `REC\|pseudo\|idCarte\|active` | Une recommandation, donnée ou répudiée. |
| `BATTLE\|id\|carteAId\|carteBId\|createur\|votesA\|votesB\|temps\|etat\|gagnant\|typeFin\|idBattlePrecedente` | Une battle : nouveau vote, temps restant ou résultat (`typeFin` et `gagnant` vides tant qu'elle est en cours). En cas d'égalité, la battle est close puis une nouvelle battle, d'identifiant différent, est annoncée avec `idBattlePrecedente`. |
| `ACTION\|type\|pseudo\|idCarte` | Une légitimation, revendication ou authentification acceptée. |
| `SERVER_SHUTDOWN` | Arrêt du serveur ; le client ferme sa socket, affiche « Le serveur s'arrête » et revient à l'écran de connexion. |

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

Cette interface définit le contrat de notification entre `NetworkClient` et ses écouteurs (`ClientState` et contrôleurs). `NetworkClient` notifie ainsi sans connaître le type concret des écouteurs (patron observateur). Toutes les méthodes sont appelées sur le thread JavaFX. Elles sont déclarées avec un corps vide par défaut : chaque écouteur ne redéfinit que les événements qui le concernent.

| Méthode | Retour | Appelée quand |
|---|---|---|
| onLoginReussi(Utilisateur utilisateur) | void | Le login est accepté (`OK_LOGIN`). |
| onInscriptionReussie(String pseudo) | void | Le compte est créé (`OK_REGISTER`). |
| onContexteRestaure() | void | Le contexte de l'utilisateur est entièrement reçu (`CONTEXT_END`). |
| onCarteCreee(Carte carte) | void | Le serveur confirme la création d'une carte demandée par ce client (`OK_CARD`). |
| onCarteRecue(Carte carte) | void | Une carte est créée ou mise à jour, y compris par un autre utilisateur : statut, propriétaire, nombre de recommandations, badge (`CARD`). |
| onUtilisateurMisAJour(Utilisateur utilisateur) | void | Un utilisateur se connecte, se déconnecte ou change de valeur (`USER`). |
| onRecommandationMiseAJour(Recommandation recommandation, Integer nbRecommandationsCarte) | void | Une recommandation est donnée ou répudiée (`OK_RECOMMEND`, `OK_REPUDIATE`, `REC`). `nbRecommandationsCarte` vaut `nouvelleValeur` pour les messages `OK_*` et `null` pour `REC` : le compteur est alors mis à jour par le message `CARD` correspondant. |
| onActionCarteAcceptee(ActionCarte action) | void | Une légitimation, revendication ou authentification est acceptée (`OK_LEGITIMATE`, `OK_CLAIM`, `OK_AUTHENTICATE`, `ACTION`). |
| onStatutCarteModifie(int carteId, StatutCarte statut) | void | Une carte est désactivée ou réactivée (`OK_DEACTIVATE`, `OK_ACTIVATE`). |
| onBattleMiseAJour(Battle battle) | void | Une battle est lancée ou évolue : vote, temps restant (`OK_BATTLE`, `BATTLE` en cours). |
| onVoteEnregistre(int battleId, int votesA, int votesB) | void | Le serveur confirme le vote de ce client (`OK_VOTE`). |
| onBattleTerminee(Battle battle) | void | Une battle passe à l'état TERMINEE, avec son issue : victoire, tirage au sort, égalité (suivie d'une nouvelle battle) ou annulation (`BATTLE` terminée). |
| onErreurRecue(ErreurReseau erreur) | void | Le serveur refuse une demande ou signale une erreur (`ERROR`), ou une erreur locale est détectée avant l'envoi. |
| onServeurArrete() | void | Le serveur annonce son arrêt (`SERVER_SHUTDOWN`). |
| onConnexionPerdue() | void | La socket est fermée sans demande du client et sans annonce d'arrêt : coupure réseau. |

### 3.4. Classe ErreurReseau

Représente le format unique des erreurs, `ERROR|code|message`. Les familles d'erreurs du serveur (`socket.md`, §4) se recouvrent : le code 422 appartient à deux d'entre elles. Le client ne classe donc pas les erreurs par famille. Il les traite toutes de la même façon : une notification non bloquante, sans jamais faire planter l'application, avec un traitement propre à l'écran de connexion pour 401 (identifiants), 408 (délai dépassé), 409 (utilisateur déjà connecté) et 503 (serveur complet ou en arrêt). Une erreur peut aussi être créée localement par le client, par exemple un code 422 pour un caractère interdit détecté avant l'envoi.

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
| versErreur(MessageServeur message) | ErreurReseau | Convertit `ERROR`. |

### 3.6. Événements reconnus par le client

| Message du serveur | Callback | Effet sur l'interface |
|---|---|---|
| `OK_LOGIN` | onLoginReussi | Passage au tableau de bord. |
| `OK_REGISTER` | onInscriptionReussie | Fermeture de la socket d'inscription, retour à l'écran de connexion. |
| `CONTEXT_END` | onContexteRestaure | Les listes du tableau de bord sont complètes, l'indicateur de chargement disparaît. |
| `OK_CARD` | onCarteCreee | Ajout de la carte ; fermeture de l'écran de création. |
| `CARD` | onCarteRecue | Ajout ou mise à jour de la carte, sans effet sur l'écran de création. |
| `USER` | onUtilisateurMisAJour | Mise à jour de la liste des utilisateurs connectés. |
| `OK_DEACTIVATE`, `OK_ACTIVATE` | onStatutCarteModifie | Statut de la carte mis à jour, boutons Désactiver et Réactiver basculés. |
| `OK_RECOMMEND`, `OK_REPUDIATE`, `REC` | onRecommandationMiseAJour | Valeur de la carte mise à jour, bouton basculé entre Recommander et Répudier. |
| `OK_LEGITIMATE`, `OK_CLAIM`, `OK_AUTHENTICATE`, `ACTION` | onActionCarteAcceptee | Boutons mis à jour, badge « Vérifié », sceau affiché s'il est connu, carte ajoutée à « mes cartes ». |
| `OK_BATTLE`, `BATTLE` (en cours) | onBattleMiseAJour | Scores et temps restant mis à jour ; notification (par `ClientApplication`) si une battle est lancée sur une carte de l'utilisateur. |
| `OK_VOTE` | onVoteEnregistre | Scores mis à jour, boutons de vote désactivés après le vote. |
| `BATTLE` (terminée) | onBattleTerminee | Affichage de l'issue : carte gagnante, égalité (la nouvelle battle est ouverte à part) ou annulation. |
| `ERROR` | onErreurRecue | Popup ou message d'erreur non bloquant. |
| `SERVER_SHUTDOWN` | onServeurArrete | Message « Le serveur s'arrête », fermeture de la socket, retour à l'écran de connexion, `ClientState` réinitialisé (par `ClientApplication`, depuis n'importe quel écran). |
| Fermeture de la socket sans `SERVER_SHUTDOWN` | onConnexionPerdue | Retour à l'écran de connexion avec un message de connexion perdue. |

## 4. Contrôleurs et interfaces graphiques

Chaque contrôleur construit lui-même sa vue en Java (instanciation des composants, mise en page, gestionnaires d'événements), puis délègue les échanges avec le serveur à `NetworkClient` et affiche les données de `ClientState`. Aucun contrôleur n'accède à la socket ni n'applique de règle métier. Lorsqu'il quitte son écran, un contrôleur se retire de la liste des écouteurs.

### 4.0. Correspondance entre les écrans de la maquette et les classes

| Écran de la maquette | Fichier de `maquettage/` | Classe |
|---|---|---|
| Login | `Page_de_connexion_inscription.png` | `ConnexionController` |
| Inscription et confirmation de création de compte | `Page_de_connexion_inscription.png`, `Page_validation_creation_compte.png` | `InscriptionController` |
| Tableau de bord | `Dashboard.png` | `DashboardController` (onglets) |
| Utilisateurs connectés | `Dashboard.png` | Onglet de `DashboardController` |
| Liste des cartes (explorer) | `Exploration_cartes.png` | `ListeCartesController` |
| Détail d'une carte | `Details_cartes.png` | `DetailCarteController` |
| Créer une carte | `Creation_carte.png` | `CreationCarteController` |
| Mes cartes | `Mes_cartes.png` | Onglet de `DashboardController` |
| Mes recommandations | `recommendation.png` | Onglet de `DashboardController` |
| Liste des battles | `Dashboard.png` | Onglet de `DashboardController` |
| Choix de la carte à affronter | `Battle.png` | `DetailCarteController` (boîte de dialogue) |
| Battle (vote en cours) | `Dashboard_vote.png`, `Battle_en_cours.png` | `BattleController` |
| Résultat de battle (victoire, égalité, annulation) | `Resultat_battle.png`, `Battle_egalite.png`, `Battle_annulee.png` | `BattleController` |
| Revendication, authentification | `Revendication.png`, `Authentification.png` | `DetailCarteController` (confirmation via `AlerteUtil`) |
| Déconnexion | `Deconnexion.png` | `DashboardController` (confirmation via `AlerteUtil`) |
| Modale d'erreur | - | `AlerteUtil` |

La navigation latérale des maquettes est réalisée par les onglets du `DashboardController`. Trois écrans des maquettes n'ont pas de classe, faute de message de protocole ou de règle métier pour fournir leurs données : la suppression du compte (`Supression_compte.png` ; RM-09 ne prévoit pas de suppression), l'historique des blocs d'une carte (`Details_cartes.png`) et l'écran de restauration du contexte (`Restauration_du_contexte.png`). L'écran de profil (`Profil.png`) est réduit aux informations déjà présentes dans le tableau de bord (pseudo, valeur, cartes, recommandations, légitimations), sans classement (RM-13) ni statistiques absentes du protocole. Pendant la restauration du contexte, le tableau de bord affiche un indicateur de chargement indéterminé entre `OK_LOGIN` et `CONTEXT_END`. Ces maquettes seront mises à jour en conséquence.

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
| afficherListeCartes() | void | Affiche la liste de toutes les cartes. |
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
| racine | VBox | Conteneur racine de la vue. |
| champAdresseIp | TextField | Adresse IP du serveur. |
| champPort | TextField | Port du serveur, pré-rempli à 8000. |
| champPseudo | TextField | Pseudo. |
| champMotDePasse | PasswordField | Mot de passe. |
| labelErreur | Label | Message d'erreur ou de refus (par exemple serveur plein). |
| boutonConnecter | Button | Lance la connexion. |
| lienInscription | Hyperlink | Ouvre l'écran d'inscription. |
| networkClient | NetworkClient | Couche réseau. |
| application | ClientApplication | Navigation entre écrans. |

| Méthode | Retour | Description |
|---|---|---|
| ConnexionController(ClientApplication application, NetworkClient networkClient) | - | Construit l'interface et s'enregistre comme écouteur. |
| construireInterface() | void | Assemble les composants et attache les gestionnaires d'événements. |
| getRacine() | VBox | Retourne la racine pour intégration dans la Scene. |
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
| racine | VBox | Conteneur racine de la vue. |
| champAdresseIp, champPort | TextField | Adresse et port du serveur. |
| champPseudo | TextField | Pseudo souhaité. |
| champMotDePasse, champConfirmation | PasswordField | Mot de passe et confirmation. |
| labelErreur | Label | Message d'erreur (par exemple pseudo déjà utilisé). |
| boutonInscrire | Button | Lance l'inscription. |
| networkClient | NetworkClient | Couche réseau. |
| application | ClientApplication | Navigation entre écrans. |

| Méthode | Retour | Description |
|---|---|---|
| InscriptionController(ClientApplication application, NetworkClient networkClient) | - | Construit l'interface et s'enregistre comme écouteur. |
| construireInterface() | void | Assemble les composants. |
| getRacine() | VBox | Retourne la racine. |
| onInscrireClicked() | void | Lit les champs et lance l'inscription. |
| validerChampsInscription() | boolean | Via `ValidateurSaisie` : champs non vides, mot de passe identique à sa confirmation, motif du pseudo et longueur du mot de passe (RM-07), absence de `\|` et de caractère de contrôle. |
| lancerInscriptionAsync(String ip, int port, String pseudo, String motDePasse) | void | Dans une `Task` : `connecter(...)` puis `envoyerInscription(...)`. |
| onInscriptionReussie(String pseudo) | void | Callback : appelle `deconnecter()` (la socket d'inscription n'est pas réutilisée pour la connexion), puis retourne à l'écran de connexion. |
| onErreurRecue(ErreurReseau erreur) | void | Callback : affiche l'erreur dans `labelErreur`, puis appelle `deconnecter()`. |
| onRetourConnexionClicked() | void | Retourne à l'écran de connexion. |

### 4.4. Classe DashboardController

Vue principale, affichée après la connexion. Elle est organisée en onglets qui regroupent les informations exigées par le cahier des charges : cartes créées et possédées, recommandations données et reçues, utilisateurs connectés, battles en cours ou terminées, cartes authentifiées et revendiquées, ainsi que la valeur de l'utilisateur.

| Attribut | Type | Description |
|---|---|---|
| racine | BorderPane | Conteneur racine de la vue. |
| onglets | TabPane | Onglets du tableau de bord. |
| vueMesCartes | ListView\<Carte\> | Liée à `clientState.getMesCartes()`. |
| vueRecommandationsDonnees, vueRecommandationsRecues | ListView\<Recommandation\> | Liées aux recommandations de `ClientState`. |
| vueBattles | ListView\<Battle\> | Liée à `clientState.getBattles()` à travers un filtre. |
| filtreBattles | ToggleGroup | Choix du filtre des battles : en cours, terminées ou « mes battles ». |
| vueUtilisateurs | ListView\<Utilisateur\> | Liée à `clientState.getUtilisateursConnectes()`. |
| vueCartesSpeciales | ListView\<Carte\> | Cartes authentifiées et revendiquées. |
| labelUtilisateur | Label | Pseudo et valeur de l'utilisateur courant. |
| indicateurChargement | ProgressIndicator | Indicateur indéterminé affiché jusqu'à la réception du contexte (`CONTEXT_END`). |
| boutonNouvelleCarte | Button | Ouvre la création de carte. |
| boutonToutesLesCartes | Button | Ouvre la liste de toutes les cartes. |
| clientState | ClientState | État partagé. |
| networkClient | NetworkClient | Couche réseau. |
| application | ClientApplication | Navigation entre écrans. |

| Méthode | Retour | Description |
|---|---|---|
| DashboardController(ClientApplication application, NetworkClient networkClient, ClientState clientState) | - | Construit l'interface, lie les listes et s'enregistre comme écouteur. Lit `clientState.isContexteRestaure()` pour afficher ou masquer l'indicateur de chargement : le callback `onContexteRestaure` seul serait perdu si `CONTEXT_END` arrivait pendant qu'un autre écran est affiché. |
| construireInterface() | void | Assemble les composants. |
| lierListes() | void | Lie chaque `ListView` à la liste correspondante de `ClientState`. |
| filtrerBattles(String filtre) | void | Applique le filtre des battles (« EN_COURS », « TERMINEES » ou « MES_BATTLES »). |
| getRacine() | BorderPane | Retourne la racine. |
| onNouvelleCarteClicked() | void | Affiche le formulaire de création. |
| onToutesLesCartesClicked() | void | Affiche la liste de toutes les cartes. |
| onCarteSelectionnee(Carte carte) | void | Affiche le détail de la carte. |
| onRepudierClicked(Recommandation recommandation) | void | Appelle `envoyerRepudiation(recommandation.getCarteId())`. |
| onOuvrirBattleClicked(Battle battle) | void | Affiche la battle sélectionnée. |
| onDeconnexionClicked() | void | Demande confirmation (`AlerteUtil.afficherConfirmation`), puis déconnecte, réinitialise `ClientState` et retourne à la connexion. |
| onContexteRestaure() | void | Callback : masque l'indicateur de chargement. |
| onErreurRecue(ErreurReseau erreur) | void | Callback : popup via `AlerteUtil`. |

### 4.5. Classe ListeCartesController

Affiche toutes les cartes visibles sur la plateforme, parmi lesquelles l'utilisateur choisit celles qu'il recommande. Un champ de recherche filtre la liste par ville ou pays.

| Attribut | Type | Description |
|---|---|---|
| racine | BorderPane | Conteneur racine de la vue. |
| champRecherche | TextField | Filtre par ville ou pays. |
| listeFiltree | FilteredList\<Carte\> | Vue filtrée de `clientState.getCartes()`. |
| vueCartes | ListView\<Carte\> | Affichage des cartes. |
| boutonNouvelleCarte, boutonRetour | Button | Navigation. |
| clientState | ClientState | État partagé. |
| networkClient | NetworkClient | Couche réseau. |
| application | ClientApplication | Navigation entre écrans. |

| Méthode | Retour | Description |
|---|---|---|
| ListeCartesController(ClientApplication application, NetworkClient networkClient, ClientState clientState) | - | Construit l'interface, s'enregistre et demande la liste des cartes. |
| construireInterface() | void | Assemble les composants. |
| getRacine() | BorderPane | Retourne la racine. |
| filtrerCartes(String texte) | void | Met à jour le filtre de `listeFiltree`. |
| onCarteSelectionnee(Carte carte) | void | Affiche le détail de la carte. |
| onRecommanderClicked(Carte carte) | void | Appelle `envoyerRecommandation(carte.getId())`. Bouton désactivé si la carte n'est pas active (aide visuelle). |
| onNouvelleCarteClicked(), onRetourClicked() | void | Navigation. |
| onErreurRecue(ErreurReseau erreur) | void | Callback : popup via `AlerteUtil`. |

### 4.6. Classe DetailCarteController

Écran regroupant les actions possibles sur une carte : recommander, répudier, demander une légitimation, revendiquer, authentifier, désactiver, réactiver et lancer une battle. L'état des boutons est mis à jour à partir de `ClientState` pour guider l'utilisateur, mais c'est le serveur qui accepte ou refuse chaque action.

L'image de la carte est chargée en arrière-plan (`new Image(url, true)`) pour ne jamais bloquer le thread JavaFX ; une image de remplacement s'affiche si le chargement échoue, et le crédit de l'image est toujours affiché.

| Attribut | Type | Description |
|---|---|---|
| racine | BorderPane | Conteneur racine de la vue. |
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
| clientState | ClientState | État partagé. |
| networkClient | NetworkClient | Couche réseau. |
| application | ClientApplication | Navigation entre écrans. |

| Méthode | Retour | Description |
|---|---|---|
| DetailCarteController(ClientApplication application, NetworkClient networkClient, ClientState clientState, Carte carte) | - | Construit l'interface et s'enregistre comme écouteur. |
| construireInterface() | void | Assemble les composants. |
| getRacine() | BorderPane | Retourne la racine. |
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
| onErreurRecue(ErreurReseau erreur) | void | Callback : popup via `AlerteUtil`. |
| onRetourClicked() | void | Se retire des écouteurs et revient à l'écran précédent. |

### 4.7. Classe CreationCarteController

Formulaire de création d'une carte. Il reste ouvert en cas de refus pour permettre une correction, et se ferme automatiquement dès que le serveur confirme la création.

| Attribut | Type | Description |
|---|---|---|
| racine | VBox | Conteneur racine de la vue. |
| champTitre, champVille, champPays | TextField | Titre, ville et pays. |
| champDescription | TextArea | Description. Un `TextFormatter` supprime à la saisie les retours à la ligne et les `\|`, interdits par RM-01. |
| champImageUrl | TextField | URL `http(s)` de l'image (facultative). |
| champCreditImage | TextField | Crédit de l'image, obligatoire si une image est fournie. |
| labelErreur | Label | Refus renvoyé par le serveur. |
| boutonValider, boutonAnnuler | Button | Validation et annulation. |
| networkClient | NetworkClient | Couche réseau. |
| application | ClientApplication | Navigation entre écrans. |

| Méthode | Retour | Description |
|---|---|---|
| CreationCarteController(ClientApplication application, NetworkClient networkClient) | - | Construit l'interface et s'enregistre comme écouteur. |
| construireInterface() | void | Assemble les composants. |
| getRacine() | VBox | Retourne la racine. |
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
| racine | VBox | Conteneur racine de la vue. |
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
| clientState | ClientState | État partagé. |
| networkClient | NetworkClient | Couche réseau. |
| application | ClientApplication | Navigation entre écrans. |

| Méthode | Retour | Description |
|---|---|---|
| BattleController(ClientApplication application, NetworkClient networkClient, ClientState clientState, Battle battle) | - | Construit l'interface et s'enregistre comme écouteur. |
| construireInterface() | void | Assemble les composants. |
| getRacine() | VBox | Retourne la racine. |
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

Diagramme de classes :

```mermaid
classDiagram
    class ClientApplication
    class NetworkClient
    class ProtocoleClient
    class NetworkListener {
        <<interface>>
    }
    class ClientState
    class ValidateurSaisie
    class AlerteUtil
    class Carte
    class Utilisateur
    class Battle
    class Recommandation
    class ActionCarte
    class ConnexionController
    class InscriptionController
    class DashboardController
    class ListeCartesController
    class DetailCarteController
    class CreationCarteController
    class BattleController

    ClientApplication --> NetworkClient
    ClientApplication --> ClientState
    NetworkClient --> ProtocoleClient
    NetworkClient o-- NetworkListener : ecouteurs
    ClientApplication ..|> NetworkListener
    ClientState ..|> NetworkListener
    ConnexionController ..|> NetworkListener
    InscriptionController ..|> NetworkListener
    DashboardController ..|> NetworkListener
    ListeCartesController ..|> NetworkListener
    DetailCarteController ..|> NetworkListener
    CreationCarteController ..|> NetworkListener
    BattleController ..|> NetworkListener
    ClientState o-- Carte
    ClientState o-- Utilisateur
    ClientState o-- Battle
    ClientState o-- Recommandation
    ClientState o-- ActionCarte
    DashboardController --> ClientState
    ListeCartesController --> ClientState
    DetailCarteController --> ClientState
    BattleController --> ClientState
    ConnexionController --> NetworkClient
    InscriptionController --> NetworkClient
    DashboardController --> NetworkClient
    ListeCartesController --> NetworkClient
    DetailCarteController --> NetworkClient
    CreationCarteController --> NetworkClient
    BattleController --> NetworkClient
    ConnexionController --> ValidateurSaisie
    InscriptionController --> ValidateurSaisie
    CreationCarteController --> ValidateurSaisie
    ClientApplication --> AlerteUtil
    DashboardController --> AlerteUtil
    ListeCartesController --> AlerteUtil
    DetailCarteController --> AlerteUtil
    BattleController --> AlerteUtil
```

Parcours utilisateur :

```mermaid
flowchart LR
    Connexion --> Inscription
    Inscription --> Connexion
    Connexion --> Dashboard
    Dashboard --> ListeCartes
    Dashboard --> CreationCarte
    ListeCartes --> CreationCarte
    ListeCartes --> DetailCarte
    Dashboard --> DetailCarte
    DetailCarte --> Battle
    Dashboard --> Battle
    Dashboard --> Connexion
    ListeCartes --> Dashboard
    CreationCarte --> Dashboard
    CreationCarte --> ListeCartes
    DetailCarte --> Dashboard
    DetailCarte --> ListeCartes
    Battle --> Dashboard
    Battle --> DetailCarte
```

Diagramme de séquence : recommander une carte.

```mermaid
sequenceDiagram
    actor U as Utilisateur
    participant V as DetailCarteController
    participant N as NetworkClient
    participant S as Serveur C
    participant C as ClientState

    U->>V: Clic sur Recommander
    V->>N: envoyerRecommandation(id)
    N->>S: RECOMMEND|id (executeurEnvoi)
    S-->>N: OK_RECOMMEND|id|nouvelleValeur (threadEcoute)
    N->>C: onRecommandationMiseAJour (thread JavaFX)
    N->>V: onRecommandationMiseAJour (thread JavaFX)
    V-->>U: Compteur mis à jour, bouton Répudier
```