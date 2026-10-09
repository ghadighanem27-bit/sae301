# Architecture du client Java/JavaFX

Cette partie de la spécification technique décrit l'architecture du client Java/JavaFX de la plateforme de recommandations de villes. Elle répond aux points de vigilance de l'orientation d'architecture : séparer l'interface graphique des traitements réseau et métier, ne jamais bloquer l'interface pendant une communication avec le serveur, centraliser les accès réseau et garder un code lisible et testable.

Le serveur C fait seul autorité sur l'état de la plateforme. Le client se limite à **demander des actions** et à **afficher les résultats** reçus. Il n'accède jamais à PostgreSQL ni à la blockchain, et il n'applique aucune règle métier : lorsqu'il désactive un bouton (carte inactive, vote déjà émis), c'est une aide visuelle, la décision reste celle du serveur.

Les données du client sont alignées sur le modèle relationnel et sur le format des blocs décrits dans la partie serveur : un utilisateur est identifié par son **pseudo**, et une carte est décrite par son **titre**, sa **ville**, son **pays**, sa **description**, l'**URL de son image** et le **crédit** de cette image.

## 1. Patron d'architecture MVC

Le patron Modèle-Vue-Contrôleur isole les responsabilités du client. Il est complété par deux éléments propres au client : un **état partagé** qui conserve les données en mémoire pour tous les écrans, et une **couche réseau** qui gère les échanges avec le serveur.

| Composant | Rôle | Classes du projet |
|---|---|---|
| Modèle | Données reçues du serveur, sans code réseau, sans code d'affichage et sans règle métier. | `Carte`, `Utilisateur`, `Battle`, `Recommandation`, `ActionCarte` et leurs énumérations |
| État partagé | Conserve le Modèle sous forme de listes observables, partagées par tous les écrans, et se met à jour à chaque message du serveur. | `ClientState` |
| Vue et Contrôleur | Chaque contrôleur construit sa vue en Java (méthode `construireInterface()`), gère les événements de l'utilisateur et observe `ClientState`. | `ConnexionController`, `InscriptionController`, `DashboardController`, `ListeCartesController`, `DetailCarteController`, `CreationCarteController`, `BattleController` |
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

Une battle est une confrontation entre deux cartes. Le vote dure 60 secondes et chaque utilisateur dispose d'un seul vote. En cas d'égalité, le serveur relance la battle automatiquement, puis procède à un tirage au sort lorsque la limite de cinq égalités est atteinte (RM-16) : le client reçoit simplement les nouveaux états.

| Attribut | Type | Description |
|---|---|---|
| id | int | Identifiant unique de la battle. |
| carteAId, carteBId | int | Identifiants des deux cartes confrontées. |
| createur | String | Pseudo de l'utilisateur qui a lancé la battle. |
| votesA, votesB | int | Votes reçus par chaque carte. |
| tempsRestant | int | Secondes restantes avant la clôture du vote. |
| etat | EtatBattle | EN_COURS ou TERMINEE. |
| typeFin | TypeFin | VICTOIRE, TIRAGE_AU_SORT, EGALITE ou ANNULATION ; `null` tant que la battle est en cours. |
| idBattlePrecedente | Integer | Battle précédente si celle-ci a été ouverte après une égalité, `null` sinon. |
| idGagnant | Integer | Carte gagnante (`VICTOIRE` ou `TIRAGE_AU_SORT`), `null` si la battle est en cours, annulée ou terminée sur une égalité. |
| aDejaVote | boolean | Vrai si l'utilisateur courant a déjà voté (désactive les boutons de vote). |

| Méthode | Retour | Description |
|---|---|---|
| Battle(int id, int carteAId, int carteBId, String createur, int tempsRestant) | - | Constructeur au lancement : votes à 0, état EN_COURS. |
| getId(), getCarteAId(), getCarteBId(), getCreateur() | int / String | Accesseurs. |
| getVotesA(), getVotesB(), getVotesTotal() | int | Votes de chaque carte et leur somme. |
| getTempsRestant() | int | Secondes restantes. |
| decrementerTemps() | void | Retire une seconde sans descendre sous zéro. Appelée par le compte à rebours local de la vue. |
| getEtat() | EtatBattle | État courant. |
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

| Attribut | Type | Description |
|---|---|---|
| utilisateur | String | Pseudo de l'utilisateur concerné. |
| carteId | int | Carte concernée. |
| type | TypeAction | LEGITIMATION, REVENDICATION ou AUTHENTIFICATION. |

| Méthode | Retour | Description |
|---|---|---|
| ActionCarte(String utilisateur, int carteId, TypeAction type) | - | Constructeur, utilisé à la réception d'une confirmation du serveur. |
| getUtilisateur(), getCarteId(), getType() | String / int / TypeAction | Accesseurs. |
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

