### Architecture du client Java/JavaFX

Cette partie de la spécification technique décrit l'architecture retenue pour le client Java/JavaFX de la plateforme de recommandations. Conformément aux points de vigilance de l'orientation d'architecture, elle vise en particulier à séparer clairement l'interface graphique des traitements réseau et métier, à ne jamais bloquer l'interface pendant une communication avec le serveur, et à organiser le code du client de façon lisible et testable. Le serveur en C reste seul décisionnaire : le client ne fait que demander des actions et afficher les résultats qu'il reçoit ; il n'accède jamais directement à PostgreSQL ni à la blockchain.


## 1. Adopter le patron d'architecture MVC (Modèle - Vue - Contrôleur)

Le cahier des charges impose que « l'interface JavaFX reste séparée des traitements réseau et métier ». Le patron Modèle-Vue-Contrôleur (MVC) répond directement à cette exigence en isolant trois responsabilités distinctes au sein du client :

| Composant | Rôle | Exemple dans le projet |
|---|---|---|
| Modèle (Model) | Représente l’état local du client : les données reçues du serveur, mises en cache pour l’affichage. Le contenu ne contient ni code réseau, ni code d’affichage. | Carte, Utilisateur, Battle, Recommandation, ActionCarte |
| Vue (View) | Décrit la présentation graphique sans logique métier : mise en page, composants visuels, liaisons de données (bindings) simples. | connexion.fxml, dashboard.fxml, creation_carte.fxml, battle.fxml |
| Contrôleur (Controller) | Fait le lien entre la Vue et le Modèle : intercepte les événements utilisateur, déclenche les requêtes réseau via NetworkClient, et met à jour la Vue lorsque le Modèle change. | DashboardController, BattleController, CreationCarteController |

Ce découpage présente trois intérêts directs pour le projet. D'abord, il rend le code testable : les classes du Modèle sont de simples structures de données, indépendantes de JavaFX et du réseau, et peuvent donc être testées unitairement sans lancer d'interface graphique ni de serveur. Ensuite, il limite l'impact des évolutions du protocole applicatif : si le format des messages échangés avec le serveur évolue, les adaptations restent principalement concentrées dans la couche réseau et, si nécessaire, dans les classes du Modèle, sans nécessiter de modifier directement les vues. Enfin, il centralise les traitements réseau afin d'éviter de disperser les appels au serveur dans les différentes classes de l'application. Chaque paquetage possède ainsi une responsabilité clairement définie.

Le MVC est complété, côté client, par une quatrième responsabilité qui n'a pas d'équivalent direct côté serveur : la couche réseau (NetworkClient), détaillée en section 3. Cette couche n'est pas un « Contrôleur » au sens MVC : elle ne connaît ni la Vue ni les événements utilisateur. Son rôle est de gérer les échanges avec le serveur et de fournir au Contrôleur une interface permettant d'envoyer et de recevoir les données.


## 2. Modéliser les données côté client (le modèle)

Le client ne fait pas autorité sur l'état de la plateforme - c'est le serveur qui tient ce rôle, conformément au cahier des charges. Les classes du Modèle ne sont donc pas des entités métier complètes : ce sont des objets Java simples (POJO), qui reflètent temporairement l'état communiqué par le serveur et qui sont mis à jour à chaque message reçu. Elles ne contiennent aucune règle de validation métier (celles-ci restent du ressort exclusif du serveur) : elles portent uniquement les données nécessaires à l'affichage.


# 2.1. Classe Carte

Reprend les attributs minimaux imposés par le cahier des charges pour une carte : identifiant, propriétaire courant, créateur, statut et données décrivant l'objet recommandé, ainsi qu'une valeur calculée côté serveur et simplement reflétée côté client.

| Attribut | Type | Description |
|---|---|---|
| id | int | Identifiant unique généré par le serveur à la création. |
| titre | String | Libellé de l'objet recommandé (nom de la ville). |
| description | String | Texte détaillant la ville. |
| proprietaireId | int | Identifiant de l'utilisateur propriétaire courant. |
| createurId | String | Identifiant de l'utilisateur créateur d'origine. |
| statut | StatutCarte (enum) | ACTIVE, INACTIVE ou ARCHIVEE - reflète l'état côté serveur. |
| imageUrl | String | URL de l'image de la carte (facultative, null ou vide si absente), transmise par le serveur ; immuable après création. |
| nb_recommandation  | double | Nombre de recommandation de la carte telle que calculée et transmise par le serveur. |

