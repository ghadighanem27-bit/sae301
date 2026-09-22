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
| valeur | double | Valeur de la carte telle que calculée et transmise par le serveur. |


# 2.2. Classe Utilisateur

Permet de lister les utilisateurs connectés et de suivre leurs actions dans le tableau de bord.

| Attribut | Type | Description |
|---|---|---|
| id | int | Identifiant unique de l'utilisateur.|
| pseudo | String | Nom affiché dans l'interface.|
| valeur | int | Score de réputation calculé par le serveur (ex. : cartes possédées, recommandations reçues). |
| connecte | boolean | Indique si l'utilisateur est actuellement connecté au serveur. |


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


# 2.4. Classe Recommandation

Lie un utilisateur à une carte et permet de retrouver, côté client, les cartes recommandées ainsi que les recommandations reçues.

| Attribut    | Type    | Description                                      |
|-------------|---------|--------------------------------------------------|
| id          | int  | Identifiant unique de la recommandation.        |
| utilisateurId | int | Utilisateur ayant émis la recommandation.       |
| carteId     | int  | Carte recommandée.                               |
| horodatage  | long    | Date/heure de l'action, reçue du serveur.        |
| active      | boolean | false si la recommandation a été annulé par l'utilisateur. |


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


# 2.6. Diagramme de classes

 --> A ajouté Diagramme de Classes - Modèle du client