`ClientState` conserve le Modèle en mémoire afin que tous les écrans partagent les mêmes données : par exemple, l'écran de battle retrouve ici la ville de chaque carte engagée. Elle implémente `NetworkListener` et s'enregistre en premier auprès de `NetworkClient` : elle est donc toujours à jour avant que les contrôleurs ne réagissent. Toutes ses méthodes s'exécutent sur le thread JavaFX, ce qui évite tout verrouillage.

| Attribut | Type | Description |
|---|---|---|
| utilisateurCourant | Utilisateur | Utilisateur connecté sur ce client. |
| cartes | ObservableList\<Carte\> | Toutes les cartes visibles sur la plateforme. |
| utilisateurs | ObservableList\<Utilisateur\> | Utilisateurs connectés. |
| battles | ObservableList\<Battle\> | Battles en cours ou terminées. |
| recommandations | ObservableList\<Recommandation\> | Recommandations connues, données et reçues. |
| actions | ObservableList\<ActionCarte\> | Légitimations, revendications et authentifications. |

| Méthode | Retour | Description |
|---|---|---|
| getUtilisateurCourant() | Utilisateur | Retourne l'utilisateur connecté. |
| getCartes(), getUtilisateurs(), getBattles() | ObservableList | Listes brutes, destinées à être liées aux vues. |
| getCarte(int id) | Optional\<Carte\> | Retrouve une carte par son identifiant. |
| getMesCartes() | ObservableList\<Carte\> | Cartes créées ou possédées par l'utilisateur courant. |
| getRecommandationsDonnees() | ObservableList\<Recommandation\> | Recommandations émises par l'utilisateur courant. |
| getRecommandationsRecues() | ObservableList\<Recommandation\> | Recommandations reçues par les cartes de l'utilisateur courant. |
| getCartesAuthentifiees(), getCartesRevendiquees() | ObservableList\<Carte\> | Cartes authentifiées, cartes revendiquées par l'utilisateur. |
| estLegitime(int carteId) | boolean | Vrai si l'utilisateur courant est légitimé sur cette carte (aide visuelle). |
| aRecommande(int carteId) | boolean | Vrai si l'utilisateur courant a une recommandation active sur cette carte. |
| reinitialiser() | void | Vide toutes les listes (déconnexion ou reconnexion). |
| callbacks de NetworkListener | void | Insère ou met à jour les objets du Modèle à chaque message reçu. |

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

`NetworkClient` gère la socket TCP vers le serveur C : envoi des demandes et réception des réponses. Elle ne bloque jamais le thread JavaFX : la lecture se fait sur un thread dédié, les écritures passent par un exécuteur mono-thread, et les résultats sont publiés aux écouteurs via `Platform.runLater`. Elle centralise tous les échanges réseau du client en un point unique.

| Attribut | Type | Description |
|---|---|---|
| socket | Socket | Connexion TCP vers le serveur C (port 8000 par défaut). |
| adresseIp | String | Adresse IP du serveur. |
| port | int | Port du serveur. |
| connecte | boolean | Indique si la socket est ouverte. |
| pseudoCourant | String | Pseudo de l'utilisateur connecté, mémorisé après le login. |
| threadEcoute | Thread | Thread dédié à la lecture des messages entrants. |
| executeurEnvoi | ExecutorService | Exécuteur mono-thread pour les écritures sur la socket. |
| protocole | ProtocoleClient | Encodage et décodage des messages. |
| ecouteurs | List\<NetworkListener\> | Écouteurs enregistrés (patron observateur). |

| Méthode | Retour | Description |
|---|---|---|
| connecter(String adresseIp, int port) | boolean | Ouvre la socket et démarre le thread d'écoute. Exécutée dans une `Task`. |
| deconnecter() | void | Ferme la socket, arrête le thread et libère les ressources. |
| estConnecte() | boolean | Indique si la socket est ouverte. |
| envoyerLogin(String pseudo, String motDePasse) | void | Envoie `LOGIN`. |
| envoyerInscription(String pseudo, String motDePasse) | void | Envoie `REGISTER`. |
| envoyerDemandeContexte() | void | Envoie `GET_CONTEXT`, juste après le login. |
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
| boucleLecture() | void | Lit les messages ligne par ligne sur `threadEcoute`. Appelle `onConnexionPerdue()` si la socket se ferme. |
| traiterMessageEntrant(String ligne) | void | Fait décoder la ligne par `ProtocoleClient`, puis notifie les écouteurs concernés via `Platform.runLater`. |
| envoyerMessageBrut(String ligne) | void | Écrit la ligne, terminée par `\n`, sur la socket via `executeurEnvoi`. |