| Méthode                                                                                                    | Retour       | Description                                                                                      |
|-------------------------------------------------------------------------------------------------------------|--------------|----------------------------------------------------------------------------------------------------|
| Carte(int id, String titre, String description, int proprietaireId, String createurId, StatutCarte statut, double valeur, String imageUrl) | -            | Constructeur complet, utilisé à la réception des données depuis le serveur.                        |
| getId()                                                                                                      | int          | Retourne l'identifiant unique de la carte.                                                         |
| getTitre()                                                                                                   | String       | Retourne le libellé de l'objet recommandé.                                                         |
| getDescription()                                                                                             | String       | Retourne la description de la carte.                                                               |
| getImageUrl()                                                                                                | String       | Retourne l'URL de l'image de la carte (peut être vide). |
| getProprietaireId()                                                                                          | int          | Retourne l'identifiant du propriétaire courant.                                                    |
| getCreateurId()                                                                                              | String       | Retourne l'identifiant du créateur d'origine.                                                      |
| getStatut()                                                                                                  | StatutCarte  | Retourne le statut courant de la carte.                                                            |
| setStatut(StatutCarte statut)                                                                                | void         | Met à jour le statut local suite à un message du serveur.                                          |
| getValeur()                                                                                                  | double       | Retourne la valeur courante de la carte.                                                           |
| setValeur(double valeur)                                                                                     | void         | Met à jour la valeur locale suite à un message du serveur.                                         |
| estActive()                                                                                                  | boolean      | Renvoie statut == StatutCarte.ACTIVE. Sert à filtrer les cartes proposables à une action.           |
| estPossedeePar(int utilisateurId)                                                                            | boolean      | Renvoie proprietaireId == utilisateurId. Sert à construire l'affichage « mes cartes ».             |
| mettreAJour(StatutCarte statut, int proprietaireId, double valeur)                                           | void         | Met à jour l'état local (statut, propriétaire, valeur) à partir d'un message serveur.              |
| equals(Object o)                                                                                             | boolean      | Égalité basée uniquement sur id.                                                                    |
| hashCode()                                                                                                   | int          | Cohérent avec equals, basé sur id.                                                                  |
| toString()                                                                                                   | String       | Représentation lisible pour le débogage et les logs.                                               |

# 2.2. Classe Utilisateur

Permet de lister les utilisateurs connectés et de suivre leurs actions dans le tableau de bord.

| Attribut | Type | Description |
|---|---|---|
| id | int | Identifiant unique de l'utilisateur.|
| pseudo | String | Nom affiché dans l'interface.|
| valeur | int | Score de réputation calculé par le serveur (ex. : cartes possédées, recommandations reçues). |
| connecte | boolean | Indique si l'utilisateur est actuellement connecté au serveur. |

| Méthode                              | Retour  | Description                                                        |
|----------------------------------------|---------|---------------------------------------------------------------------|
| Utilisateur(int id, String pseudo)    | -       | Constructeur minimal à la connexion, avant réception de la réputation. |
| getId()                               | int     | Retourne l'identifiant unique de l'utilisateur.                    |
| getPseudo()                           | String  | Retourne le nom affiché dans l'interface.                          |
| getValeur()                           | int     | Retourne le score de réputation courant.                           |
| setValeur(int valeur)                 | void    | Met à jour le score de réputation suite à un message du serveur.  |
| isConnecte()                          | boolean | Indique si l'utilisateur est connecté.                             |
| setConnecte(boolean connecte)         | void    | Met à jour l'état de connexion suite à un message du serveur.     |
| mettreAJour(int valeur, boolean connecte) | void | Met à jour la réputation et l'état de connexion.                   |
| equals(Object o)                      | boolean | Égalité basée uniquement sur id.                                    |
| hashCode()                            | int     | Cohérent avec equals, basé sur id.                                  |
| toString()                            | String  | Représentation lisible (pseudo + statut de connexion).             |

# 2.3. Classe Battle

Score de réputation calculé par le serveur (ex. : cartes possédées, recommandations reçues).

| Attribut | Type | Description |
|---|---|---|
| id | int | Identifiant unique de la battle. |
| carteAId / carteBId | int | Identifiants des deux cartes confrontées. |
| votesA / votesB | int | Nombre de votes reçus par chaque carte. |
| tempsRestant | int | Temps restant avant la clôture du vote, en secondes. |
| etat | EtatBattle (enum) | EN_COURS ou TERMINEE. |
| idGagnant | int | Identifiant de la carte ayant remporté la battle (null si en cours). |

