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
| nb_recommandation  | double | Nombre de recommandation de la carte telle que calculée et transmise par le serveur. |

| Méthode                                                                                                    | Retour       | Description                                                                                      |
|-------------------------------------------------------------------------------------------------------------|--------------|----------------------------------------------------------------------------------------------------|
| Carte(int id, String titre, String description, int proprietaireId, String createurId, StatutCarte statut, double valeur) | —            | Constructeur complet, utilisé à la réception des données depuis le serveur.                        |
| getId()                                                                                                      | int          | Retourne l'identifiant unique de la carte.                                                         |
| getTitre()                                                                                                   | String       | Retourne le libellé de l'objet recommandé.                                                         |
| getDescription()                                                                                             | String       | Retourne la description de la carte.                                                               |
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
| Utilisateur(int id, String pseudo)    | —       | Constructeur minimal à la connexion, avant réception de la réputation. |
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
| Battle(int id, int carteAId, int carteBId)                                                     | —          | Constructeur au lancement d'une battle, avant les premiers votes.                   |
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
| Recommandation(int id, int utilisateurId, int carteId, long horodatage) | —  | Constructeur à la création ; active vaut true par défaut.                             |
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
| ActionCarte(int id, int carteId, int utilisateurId, TypeAction type)  | —            | Constructeur à l'émission d'une demande ; statut initialisé à EN_ATTENTE.             |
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

# 2.6. Diagramme de classes

 --> A ajouté Diagramme de Classes - Modèle du client