### 3.3. Interface NetworkListener

Cette interface définit le contrat de notification entre `NetworkClient` et ses écouteurs (`ClientState` et contrôleurs). `NetworkClient` notifie ainsi sans connaître le type concret des écouteurs (patron observateur). Toutes les méthodes sont appelées sur le thread JavaFX. Elles sont déclarées avec un corps vide par défaut : chaque écouteur ne redéfinit que les événements qui le concernent.

| Méthode | Retour | Appelée quand |
|---|---|---|
| onLoginReussi(Utilisateur utilisateur) | void | Le login est accepté (`OK_LOGIN`). |
| onInscriptionReussie(String pseudo) | void | Le compte est créé (`OK_REGISTER`). |
| onContexteRestaure() | void | Le contexte de l'utilisateur est entièrement reçu (`CONTEXT_END`). |
| onCarteRecue(Carte carte) | void | Une carte est créée ou mise à jour : statut, propriétaire, nombre de recommandations, badge (`OK_CARD`, `CARD`). |
| onUtilisateurMisAJour(Utilisateur utilisateur) | void | Un utilisateur se connecte, se déconnecte ou change de valeur (`USER`). |
| onRecommandationMiseAJour(Recommandation recommandation, int nbRecommandationsCarte) | void | Une recommandation est donnée ou répudiée (`OK_RECOMMEND`, `OK_REPUDIATE`, `REC`). |
| onActionCarteAcceptee(ActionCarte action) | void | Une légitimation, revendication ou authentification est acceptée (`OK_LEGITIMATE`, `OK_CLAIM`, `OK_AUTHENTICATE`, `ACTION`). |
| onStatutCarteModifie(int carteId, StatutCarte statut) | void | Une carte est désactivée ou réactivée (`OK_DEACTIVATE`, `OK_ACTIVATE`). |
| onBattleMiseAJour(Battle battle) | void | Une battle est lancée ou évolue : vote, temps restant (`OK_BATTLE`, `OK_VOTE`, `BATTLE` en cours). |
| onBattleTerminee(Battle battle) | void | Une battle passe à l'état TERMINEE, avec son issue : victoire, tirage au sort, égalité (suivie d'une nouvelle battle) ou annulation (`BATTLE` terminée). |
| onErreurRecue(ErreurReseau erreur) | void | Le serveur refuse une demande ou signale une erreur (`ERROR`). |
| onConnexionPerdue() | void | La socket est fermée : arrêt du serveur ou coupure réseau. |

### 3.4. Classe ErreurReseau

Représente le format unique des erreurs, `ERROR|code|message`. Le serveur distingue trois catégories : erreurs de protocole (message mal formé), erreurs métier (règle non respectée) et erreurs réseau (déconnexion, serveur plein). Le client les traite toutes de la même façon : une notification non bloquante, sans jamais faire planter l'application.

| Attribut | Type | Description |
|---|---|---|
| code | int | Code d'erreur (par exemple 422). |
| message | String | Message affichable (par exemple « Carte non active »). |

| Méthode | Retour | Description |
|---|---|---|
| ErreurReseau(int code, String message) | - | Constructeur. |
| getCode(), getMessage() | int / String | Accesseurs. |
| estErreurProtocole(), estErreurMetier(), estErreurReseau() | boolean | Classent l'erreur selon les trois catégories. |
| toString() | String | « [code] message ». |

### 3.5. Classe ProtocoleClient

Équivalent côté client du module Protocole du serveur. Elle isole l'encodage et le décodage des messages, ce qui évite de disperser la syntaxe du protocole dans le code et permet de la tester sans socket. `MessageServeur` est un simple objet de transfert (une commande et une liste d'arguments).

| Méthode | Retour | Description |
|---|---|---|
| encoder(String commande, String... arguments) | String | Construit la ligne `COMMANDE\|arg1\|arg2`. Il n'y a aucun échappement : un argument contenant `\|` ou un caractère de contrôle est rejeté (`IllegalArgumentException`). |
| decoder(String ligne) | MessageServeur | Découpe une ligne reçue en commande et arguments, séparés par `\|`. |
| versUtilisateur(MessageServeur message) | Utilisateur | Convertit `OK_LOGIN` ou `USER`. |
| versCarte(MessageServeur message) | Carte | Convertit `OK_CARD` ou `CARD`. |
| versBattle(MessageServeur message) | Battle | Convertit `OK_BATTLE`, `OK_VOTE` ou `BATTLE`. |
| versRecommandation(MessageServeur message, String pseudoCourant) | Recommandation | Convertit `OK_RECOMMEND`, `OK_REPUDIATE` ou `REC`. |
| versActionCarte(MessageServeur message, String pseudoCourant) | ActionCarte | Convertit `OK_LEGITIMATE`, `OK_CLAIM`, `OK_AUTHENTICATE` ou `ACTION`. |
| versErreur(MessageServeur message) | ErreurReseau | Convertit `ERROR`. |