| Méthode                                                                                       | Retour     | Description                                                                       |
|--------------------------------------------------------------------------------------------------|------------|-------------------------------------------------------------------------------------|
| Battle(int id, int carteAId, int carteBId)                                                     | -          | Constructeur au lancement d'une battle, avant les premiers votes.                   |
| getId()                                                                                         | int        | Retourne l'identifiant unique de la battle.                                        |
| getCarteAId()                                                                                   | int        | Retourne l'identifiant de la première carte engagée.                              |
| getCarteBId()                                                                                   | int        | Retourne l'identifiant de la seconde carte engagée.                               |
| getVotesA()                                                                                     | int        | Retourne le nombre de votes reçus par la carte A.                                 |
| setVotesA(int votesA)                                                                           | void       | Met à jour le nombre de votes de la carte A.                                      |
| getVotesB()                                                                                     | int        | Retourne le nombre de votes reçus par la carte B.                                 |
| setVotesB(int votesB)                                                                           | void       | Met à jour le nombre de votes de la carte B.                                      |
| getTempsRestant()                                                                               | int        | Retourne le temps restant avant clôture, en secondes.                             |
| setTempsRestant(int tempsRestant)                                                               | void       | Met à jour le temps restant.                                                       |
| getEtat()                                                                                       | EtatBattle | Retourne l'état courant de la battle.                                              |
| setEtat(EtatBattle etat)                                                                        | void       | Met à jour l'état de la battle.                                                    |
| getIdGagnant()                                                                                  | int        | Retourne l'identifiant de la carte gagnante (si terminée).                        |
| setIdGagnant(int idGagnant)                                                                     | void       | Enregistre la carte gagnante suite au message du serveur.                         |
| estEnCours()                                                                                    | boolean    | Renvoie etat == EtatBattle.EN_COURS.                                               |
| estTerminee()                                                                                   | boolean    | Renvoie etat == EtatBattle.TERMINEE.                                               |
| getVotesTotal()                                                                                 | int        | Renvoie votesA + votesB.                                                            |
| mettreAJour(int votesA, int votesB, int tempsRestant, EtatBattle etat, int idGagnant)           | void       | Met à jour l'ensemble de l'état de la battle à chaque message serveur.            |
| equals(Object o)                                                                                | boolean    | Égalité basée uniquement sur id.                                                    |
| hashCode()                                                                                      | int        | Cohérent avec equals, basé sur id.                                                  |
| toString()                                                                                      | String     | Représentation lisible (cartes engagées, score, état).                            |

# 2.4. Classe Recommandation

Lie un utilisateur à une carte et permet de retrouver, côté client, les cartes recommandées ainsi que les recommandations reçues.

| Attribut    | Type    | Description                                      |
|-------------|---------|--------------------------------------------------|
| id          | int  | Identifiant unique de la recommandation.        |
| utilisateurId | int | Utilisateur ayant émis la recommandation.       |
| carteId     | int  | Carte recommandée.                               |
| horodatage  | long    | Date/heure de l'action, reçue du serveur.        |
| active      | boolean | false si la recommandation a été annulé par l'utilisateur. |

| Méthode                                                        | Retour  | Description                                                                          |
|-------------------------------------------------------------------|---------|-----------------------------------------------------------------------------------------|
| Recommandation(int id, int utilisateurId, int carteId, long horodatage) | -  | Constructeur à la création ; active vaut true par défaut.                             |
| getId()                                                        | int     | Retourne l'identifiant unique de la recommandation.                                   |
| getUtilisateurId()                                             | int     | Retourne l'identifiant de l'utilisateur ayant émis la recommandation.                 |
| getCarteId()                                                   | int     | Retourne l'identifiant de la carte recommandée.                                       |
| getHorodatage()                                                | long    | Retourne la date/heure de l'action.                                                    |
| isActive()                                                     | boolean | Indique si la recommandation contribue encore à la valeur de la carte.                |
| setActive(boolean active)                                      | void    | Met à jour l'état actif/inactif de la recommandation.                                 |
| repudier()                                                     | void    | Positionne active à false localement, à réception de la confirmation du serveur.      |
| equals(Object o)                                                | boolean | Égalité basée uniquement sur id.                                                        |
| hashCode()                                                      | int     | Cohérent avec equals, basé sur id.                                                      |
| toString()                                                      | String  | Représentation lisible.                                                                 |

# 2.5. Classe ActionCarte

Le cahier des charges décrit trois actions proches par leur cycle de vie : demande de légitimation, revendication d'une carte et authentification d'une carte. Plutôt que de créer trois classes quasi identiques côté client, le Modèle regroupe ces cas dans une seule classe ActionCarte distinguée par un attribut de type énuméré, ce qui limite la duplication et facilite l'affichage dans une même liste du tableau de bord (« cartes authentifiées et revendiquées »).

| Attribut     | Type                | Description                                      |
|--------------|---------------------|--------------------------------------------------|
| id           | int              | Identifiant unique de l'action.                  |
| carteId      | int              | Carte concernée.                                 |
| utilisateurId | int             | Utilisateur à l'origine de la demande.           |
| type         | TypeAction (enum)   | LEGITIMATION, REVENDICATION ou AUTHENTIFICATION. |
| statut       | StatutAction (enum) | EN_ATTENTE, ACCEPTEE ou REFUSEE.                 |
| horodatage   | long                | Date/heure de l'action, reçue du serveur.        |

