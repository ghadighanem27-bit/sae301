## 5. Protocole de Communication (Sockets)

### 5.1. Choix Technologiques et Gestion des Connexions

La communication entre la plateforme cliente (qu'il s'agisse d'un utilisateur humain via l'interface JavaFX ou d'un client automatique de type bot) et le serveur central s'effectue de manière exclusive par le biais de Sockets TCP sur le port 8000. 

Pour initier la connexion, le client doit explicitement fournir l'adresse IP et le port du serveur. Afin de garantir la stabilité de la plateforme, le serveur accepte les connexions entrantes dans la limite d'un nombre maximum d'utilisateurs connectés, limite que nous avons définie à l'avance.

Grâce à l'architecture multitâche du serveur, les demandes des différents clients sont exécutées en parallèle : la réception d'un paquet réseau ou l'exécution d'un calcul cryptographique lourd pour un client spécifique ne bloque jamais le traitement des requêtes des autres utilisateurs.

### 5.2. Architecture des Échanges (Parser et Asynchronisme)

Le traitement des messages obéit à un flux strict et à deux direction :

*   **Côté Serveur (C) :** Le **Module Réseau** intercepte les connexions entrantes et réceptionne les données brutes sur la socket. Ces données sont ensuite passées au **Module Protocole (Parser)**, chargé de décoder les chaînes de caractères pour les transformer en commandes exploitables par le **Module Contrôleur (Logique Métier)**.
*   **Côté Client (Java) :** Les échanges sont gérés par la couche `NetworkClient`. Ce composant réseau s'exécute de manière non simultané pour garantir que l'interface graphique JavaFX ne soit jamais bloquée pendant l'attente d'une réponse du serveur. Les réponses décodées mettent ensuite à jour le Modèle (POJO) local.

Pour assurer une lecture réseau simple, légère et prévisible, la syntaxe de notre protocole applicatif repose sur des chaînes de caractères utilisant le symbole `|` comme séparateur standard entre l'instruction principale et ses différents arguments.

### 5.3. Dictionnaire du Protocole Applicatif (Requêtes et Réponses)

Conformément aux exigences du cahier des charges, le protocole supporte l'intégralité des actions métier de la plateforme. Les données reçues du serveur servent à remplir directement les objets du modèle Java.

| Action Métier | Requête envoyée au Serveur (Client) | Réponse attendue du Serveur (Validation) |
| :--- | :--- | :--- |
| **Connexion / Authentification** | `LOGIN|pseudo` | `OK_LOGIN|idUtilisateur|valeur` |
| **Création d'une carte** | `CREATE_CARD|titre|description` | `OK_CARD|idCarte|titre|proprietaireId|valeur` |
| **Soutenir / Recommander** | `RECOMMEND|idCarte` | `OK_RECOMMEND|idCarte|nouvelleValeur` |
| **Répudier une recommandation** | `REPUDIATE|idCarte` | `OK_REPUDIATE|idCarte|nouvelleValeur` |
| **Lancement d'une battle** | `START_BATTLE|carteAId|carteBId` | `OK_BATTLE|idBattle|carteAId|carteBId|temps` |
| **Voter lors d'une battle** | `VOTE_BATTLE|idBattle|idCarte` | `OK_VOTE|idBattle|votesA|votesB` |
| **Demander une légitimation** | `LEGITIMATE|idCarte` | `OK_LEGITIMATE|idCarte|statut` |
| **Revendiquer une carte** | `CLAIM|idCarte` | `OK_CLAIM|idCarte|nouveauProprietaireId` |
| **Authentifier une carte** | `AUTHENTICATE|idCarte` | `OK_AUTHENTICATE|idCarte|sceauAuthenticite` |

### 5.4. Gestion des Erreurs, Refus et Déconnexions

Le client ne fait pas autorité sur l'état de la plateforme ; il se contente de demander des actions. C'est le serveur qui valide ou refuse les opérations (fonds insuffisants, triche, droits manquants). 

*   **Erreurs :** En cas de refus, le serveur renvoie un message standardisé `ERROR|Code|Message` (ex: `ERROR|403|Action refusée`). Le client intercepte ce message pour afficher une notification graphique sans bloquer l'application. Les actions refusées ne sont pas inscrites dans la blockchain.
*   **Déconnexion :** Si un client se déconnecte, il libère immédiatement la socket de communication associée sur le serveur. Toutes les actions qui avaient été acceptées par le serveur avant cette déconnexion demeurent enregistrées dans la blockchain. Suite à son départ, toute action nécessitant l'intervention de cet utilisateur sera automatiquement refusée par le serveur ou traitée selon une règle d'absence prédéfinie.