### 3.6. Événements reconnus par le client

| Message du serveur | Callback | Effet sur l'interface |
|---|---|---|
| `OK_LOGIN` | onLoginReussi | Passage au tableau de bord. |
| `OK_REGISTER` | onInscriptionReussie | Retour à l'écran de connexion. |
| `CONTEXT_END` | onContexteRestaure | Les listes du tableau de bord sont complètes. |
| `OK_CARD`, `CARD` | onCarteRecue | Ajout ou mise à jour de la carte ; fermeture de l'écran de création. |
| `USER` | onUtilisateurMisAJour | Mise à jour de la liste des utilisateurs connectés. |
| `OK_DEACTIVATE`, `OK_ACTIVATE` | onStatutCarteModifie | Statut de la carte mis à jour, boutons Désactiver et Réactiver basculés. |
| `OK_RECOMMEND`, `OK_REPUDIATE`, `REC` | onRecommandationMiseAJour | Valeur de la carte mise à jour, bouton basculé entre Recommander et Répudier. |
| `OK_LEGITIMATE`, `OK_CLAIM`, `OK_AUTHENTICATE`, `ACTION` | onActionCarteAcceptee | Boutons mis à jour, badge « Vérifié », carte ajoutée à « mes cartes ». |
| `OK_BATTLE`, `OK_VOTE`, `BATTLE` (en cours) | onBattleMiseAJour | Scores et temps restant mis à jour, boutons de vote désactivés après un vote. |
| `BATTLE` (terminée) | onBattleTerminee | Affichage de l'issue : carte gagnante, égalité (la nouvelle battle est ouverte à part) ou annulation. |
| `ERROR` | onErreurRecue | Popup ou message d'erreur non bloquant. |
| `SERVER_SHUTDOWN` | onConnexionPerdue | Message « Le serveur s'arrête », fermeture de la socket, retour à l'écran de connexion, `ClientState` réinitialisé. |
| Fermeture de la socket | onConnexionPerdue | Retour à l'écran de connexion avec un message. |

## 4. Contrôleurs et interfaces graphiques