| Méthode                                                            | Retour       | Description                                                                          |
|------------------------------------------------------------------------|--------------|-----------------------------------------------------------------------------------------|
| ActionCarte(int id, int carteId, int utilisateurId, TypeAction type)  | -            | Constructeur à l'émission d'une demande ; statut initialisé à EN_ATTENTE.             |
| getId()                                                            | int          | Retourne l'identifiant unique de l'action.                                            |
| getCarteId()                                                       | int          | Retourne l'identifiant de la carte concernée.                                         |
| getUtilisateurId()                                                 | int          | Retourne l'identifiant de l'utilisateur à l'origine de la demande.                    |
| getType()                                                          | TypeAction   | Retourne le type de l'action (LEGITIMATION, REVENDICATION, AUTHENTIFICATION).         |
| getStatut()                                                        | StatutAction | Retourne le statut courant de la demande.                                             |
| setStatut(StatutAction statut)                                     | void         | Met à jour le statut suite à un message du serveur.                                   |
| getHorodatage()                                                    | long         | Retourne la date/heure de l'action.                                                    |
| estEnAttente()                                                     | boolean      | Renvoie statut == StatutAction.EN_ATTENTE.                                            |
| estAcceptee()                                                      | boolean      | Renvoie statut == StatutAction.ACCEPTEE.                                              |
| estRefusee()                                                       | boolean      | Renvoie statut == StatutAction.REFUSEE.                                               |
| mettreAJour(StatutAction statut, long horodatage)                  | void         | Met à jour le statut de la demande à réception de la réponse du serveur.              |
| equals(Object o)                                                    | boolean      | Égalité basée uniquement sur id.                                                        |
| hashCode()                                                          | int          | Cohérent avec equals, basé sur id.                                                      |
| toString()                                                          | String       | Représentation lisible, incluant le type pour distinguer les trois cas.               |


# 2.6. Énumérations du modèle

Le Modèle s'appuie sur quatre énumérations pour représenter de façon sûre et lisible les différents états et types que le serveur peut communiquer au client. Utiliser des `enum` plutôt que des chaînes de caractères libres évite les erreurs de saisie, permet au compilateur Java de vérifier l'exhaustivité des cas traités (`switch`), et rend le code plus explicite à la lecture que des constantes numériques.

| Énumération   | Valeurs                                         | Utilisée par        | Description                                                        |
|---------------|--------------------------------------------------|----------------------|-------------------------------------------------------------------|
| StatutCarte   | ACTIVE, INACTIVE, ARCHIVEE                       | Carte                | Reflète l'état courant d'une carte tel que déterminé par le serveur. |
| EtatBattle    | EN_COURS, TERMINEE                               | Battle                | Indique si une battle accepte encore des votes ou si le résultat est acté. |
| TypeAction    | LEGITIMATION, REVENDICATION, AUTHENTIFICATION    | ActionCarte           | Distingue les trois demandes proches gérées par une même classe.  |
| StatutAction  | EN_ATTENTE, ACCEPTEE, REFUSEE                    | ActionCarte           | Suit le cycle de vie d'une demande de légitimation, revendication ou authentification. |


# 2.7. Diagramme de classe modèle de données (Modèle du client)

![Diagramme de classe modèle de données (Modèle du client)](image_Client/DiagrammeJava.png)


 # 3.0. Couche réseau

Cette partie regroupe les deux éléments qui assurent la communication entre le client et le serveur : la classe `NetworkClient`, qui gère la socket TCP et l'envoi des demandes, et l'interface `NetworkListener`, qui permet aux Contrôleurs de recevoir les réponses du serveur de façon asynchrone. Comme précisé en section 1, cette couche ne fait partie d'aucun des trois éléments du MVC : elle ne connaît ni la Vue ni les événements utilisateur, et centralise l'ensemble des traitements réseau du client en un point unique.

 # 3.1. Classe NetworkClient

Cette classe n'appartient à aucune des trois couches du MVC : elle ne connaît ni la Vue ni les événements utilisateur, et ne contient aucune règle métier. Son unique rôle est de gérer la socket TCP vers le serveur C - envoi des demandes d'action et réception asynchrone des réponses - sans jamais bloquer le thread JavaFX, conformément à la contrainte du cahier des charges. Les Contrôleurs lui délèguent l'ensemble des traitements réseau et sont notifiés en retour via le pattern observateur (interface `NetworkListener`), ce qui centralise la communication avec le serveur en un point unique du code plutôt que de la disperser dans chaque écran.

| Attribut       | Type                        | Description                                                                    |
|----------------|-----------------------------|-----------------------------------------------------------------------------------|
| socket         | Socket                      | Connexion TCP ouverte vers le serveur C.                                        |
| adresseIp      | String                      | Adresse IP du serveur, renseignée à la connexion.                              |
| port           | int                         | Port du serveur, renseigné à la connexion.                                      |
| connecte       | boolean                     | Indique si la socket est actuellement ouverte.                                  |
| threadEcoute   | Thread                      | Thread dédié à la lecture des messages entrants, pour ne pas bloquer l'UI.      |
| ecouteurs      | List<NetworkListener>       | Liste des Contrôleurs enregistrés pour recevoir les messages du serveur (pattern observateur). |