Chaque contrôleur construit lui-même sa vue en Java (instanciation des composants, mise en page, gestionnaires d'événements), puis délègue les échanges avec le serveur à `NetworkClient` et affiche les données de `ClientState`. Aucun contrôleur n'accède à la socket ni n'applique de règle métier. Lorsqu'il quitte son écran, un contrôleur se retire de la liste des écouteurs.

### 4.0. Correspondance entre les écrans de la maquette et les classes

| Écran de la maquette | Classe |
|---|---|
| Login | `ConnexionController` |
| Inscription | `InscriptionController` |
| Tableau de bord | `DashboardController` (onglets) |
| Utilisateurs connectés | Onglet de `DashboardController` |
| Liste des cartes | `ListeCartesController` |
| Détail d'une carte | `DetailCarteController` |
| Créer une carte | `CreationCarteController` |
| Mes cartes | Onglet de `DashboardController` |
| Mes recommandations | Onglet de `DashboardController` |
| Liste des battles | Onglet de `DashboardController` |
| Battle (vote en cours) et résultat | `BattleController` |
| Modale d'erreur | `AlerteUtil` |

### 4.1. Classe ClientApplication

Point d'entrée du client. Elle démarre l'application, ouvre la fenêtre principale et gère la navigation en changeant la Scene affichée. Elle instancie un unique `NetworkClient` et un unique `ClientState`, ce qui garantit une seule connexion par client.

| Attribut | Type | Description |
|---|---|---|
| stage | Stage | Fenêtre principale, réutilisée pour tous les écrans. |
| networkClient | NetworkClient | Instance unique de la couche réseau. |
| clientState | ClientState | Instance unique de l'état partagé, enregistrée en premier comme écouteur. |

| Méthode | Retour | Description |
|---|---|---|
| start(Stage stage) | void | Instancie `NetworkClient` et `ClientState`, puis affiche l'écran de connexion. |
| stop() | void | Ferme proprement la connexion à la fermeture de la fenêtre. |
| afficherEcran(Parent racine, String titre) | void | Remplace le contenu de la Scene courante. |
| afficherConnexion(), afficherInscription() | void | Affichent les écrans d'accès. |
| afficherDashboard() | void | Affiche le tableau de bord. L'utilisateur courant est dans `ClientState`. |
| afficherListeCartes() | void | Affiche la liste de toutes les cartes. |
| afficherDetailCarte(Carte carte) | void | Affiche le détail d'une carte. |
| afficherCreationCarte() | void | Affiche le formulaire de création. |
| afficherBattle(Battle battle) | void | Affiche la battle sélectionnée. |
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
| validerChampsConnexion() | boolean | Contrôle de forme uniquement : champs non vides, port numérique. |
| lancerConnexionAsync(String ip, int port, String pseudo, String motDePasse) | void | Dans une `Task` : `connecter(ip, port)` puis `envoyerLogin(...)`, sans bloquer l'interface. |
| onInscriptionClicked() | void | Retire l'écouteur et affiche l'écran d'inscription. |
| onLoginReussi(Utilisateur utilisateur) | void | Callback : demande le contexte et la liste des utilisateurs, retire l'écouteur, affiche le tableau de bord. |
| onErreurRecue(ErreurReseau erreur) | void | Callback : affiche le message dans `labelErreur`. |
| onConnexionPerdue() | void | Callback : affiche un message de connexion perdue. |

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
| validerChampsInscription() | boolean | Champs non vides, mot de passe identique à sa confirmation. |
| lancerInscriptionAsync(String ip, int port, String pseudo, String motDePasse) | void | Dans une `Task` : `connecter(...)` puis `envoyerInscription(...)`. |
| onInscriptionReussie(String pseudo) | void | Callback : retourne à l'écran de connexion. |
| onErreurRecue(ErreurReseau erreur) | void | Callback : affiche l'erreur dans `labelErreur`. |
| onRetourConnexionClicked() | void | Retourne à l'écran de connexion. |

### 4.4. Classe DashboardController

Vue principale, affichée après la connexion. Elle est organisée en onglets qui regroupent les informations exigées par le cahier des charges : cartes créées et possédées, recommandations données et reçues, utilisateurs connectés, battles en cours ou terminées, cartes authentifiées et revendiquées, ainsi que la valeur de l'utilisateur.

| Attribut | Type | Description |
|---|---|---|
| racine | BorderPane | Conteneur racine de la vue. |
| onglets | TabPane | Onglets du tableau de bord. |
| vueMesCartes | ListView\<Carte\> | Liée à `clientState.getMesCartes()`. |
| vueRecommandationsDonnees, vueRecommandationsRecues | ListView\<Recommandation\> | Liées aux recommandations de `ClientState`. |
| vueBattles | ListView\<Battle\> | Liée à `clientState.getBattles()`. |
| vueUtilisateurs | ListView\<Utilisateur\> | Liée à `clientState.getUtilisateurs()`. |
| vueCartesSpeciales | ListView\<Carte\> | Cartes authentifiées et revendiquées. |
| labelUtilisateur | Label | Pseudo et valeur de l'utilisateur courant. |
| boutonNouvelleCarte | Button | Ouvre la création de carte. |
| boutonToutesLesCartes | Button | Ouvre la liste de toutes les cartes. |
| clientState | ClientState | État partagé. |
| networkClient | NetworkClient | Couche réseau. |
| application | ClientApplication | Navigation entre écrans. |

| Méthode | Retour | Description |
|---|---|---|
| DashboardController(ClientApplication application, NetworkClient networkClient, ClientState clientState) | - | Construit l'interface, lie les listes et s'enregistre comme écouteur. |
| construireInterface() | void | Assemble les composants. |
| lierListes() | void | Lie chaque `ListView` à la liste correspondante de `ClientState`. |
| getRacine() | BorderPane | Retourne la racine. |
| onNouvelleCarteClicked() | void | Affiche le formulaire de création. |
| onToutesLesCartesClicked() | void | Affiche la liste de toutes les cartes. |
| onCarteSelectionnee(Carte carte) | void | Affiche le détail de la carte. |
| onRepudierClicked(Recommandation recommandation) | void | Appelle `envoyerRepudiation(recommandation.getCarteId())`. |
| onOuvrirBattleClicked(Battle battle) | void | Affiche la battle sélectionnée. |
| onDeconnexionClicked() | void | Déconnecte, réinitialise `ClientState` et retourne à la connexion. |
| onErreurRecue(ErreurReseau erreur) | void | Callback : popup via `AlerteUtil`. |
| onConnexionPerdue() | void | Callback : popup puis retour à la connexion. |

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

| Attribut | Type | Description |
|---|---|---|
| racine | BorderPane | Conteneur racine de la vue. |
| carteCourante | Carte | Carte affichée. |
| imageCarte | ImageView | Image de la carte. |
| labelTitre, labelVille, labelPays, labelDescription, labelCreditImage | Label | Données descriptives et crédit de l'image. |
| labelProprietaire, labelCreateur | Label | Pseudos du propriétaire et du créateur. |
| labelNbRecommandations | Label | Nombre de recommandations. |
| badgeStatut, badgeVerifie | Label | Statut de la carte et badge « Vérifié ». |
| boutonRecommander, boutonRepudier | Button | Actions de recommandation. |
| boutonLegitimer, boutonRevendiquer, boutonAuthentifier | Button | Actions liées à la légitimité. |
| boutonDesactiver, boutonReactiver | Button | Désactivation et réactivation de la carte par son propriétaire. |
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
| onRevendiquerClicked() | void | Appelle `envoyerRevendication(...)`. |
| onAuthentifierClicked() | void | Appelle `envoyerAuthentification(...)`. |
| onDesactiverClicked(), onReactiverClicked() | void | Appellent `envoyerDesactivation(...)` ou `envoyerReactivation(...)`. Boutons visibles pour le propriétaire de la carte (aide visuelle). |
| onLancerBattleClicked() | void | Propose le choix d'une seconde carte, puis appelle `envoyerLancementBattle(...)`. |
| onCarteRecue(Carte carte) | void | Callback : rafraîchit l'affichage si c'est la carte courante. |
| onRecommandationMiseAJour(Recommandation recommandation, int nbRecommandationsCarte) | void | Callback : met à jour le compteur et les boutons. |
| onActionCarteAcceptee(ActionCarte action) | void | Callback : met à jour les boutons et le badge. |
| onStatutCarteModifie(int carteId, StatutCarte statut) | void | Callback : met à jour le statut affiché et les boutons. |
| onErreurRecue(ErreurReseau erreur) | void | Callback : popup via `AlerteUtil`. |
| onRetourClicked() | void | Se retire des écouteurs et revient à l'écran précédent. |

### 4.7. Classe CreationCarteController

Formulaire de création d'une carte. Il reste ouvert en cas de refus pour permettre une correction, et se ferme automatiquement dès que le serveur confirme la création.

| Attribut | Type | Description |
|---|---|---|
| racine | VBox | Conteneur racine de la vue. |
| champTitre, champVille, champPays | TextField | Titre, ville et pays. |
| champDescription | TextArea | Description. |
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
| validerChampsSaisie() | boolean | Contrôle de forme (aide visuelle) : champs obligatoires renseignés, limites par champ de RM-01 respectées, crédit présent si et seulement si une image est fournie, absence de `\|` et de caractère de contrôle, et taille sérialisée de l'action inférieure ou égale à 1023 octets UTF-8 (compteur d'octets). |
| envoyerDemandeCreationAsync(String titre, String ville, String pays, String description, String imageUrl, String creditImage) | void | Appelle `envoyerCreationCarte(...)` sans bloquer l'interface. |
| onCarteRecue(Carte carte) | void | Callback : ferme la vue si la carte reçue a été créée par l'utilisateur courant. |
| onErreurRecue(ErreurReseau erreur) | void | Callback : met à jour `labelErreur` sans fermer la vue. |
| onAnnulerClicked() | void | Se retire des écouteurs et revient à l'écran précédent. |

### 4.8. Classe BattleController

Affiche une battle, permet de voter et présente le résultat. Les deux cartes sont retrouvées dans `ClientState`. Le compte à rebours (60 secondes) est géré localement par une `Timeline` JavaFX plutôt que par des messages du serveur à chaque seconde ; le serveur reste seul à décider de la clôture et du résultat.

| Attribut | Type | Description |
|---|---|---|
| racine | VBox | Conteneur racine de la vue. |
| battleCourante | Battle | Battle affichée. |
| labelCarteA, labelCarteB | Label | Ville des deux cartes. |
| labelVotesA, labelVotesB | Label | Votes de chaque carte. |
| labelTempsRestant | Label | Temps restant avant clôture. |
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
| afficherBattle(Battle battle) | void | Met à jour cartes, scores, temps restant et boutons. |
| demarrerCompteARebours() | void | Lance la `Timeline` (un tick par seconde, appelle `decrementerTemps()`). |
| mettreAJourBoutonsVote() | void | Désactive les boutons si l'utilisateur a déjà voté ou si la battle est terminée. |
| onVoterCarteAClicked(), onVoterCarteBClicked() | void | Appellent `envoyerVoteBattle(...)`. |
| onBattleMiseAJour(Battle battle) | void | Callback : met à jour scores et temps restant. |
| onBattleTerminee(Battle battle) | void | Callback : arrête le compte à rebours et affiche l'issue (`typeFin`) : gagnante, égalité avec renvoi vers la nouvelle battle, ou annulation. |
| onErreurRecue(ErreurReseau erreur) | void | Callback : popup (par exemple vote hors délai). |
| onRetourClicked() | void | Arrête la `Timeline`, se retire des écouteurs et revient à l'écran précédent. |