| Méthode                                                          | Retour  | Description                                                                                                    |
|-----------------------------------------------------------------|---------|-------------------------------------------------------------------------------------------------------------------|
| connecter(String adresseIp, int port)                           | boolean | Ouvre la socket vers le serveur, démarre le thread d'écoute des messages entrants. Ne bloque pas l'UI (exécuté en Task). |
| deconnecter()                                                    | void    | Ferme proprement la socket et arrête le thread d'écoute, libère les ressources côté client.                     |
| estConnecte()                                                    | boolean | Indique si la socket est actuellement ouverte avec le serveur.                                                   |
| envoyerCreationCarte(String titre, String pays, String description, String imageUrl) | void | Envoie une demande de création de carte au serveur, de façon asynchrone. |
| envoyerRecommandation(int carteId)                               | void    | Envoie une demande de recommandation pour une carte donnée.                                                     |
| envoyerRepudiation(int recommandationId)                         | void    | Envoie une demande de répudiation d'une recommandation.                                                          |
| envoyerLancementBattle(int carteAId, int carteBId)               | void    | Envoie une demande de lancement de battle entre deux cartes.                                                    |
| envoyerVoteBattle(int battleId, int carteId)                     | void    | Envoie un vote pour une carte engagée dans une battle.                                                          |
| envoyerDemandeLegitimation(int carteId)                          | void    | Envoie une demande de légitimation sur une carte.                                                                |
| envoyerRevendication(int carteId)                                | void    | Envoie une demande de revendication d'une carte.                                                                 |
| envoyerAuthentification(int carteId)                             | void    | Envoie une demande d'authentification d'une carte.                                                              |
| envoyerDemandeRestaurationContexte()                             | void    | Demande au serveur le contexte de l'utilisateur (cartes, recommandations, battles) juste après connexion.       |
| ajouterEcouteur(NetworkListener ecouteur)                        | void    | Enregistre un Contrôleur comme destinataire des messages reçus du serveur (pattern observateur).                |
| retirerEcouteur(NetworkListener ecouteur)                        | void    | Désenregistre un Contrôleur (ex. à la fermeture d'une vue) pour éviter les fuites mémoire.                     |
| traiterMessageEntrant(String message)                            | void    | Analyse un message brut reçu du serveur, le convertit en objet du Modèle, puis notifie les écouteurs concernés via Platform.runLater. |
| envoyerMessageBrut(String message)                               | void    | Méthode interne d'envoi effectif sur la socket ; utilisée par les méthodes envoyerXxx ci-dessus.                |


# 3.1. Interface NetworkListener

Cette interface définit le contrat de notification entre `NetworkClient` et les Contrôleurs. Elle permet à `NetworkClient` de notifier les Contrôleurs sans connaître leur type concret (pattern observateur), et à chaque Contrôleur de ne réagir qu'aux événements réseau qui le concernent. Toutes les méthodes sont appelées de façon asynchrone par `NetworkClient` via `Platform.runLater(...)`, ce qui garantit que la mise à jour de l'interface reste toujours effectuée sur le thread JavaFX, même si le message est reçu sur `threadEcoute`.


| Méthode                                              | Retour | Description                                                                                  |
|--------------------------------------------------------|--------|--------------------------------------------------------------------------------------------------|
| onCarteRecue(carte : Carte)                            | void   | Appelée lorsqu'une carte est créée ou mise à jour côté serveur (création, changement de statut ou de propriétaire). |
| onUtilisateurMisAJour(utilisateur : Utilisateur)       | void   | Appelée lorsqu'un utilisateur se connecte, se déconnecte, ou voit son score de réputation évoluer. |
| onBattleMiseAJour(battle : Battle)                     | void   | Appelée à chaque évolution d'une battle en cours (nouveau vote, décompte du temps restant).     |
| onBattleTerminee(battle : Battle)                      | void   | Appelée lorsqu'une battle passe à l'état TERMINEE, avec la carte gagnante renseignée.            |
| onErreurRecue(erreur : ErreurReseau)                   | void   | Appelée sur tout refus ou erreur renvoyé par le serveur (voir section 8, ErreurReseau).          |


# 4. Contrôleurs et interfaces graphiques (couche Contrôleur/Vue)

Cette partie regroupe les classes JavaFX du client : `ConnexionController`, `DashboardController`, `BattleController` et `CreationCarteController`. Chaque Contrôleur construit lui-même son interface en Java (instanciation des composants graphiques, positionnement dans un conteneur, attachement des gestionnaires d'événements via `setOnAction(...)`), et joue donc à la fois le rôle de Contrôleur et de Vue au sens du patron MVC décrit en section 1. Aucun de ces Contrôleurs n'accède directement à la socket ou n'applique de règle métier : ils délèguent systématiquement les échanges avec le serveur à `NetworkClient` et se contentent d'afficher les données du Modèle qu'ils reçoivent en retour, via l'interface `NetworkListener`.


# 4.1. Classe ClientApplication

Point d'entrée du client JavaFX. Cette classe démarre l'application, ouvre la fenêtre principale (Stage) et gère la navigation entre les écrans en changeant la Scene affichée. Elle instancie l'unique NetworkClient du client et le transmet aux Contrôleurs successifs, ce qui garantit qu'une seule connexion socket est ouverte par client, conformément au cahier des charges (un processus client = une connexion vers le serveur).

| Attribut       | Type          | Description                                                                 |
|----------------|---------------|---------------------------------------------------------------------------------|
| stage          | Stage         | Fenêtre principale de l'application, réutilisée pour tous les écrans.       |
| networkClient  | NetworkClient | Instance unique de la couche réseau, partagée par tous les Contrôleurs.     |

| Méthode                                      | Retour | Description                                                                                                  |
|-------------------------------------------------|--------|--------------------------------------------------------------------------------------------------------------|
| start(Stage stage)                              | void   | Point d'entrée JavaFX standard : instancie NetworkClient, crée ConnexionController et affiche la première Scene. |
| afficherEcran(Parent racine, String titre)      | void   | Remplace le contenu de la Scene courante par la racine d'un Contrôleur donné (navigation entre écrans).       |
| afficherConnexion()                             | void   | Instancie ConnexionController et l'affiche via afficherEcran(...).                                            |
| afficherDashboard(Utilisateur utilisateurCourant) | void | Instancie DashboardController avec le contexte restauré et l'affiche.                                        |
| afficherCreationCarte()                         | void   | Instancie CreationCarteController et l'affiche par-dessus ou à la place du Dashboard.                        |
| afficherBattle(Battle battle)                   | void   | Instancie BattleController pour la battle sélectionnée et l'affiche.                                          |
| main(String[] args)                             | void   | Point d'entrée Java standard, appelle Application.launch(...).                                               |


# 4.2. Classe ConnexionController

Gère l'écran d'accueil de l'application : saisie de l'adresse IP, du port du serveur et du pseudo de l'utilisateur, puis déclenchement de la connexion via NetworkClient. C'est le point d'entrée du client, avant l'affichage du tableau de bord.

| Attribut          | Type          | Description                                                              |
|-------------------|---------------|------------------------------------------------------------------------------|
| racine            | VBox          | Conteneur racine de la vue, construit et peuplé en Java.                |
| champAdresseIp    | TextField     | Champ de saisie de l'adresse IP du serveur, instancié dans le constructeur. |
| champPort         | TextField     | Champ de saisie du port du serveur.                                     |
| champPseudo       | TextField     | Champ de saisie du pseudo de l'utilisateur.                             |
| labelErreur       | Label         | Zone d'affichage d'un message d'erreur ou de refus de connexion.        |
| boutonConnecter   | Button        | Bouton déclenchant la tentative de connexion.                           |
| networkClient     | NetworkClient | Référence vers la couche réseau, utilisée pour lancer la connexion.     |

| Méthode                                  | Retour | Description                                                                                          |
|--------------------------------------------|--------|----------------------------------------------------------------------------------------------------------|
| ConnexionController(NetworkClient networkClient) | -  | Construit l'interface en Java (instanciation des composants, positionnement dans racine) et enregistre la référence réseau. |
| construireInterface()                      | void   | Crée et assemble les composants graphiques (champs, bouton, label) et attache les gestionnaires d'événements. |
| getRacine()                                | VBox   | Retourne le conteneur racine, pour intégration dans la fenêtre principale (Scene). |
| onConnecterClicked()                       | void   | Gestionnaire attaché via boutonConnecter.setOnAction(...) ; lit les champs saisis. |
| validerChampsConnexion()                   | boolean | Vérifie que les champs saisis sont non vides et syntaxiquement corrects avant envoi (contrôle de forme uniquement). |
| lancerConnexionAsync(String ip, int port, String pseudo) | void | Appelle NetworkClient.connecter(...) dans une Task JavaFX pour ne pas bloquer l'UI pendant l'établissement de la socket. |
| onConnexionReussie()                       | void   | Callback appelé sur succès : bascule vers la vue Dashboard et déclenche la restauration du contexte. |
| onConnexionEchouee(String raison)          | void   | Callback appelé en cas d'échec ou de refus ; met à jour labelErreur avec le message reçu. |


# 4.3. Classe DashboardController

Vue principale de l'application, affichée juste après la connexion. Elle centralise l'affichage des informations imposées par le cahier des charges : cartes créées et possédées, recommandations données et reçues, utilisateurs connectés, battles en cours ou terminées, et cartes authentifiées ou revendiquées. C'est depuis cette vue que l'utilisateur déclenche la plupart des actions (recommander, répudier, légitimer, revendiquer, authentifier) et navigue vers les autres écrans (création de carte, battle).

| Attribut               | Type                          | Description                                                                 |
|------------------------|--------------------------------|---------------------------------------------------------------------------------|
| racine                 | BorderPane                    | Conteneur racine de la vue, construit et peuplé en Java.                    |
| listeCartes            | ObservableList<Carte>         | Cartes créées et possédées par l'utilisateur, liées à une ListView.         |
| listeRecommandations   | ObservableList<Recommandation> | Recommandations données et reçues par l'utilisateur.                       |
| listeUtilisateurs      | ObservableList<Utilisateur>   | Utilisateurs actuellement connectés à la plateforme.                       |
| listeBattles           | ObservableList<Battle>        | Battles en cours ou terminées impliquant l'utilisateur.                    |
| listeActionsCarte      | ObservableList<ActionCarte>   | Cartes authentifiées et revendiquées, à afficher dans le tableau de bord.  |
| vueCartes              | ListView<Carte>               | Composant graphique listant les cartes, instancié en Java et lié à listeCartes. |
| vueUtilisateurs        | ListView<Utilisateur>         | Composant graphique listant les utilisateurs connectés.                    |
| vueBattles             | ListView<Battle>              | Composant graphique listant les battles.                                    |
| boutonNouvelleCarte    | Button                        | Bouton d'ouverture de l'écran de création de carte.                        |
| utilisateurCourant     | Utilisateur                   | Utilisateur actuellement connecté sur ce client.                           |
| networkClient          | NetworkClient                 | Référence vers la couche réseau, utilisée pour envoyer les demandes d'action. |

| Méthode                                       | Retour | Description                                                                                                  |
|--------------------------------------------------|--------|------------------------------------------------------------------------------------------------------------------|
| DashboardController(NetworkClient networkClient, Utilisateur utilisateurCourant) | - | Construit l'interface en Java, initialise les listes observables et s'enregistre comme écouteur auprès de NetworkClient. |
| construireInterface()                            | void   | Crée et assemble les composants graphiques (ListView, boutons) et lie les listes observables aux vues. |
| getRacine()                                      | BorderPane | Retourne le conteneur racine, pour intégration dans la fenêtre principale. |
| afficherContexteRestaure(List<Carte> cartes, List<Recommandation> recommandations, List<Battle> battles, List<ActionCarte> actions) | void | Peuple les listes de l'interface à réception du contexte restauré à la connexion. |
| onNouvelleCarteClicked()                         | void   | Gestionnaire attaché via boutonNouvelleCarte.setOnAction(...) ; ouvre la vue liée à CreationCarteController. |
| onRecommanderClicked(Carte carte)                | void   | Déclenché sur sélection d'une carte ; appelle NetworkClient.envoyerRecommandation(...). |
| onRepudierClicked(Recommandation recommandation) | void   | Déclenché sur sélection d'une recommandation ; appelle NetworkClient.envoyerRepudiation(...). |
| onLegitimerClicked(Carte carte)                  | void   | Déclenché pour demander une légitimation ; appelle NetworkClient.envoyerDemandeLegitimation(...). |
| onRevendiquerClicked(Carte carte)                | void   | Déclenché pour revendiquer une carte ; appelle NetworkClient.envoyerRevendication(...). |
| onAuthentifierClicked(Carte carte)                | void   | Déclenché pour authentifier une carte ; appelle NetworkClient.envoyerAuthentification(...). |
| onOuvrirBattleClicked(Battle battle)              | void   | Ouvre la vue liée à BattleController pour la battle sélectionnée. |
| onCarteRecue(Carte carte)                         | void   | Callback réseau : met à jour ou ajoute une carte dans listeCartes. |
| onUtilisateurMisAJour(Utilisateur utilisateur)    | void   | Callback réseau : met à jour listeUtilisateurs. |
| onErreurRecue(String message)                     | void   | Callback réseau : affiche un refus ou une erreur envoyée par le serveur. |


# 4.4. Classe BattleController

Vue dédiée au suivi et au vote d'une battle sélectionnée depuis le tableau de bord. Elle affiche les deux cartes confrontées, le score en temps réel et le temps restant, et transmet le vote de l'utilisateur au serveur, seul décisionnaire du résultat final.

| Attribut          | Type     | Description                                                                 |
|-------------------|----------|-------------------------------------------------------------------------------|
| racine            | VBox     | Conteneur racine de la vue, construit et peuplé en Java.                    |
| battleCourante    | Battle   | Battle actuellement affichée et suivie par ce contrôleur.                   |
| labelCarteA       | Label    | Affiche le titre de la carte A.                                             |
| labelCarteB       | Label    | Affiche le titre de la carte B.                                             |
| labelVotesA       | Label    | Affiche le nombre de votes de la carte A.                                   |
| labelVotesB       | Label    | Affiche le nombre de votes de la carte B.                                   |
| labelTempsRestant | Label    | Affiche le temps restant avant clôture du vote.                             |
| boutonVoterA      | Button   | Bouton de vote pour la carte A.                                              |
| boutonVoterB      | Button   | Bouton de vote pour la carte B.                                              |
| networkClient     | NetworkClient | Référence vers la couche réseau, utilisée pour envoyer le vote.        |

| Méthode                             | Retour | Description                                                                                            |
|----------------------------------------|--------|----------------------------------------------------------------------------------------------------------|
| BattleController(NetworkClient networkClient, Battle battle) | - | Construit l'interface en Java à partir de la battle sélectionnée et s'enregistre comme écouteur réseau. |
| construireInterface()                  | void   | Crée et assemble les composants graphiques (labels, boutons) et attache les gestionnaires d'événements. |
| getRacine()                            | VBox   | Retourne le conteneur racine, pour intégration dans la fenêtre principale. |
| afficherBattle(Battle battle)          | void   | Charge les données d'une battle et met à jour l'affichage (cartes, scores, temps restant). |
| onVoterCarteAClicked()                 | void   | Gestionnaire attaché via boutonVoterA.setOnAction(...) ; appelle NetworkClient.envoyerVoteBattle(...). |
| onVoterCarteBClicked()                 | void   | Gestionnaire attaché via boutonVoterB.setOnAction(...) ; appelle NetworkClient.envoyerVoteBattle(...). |
| onBattleMiseAJour(Battle battle)       | void   | Callback réseau : met à jour les scores et le temps restant affichés. |
| onBattleTerminee(Battle battle)        | void   | Callback réseau : désactive les boutons de vote et affiche la carte gagnante. |
| onErreurRecue(String message)          | void   | Callback réseau : affiche un refus (ex. vote hors délai). |


# 4.5. Classe CreationCarteController

Vue permettant à l'utilisateur de saisir le titre, le pays, la description et, facultativement, l'URL d'une image pour une nouvelle carte, avant d'envoyer la demande au serveur. Elle reste ouverte en cas de refus pour permettre à l'utilisateur de corriger sa saisie, et se ferme automatiquement dès confirmation de la création par le serveur.

| Attribut          | Type       | Description                                                              |
|-------------------|------------|------------------------------------------------------------------------------|
| racine            | VBox       | Conteneur racine de la vue, construit et peuplé en Java.                 |
| champTitre        | TextField  | Champ de saisie du titre de la carte.                                    |
| champDescription  | TextArea   | Champ de saisie de la description de la carte.                           |
| champPays         | TextField  | Champ de saisie du pays de la ville.                                     |
| champImageUrl     | TextField  | Champ de saisie de l'URL de l'image (facultatif).                       |
| labelErreur       | Label      | Zone d'affichage d'un refus renvoyé par le serveur.                      |
| boutonValider     | Button     | Bouton déclenchant l'envoi de la demande de création.                    |
| networkClient     | NetworkClient | Référence vers la couche réseau, utilisée pour envoyer la demande.   |

| Méthode                             | Retour  | Description                                                                                      |
|----------------------------------------|---------|----------------------------------------------------------------------------------------------------|
| CreationCarteController(NetworkClient networkClient) | - | Construit l'interface en Java et enregistre la référence réseau. |
| construireInterface()                  | void    | Crée et assemble les composants graphiques (champs, bouton) et attache les gestionnaires d'événements. |
| getRacine()                            | VBox    | Retourne le conteneur racine, pour intégration dans la fenêtre principale. |
| onValiderCreationClicked()             | void    | Gestionnaire attaché via boutonValider.setOnAction(...) ; lit les champs saisis. |
| validerChampsSaisie()                  | boolean | Vérifie que le titre, le pays et la description sont renseignés et que l'URL d'image, si fournie, commence par `http://` ou `https://` (contrôle de forme uniquement, la validation reste côté serveur). |
| envoyerDemandeCreationAsync(String titre, String pays, String description, String imageUrl) | void | Appelle NetworkClient.envoyerCreationCarte(...) et revient au Dashboard sans bloquer l'UI. |
| onCarteRecue(Carte carte)              | void    | Callback réseau : si la carte reçue correspond à la demande envoyée, confirme la création et ferme la vue. |
| onErreurRecue(String message)          | void    | Callback réseau : met à jour labelErreur sans fermer la vue, pour permettre une correction. |


# 5. Diagramme de classe architecture applicative (Contrôleurs et réseau)

![Diagramme de classe - Architecture applicative (Contrôleurs et réseau)](image_Client/DiagrammeJavaFX.png)

> **Affichage de l'image :** les vues chargent l'image avec `new Image(url, true)` (chargement en arrière-plan, le thread JavaFX n'est jamais bloqué) et affichent une image par défaut si `imageUrl` est vide ou si le chargement échoue.