### 4.9. Classe utilitaire AlerteUtil

Centralise l'affichage des refus et des erreurs, afin de ne pas dupliquer le même code dans chaque contrôleur. Les notifications sont non bloquantes : l'application continue de fonctionner après un refus.

| Méthode | Retour | Description |
|---|---|---|
| afficherErreur(ErreurReseau erreur) | void | Affiche une popup avec le code et le message. |
| afficherInfo(String message) | void | Affiche une information. |

## 5. Concurrence et fluidité de l'interface

Le client utilise quatre types d'exécution, avec une règle simple : **les données du Modèle ne sont modifiées que sur le thread JavaFX**.

| Exécution | Rôle | Interaction avec l'interface |
|---|---|---|
| Thread JavaFX | Affichage, événements, `ClientState`, contrôleurs. | Ne fait jamais d'appel réseau bloquant. |
| `threadEcoute` | Lit les messages du serveur ligne par ligne. | Publie chaque résultat avec `Platform.runLater`. |
| `executeurEnvoi` | Écrit les requêtes sur la socket, dans l'ordre. | Les contrôleurs reviennent immédiatement après l'appel. |
| `Task` JavaFX | Établit la connexion (opération lente). | Le résultat revient sur le thread JavaFX. |

Comme `ClientState` n'est touchée que par le thread JavaFX, aucun verrou n'est nécessaire côté client.

## 6. Gestion des erreurs et déconnexions

| Situation | Détection | Comportement du client |
|---|---|---|
| Message mal formé ou commande inconnue (erreur de protocole) | `ERROR` | Popup non bloquante. |
| Règle non respectée : carte inactive, droits insuffisants, vote déjà émis (erreur métier) | `ERROR` | Popup ou message dans le formulaire concerné, l'écran reste utilisable. |
| Serveur plein ou refus de connexion | `ERROR` à la connexion | Message dans `labelErreur` de l'écran de connexion. |
| Coupure réseau ou arrêt du serveur | Fermeture de la socket | `onConnexionPerdue()` : message puis retour à l'écran de connexion, `ClientState` réinitialisé. |
| Fermeture volontaire | Action de l'utilisateur | `deconnecter()` libère la socket et arrête les threads. |

## 7. Tests

Le Modèle, le protocole et l'état partagé ne dépendent ni de JavaFX ni du réseau : ils sont testés avec JUnit sans lancer d'interface ni de serveur.

| Classe testée | Cas à couvrir |
|---|---|
| Carte, Utilisateur, Battle, Recommandation, ActionCarte | Constructeurs, `mettreAJour`, `equals` et `hashCode`, `estEgalite()`, `decrementerTemps()` |
| ProtocoleClient | Encodage de chaque commande, décodage de chaque réponse, rejet d'un argument contenant `\|`, message mal formé |
| ClientState | Filtres « mes cartes », recommandations données et reçues, `estLegitime`, `reinitialiser` |
| NetworkClient | Avec une fausse socket : envoi des commandes, réception, appel des écouteurs, déconnexion brutale |
| Contrôleurs | Avec un faux `NetworkClient` : validation des champs, réaction aux callbacks |

## 8. Diagrammes

### 8.1 Diagramme de classes du modèle et de l'état partagé

```mermaid
classDiagram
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
        -StatutCarte statut
        -int nbRecommandations
        -boolean authentifiee
        +mettreAJour(statut, proprietaire, nbRecommandations, authentifiee)
        +estActive() boolean
        +estPossedeePar(pseudo) boolean
        +estCreeePar(pseudo) boolean
    }
    class Utilisateur {
        -String pseudo
        -int valeur
        -boolean connecte
        +mettreAJour(valeur, connecte)
    }
    class Battle {
        -int id
        -int carteAId
        -int carteBId
        -String createur
        -int votesA
        -int votesB
        -int tempsRestant
        -EtatBattle etat
        -TypeFin typeFin
        -Integer idBattlePrecedente
        -Integer idGagnant
        -boolean aDejaVote
        +decrementerTemps()
        +estEnCours() boolean
        +estEgalite() boolean
        +mettreAJour(votesA, votesB, tempsRestant, etat, typeFin, idGagnant)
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
        -TypeAction type
    }
    class ClientState {
        -Utilisateur utilisateurCourant
        -ObservableList~Carte~ cartes
        -ObservableList~Utilisateur~ utilisateurs
        -ObservableList~Battle~ battles
        -ObservableList~Recommandation~ recommandations
        -ObservableList~ActionCarte~ actions
        +getMesCartes()
        +estLegitime(carteId) boolean
        +aRecommande(carteId) boolean
        +reinitialiser()
    }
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

    Carte --> StatutCarte
    Battle --> EtatBattle
    Battle --> TypeFin
    ActionCarte --> TypeAction
    ClientState o-- Carte
    ClientState o-- Utilisateur
    ClientState o-- Battle
    ClientState o-- Recommandation
    ClientState o-- ActionCarte
```

### 8.2 Diagramme de classes de la couche réseau et des contrôleurs

```mermaid
classDiagram
    class NetworkListener {
        <<interface>>
        +onLoginReussi(Utilisateur)
        +onInscriptionReussie(String)
        +onContexteRestaure()
        +onCarteRecue(Carte)
        +onUtilisateurMisAJour(Utilisateur)
        +onRecommandationMiseAJour(Recommandation, int)
        +onActionCarteAcceptee(ActionCarte)
        +onStatutCarteModifie(int, StatutCarte)
        +onBattleMiseAJour(Battle)
        +onBattleTerminee(Battle)
        +onErreurRecue(ErreurReseau)
        +onConnexionPerdue()
    }
    class NetworkClient {
        -Socket socket
        -Thread threadEcoute
        -ExecutorService executeurEnvoi
        -List~NetworkListener~ ecouteurs
        +connecter(ip, port) boolean
        +deconnecter()
        +ajouterEcouteur(NetworkListener)
        +retirerEcouteur(NetworkListener)
        +envoyerMessageBrut(ligne)
    }
    class ProtocoleClient {
        +encoder(commande, arguments) String
        +decoder(ligne) MessageServeur
        +versCarte(MessageServeur) Carte
        +versBattle(MessageServeur) Battle
        +versErreur(MessageServeur) ErreurReseau
    }
    class ErreurReseau {
        -int code
        -String message
    }
    class ClientState
    class ClientApplication {
        -Stage stage
        +afficherConnexion()
        +afficherDashboard()
        +afficherDetailCarte(Carte)
        +afficherBattle(Battle)
    }
    class ConnexionController
    class InscriptionController
    class DashboardController
    class ListeCartesController
    class DetailCarteController
    class CreationCarteController
    class BattleController
    class AlerteUtil {
        +afficherErreur(ErreurReseau)
        +afficherInfo(String)
    }

    NetworkClient --> ProtocoleClient
    NetworkClient o-- NetworkListener
    ClientState ..|> NetworkListener
    ConnexionController ..|> NetworkListener
    InscriptionController ..|> NetworkListener
    DashboardController ..|> NetworkListener
    ListeCartesController ..|> NetworkListener
    DetailCarteController ..|> NetworkListener
    CreationCarteController ..|> NetworkListener
    BattleController ..|> NetworkListener
    ClientApplication --> NetworkClient
    ClientApplication --> ClientState
    DashboardController --> ClientState
    DashboardController --> NetworkClient
    BattleController --> ClientState
    BattleController --> NetworkClient
    DetailCarteController --> NetworkClient
    ListeCartesController --> NetworkClient
    CreationCarteController --> NetworkClient
    ConnexionController --> NetworkClient
    InscriptionController --> NetworkClient
    NetworkListener ..> ErreurReseau
    AlerteUtil ..> ErreurReseau
```

### 8.3 Diagramme de séquence : recommander une carte

```mermaid
sequenceDiagram
    actor U as Utilisateur
    participant V as DetailCarteController
    participant N as NetworkClient
    participant S as Serveur C
    participant CS as ClientState

    U->>V: Clique sur « Recommander »
    V->>N: envoyerRecommandation(carteId)
    Note over N: écriture via executeurEnvoi,<br>le thread JavaFX n'est pas bloqué
    N->>S: RECOMMEND|idCarte
    alt Succès
        S-->>N: OK_RECOMMEND|idCarte|nouvelleValeur
        N->>N: threadEcoute : decoder + Platform.runLater
        N->>CS: onRecommandationMiseAJour (ClientState en premier)
        N->>V: onRecommandationMiseAJour
        V-->>U: Compteur et bouton mis à jour
    else Refus
        S-->>N: ERROR|409|Déjà recommandée
        N->>V: onErreurRecue
        V-->>U: Popup non bloquante (AlerteUtil)
    end
```

## 9. Annexe

### Code UML

Les diagrammes ci-dessus sont écrits en Mermaid et se rendent directement dans GitLab. Le code source se trouve dans les blocs `mermaid` des sections 8.1 à 8.3 : pour produire une image (PDF, rapport), il suffit de le copier dans un éditeur Mermaid ou de le passer à `mmdc` (mermaid-cli).
