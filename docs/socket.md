# Protocole de communication (sockets)

## 1. Choix Technologiques et Gestion des Connexions

La communication entre la plateforme cliente (l'interface JavaFX de l'utilisateur) et le serveur central s'effectue de manière exclusive par le biais de Sockets TCP sur le port 8000.

Pour initier la connexion, le client doit explicitement fournir l'adresse IP et le port du serveur. Afin de garantir la stabilité de la plateforme, le serveur accepte les connexions entrantes dans la limite d'un nombre maximum d'utilisateurs connectés que nous avons établie à 20.

Grâce à l'architecture multitâche du serveur, les demandes des différents clients sont exécutées en parallèle : la réception d'un paquet réseau ou l'exécution d'un calcul cryptographique lourd pour un client spécifique ne bloque jamais le traitement des requêtes des autres utilisateurs.

## 2. Architecture des Échanges (Parser et Asynchronisme)

Le traitement des messages obéit à un flux strict et bidirectionnel :

* **Côté Serveur (C) :** Le **Module Réseau** intercepte les connexions entrantes et réceptionne les données brutes sur la socket. Ces données sont ensuite passées au **Module Protocole (Parser)**, chargé de décoder les chaînes de caractères pour les transformer en commandes exploitables par le **Module Contrôleur (Logique Métier)**.

* **Côté Client (Java) :** Les échanges sont gérés par la couche `NetworkClient`. Ce composant réseau s'exécute de manière asynchrone pour garantir que l'interface graphique JavaFX ne soit jamais bloquée pendant l'attente d'une réponse du serveur. Les réponses décodées mettent ensuite à jour le Modèle (POJO) local.

#### Diagramme de traitement d'une requête
```mermaid
sequenceDiagram
    participant C as Client (JavaFX)
    participant R as Serveur : Réseau
    participant P as Serveur : Parser
    participant M as Serveur : Contrôleur
    participant B as Blockchain & BDD

    C->>R: Envoi "START_BATTLE|id1|id2"
    R->>P: Transfert flux brut
    P->>M: Commande décodée (START_BATTLE, id1, id2)
    
    alt Requête Valide (Règles respectées)
        M->>B: Valide et inscrit dans le bloc
        B-->>M: Confirmation d'écriture
        M->>P: Formate la réponse "OK_BATTLE..."
        P->>R: Encode en chaîne de caractères
        R-->>C: Réponse "OK_BATTLE|idBattle..."
    else Requête Invalide (Ex: Carte inactive)
        M->>P: Rejet de la demande
        P->>R: Encode l'erreur
        R-->>C: Réponse "ERROR|422|Carte non active"
    end
```

## 3. Dictionnaire du Protocole Applicatif (Requêtes et Réponses)

Conformément aux exigences du cahier des charges, le protocole supporte l'intégralité des actions métier de la plateforme. Les informations récupérées suite aux requêtes permettent de renseigner automatiquement les données des classes du modèle Java.

| Action Métier | Requête envoyée au Serveur (Client) | Réponse attendue du Serveur (Validation) |
| :--- | :--- | :--- |
| **Inscription** (hors blockchain, RM-09) | REGISTER\|pseudo\|motDePasse | OK_REGISTER\|pseudo |
| **Connexion / Authentification** | LOGIN\|pseudo\|motDePasse | OK_LOGIN\|pseudo\|valeur |
| **Restaurer le contexte** | GET_CONTEXT | Suite de messages `CARD`, `REC`, `BATTLE`, `VOTE`, `ACTION`, terminée par `CONTEXT_END` |
| **Lister les cartes** | LIST_CARDS | Suite de messages `CARD` |
| **Lister les utilisateurs** | LIST_USERS | Suite de messages `USER` |
| **Création d'une carte** | CREATE_CARD\|titre\|ville\|pays\|description\|imageUrl\|creditImage | OK_CARD\|idCarte\|titre\|ville\|pays\|description\|imageUrl\|creditImage\|proprietaire\|createur\|statut\|nbRecommandations\|authentifiee |
| **Soutenir / Recommander** | RECOMMEND\|idCarte | OK_RECOMMEND\|idCarte\|nouvelleValeur |
| **Répudier une recommandation** | REPUDIATE\|idCarte | OK_REPUDIATE\|idCarte\|nouvelleValeur |
| **Lancement d'une battle** | START_BATTLE\|carteAId\|carteBId | OK_BATTLE\|idBattle\|carteAId\|carteBId\|temps |
| **Voter lors d'une battle** | VOTE_BATTLE\|idBattle\|idCarte | OK_VOTE\|idBattle\|votesA\|votesB (le client marque alors son vote comme donné et désactive les boutons de vote) |
| **Demander une légitimation** | LEGITIMATE\|idCarte | OK_LEGITIMATE\|idCarte |
| **Revendiquer une carte** | CLAIM\|idCarte | OK_CLAIM\|idCarte\|nouveauProprietaire |
| **Authentifier une carte** | AUTHENTICATE\|idCarte | OK_AUTHENTICATE\|idCarte\|sceauAuthenticite |
| **Désactiver une carte** | DEACTIVATE\|idCarte | OK_DEACTIVATE\|idCarte |
| **Réactiver une carte** | ACTIVATE\|idCarte | OK_ACTIVATE\|idCarte |
| **Arrêt du serveur** (notification) | *Aucune : message émis par le serveur, jamais par un client* | SERVER_SHUTDOWN |

Le protocole est textuel : chaque message est **une ligne terminée par `\n`**, composée d'une commande et d'arguments séparés par `|`, sans échappement. Les réponses `OK_*` et `ERROR` répondent à une requête du client.

Le serveur envoie aussi, sans requête préalable, des messages poussés. Ils tiennent à jour l'affichage lorsqu'un autre utilisateur agit et transmettent le contexte restauré :

| Message poussé | Contenu |
| :--- | :--- |
| `CARD\|id\|titre\|ville\|pays\|description\|imageUrl\|creditImage\|proprietaire\|createur\|statut\|nbRecommandations\|authentifiee` | Une carte complète, créée ou modifiée |
| `USER\|pseudo\|valeur\|connecte` | Un utilisateur : connexion, déconnexion ou changement de valeur |
| `REC\|pseudo\|idCarte\|active` | Une recommandation donnée ou répudiée |
| `BATTLE\|id\|carteAId\|carteBId\|createur\|votesA\|votesB\|temps\|etat\|gagnant\|typeFin\|idBattlePrecedente` | Une battle : nouveau vote, temps restant ou résultat (`typeFin` vide tant que la battle est en cours) |
| `VOTE\|idBattle\|idCarte` | Le vote déjà donné par l'utilisateur dans une battle. Envoyé uniquement au client concerné, dans `GET_CONTEXT`, jamais diffusé aux autres clients |
| `ACTION\|type\|pseudo\|idCarte` | Une légitimation, revendication ou authentification acceptée |
| `SERVER_SHUTDOWN` | Arrêt du serveur (voir section 5) |

**Messages poussés à la fin d'une battle.** Le client n'applique aucune règle métier et ne peut pas recalculer le transfert des recommandations (voir UC13 dans `cas-dutilisation.md`) : le serveur lui indique donc tout ce qui a changé. Lorsqu'une battle se termine par une `VICTOIRE` ou un `TIRAGE_AU_SORT`, le serveur pousse, dans cet ordre pour un même thread :

1. un `BATTLE` avec l'état terminé, le gagnant et le `typeFin` ;
2. pour chaque recommandation active de la perdante, un `REC|pseudo|idPerdante|false` (elle prend fin dans tous les cas, y compris lorsque son auteur recommandait déjà la gagnante et qu'aucune recommandation n'est donc recréée) ;
3. un `REC|pseudo|idGagnante|true` si l'utilisateur ne recommandait pas déjà la carte gagnante ;
4. un `CARD` pour chacune des deux cartes (statut de la perdante, nombre de recommandations de la gagnante) ;
5. un `USER|pseudo|valeur|connecte` pour chaque propriétaire dont la valeur change.

Pour une `EGALITE`, le serveur pousse le `BATTLE` de clôture puis le `BATTLE` de la battle relancée (`idBattlePrecedente` renseigné) ; pour une `ANNULATION`, seul le `BATTLE` de clôture est poussé, car les cartes ne changent pas. L'ordre n'est garanti qu'au sein d'un même thread : deux threads peuvent diffuser dans un ordre différent de celui des blocs (voir `architecture.md`, §2.2). Chaque message portant l'état complet de l'objet, `GET_CONTEXT` ou `LIST_CARDS` permet de resynchroniser le client.

Il n'existe volontairement aucune commande d'arrêt côté client : l'arrêt est déclenché uniquement depuis la console du serveur (voir `architecture.md`, section 5.2). La déconnexion volontaire d'un client se fait par fermeture de sa socket.

## 4. Gestion des Erreurs, Refus et Déconnexions

Le client ne fait pas autorité sur l'état de la plateforme ; il se contente de demander des actions. C'est le serveur qui valide ou refuse systématiquement les opérations, selon trois familles d'erreurs. Les codes appartiennent exclusivement au jeu défini par `regles-metier.md` (§10 et RM-31) : 400, 401, 403, 404, 408, 409, 422, 500 et 503. La liste complète des cas traités et de leurs codes y est détaillée ; cette section décrit uniquement le mécanisme de traitement.

**1. Erreurs de Protocole et de données (400, 401, 422)**
Si le client envoie un paquet mal formaté (absence du séparateur `|`, commande inconnue, nombre d'arguments incorrect : 400), une requête avant connexion ou avec des identifiants invalides (401), ou des données invalides (champ trop long ou vide, caractère interdit comme `|`, URL d'image ne respectant pas le format `http(s)` de 200 caractères maximum : 422), le serveur rejette immédiatement la requête sans solliciter les règles métier. Aucune inscription en blockchain n'a lieu, puisque l'action n'a même pas été identifiée.

**2. Erreurs Métier (403, 404, 409, 422 - règles non respectées)**
Si l'action est syntaxiquement valide mais interdite par les règles définies dans `regles-metier.md` (carte inexistante, droits insuffisants, action sur une carte inactive, recommandation déjà active, etc.), le Contrôleur bloque l'opération. L'action n'est **pas** inscrite dans la blockchain.

**3. Erreurs Réseau, Délais et Erreurs internes (408, 500, 503, fermeture de socket)**
Recouvre les incidents indépendants de la validité de la demande : déconnexion brutale d'un client, socket non authentifiée dans les 60 secondes (408), erreur interne ou base de données indisponible lors d'une action à inscrire (500), serveur ayant atteint son nombre maximum d'utilisateurs connectés (503, `ERROR|503|Serveur complet` envoyé dès l'acceptation de la connexion, avant tout `LOGIN`) ou en cours d'arrêt (503). Si un client se déconnecte, le serveur détecte la fermeture de la socket, libère immédiatement les ressources allouées et l'enregistre dans les journaux. Toutes les actions acceptées avant la déconnexion demeurent valides dans la blockchain. Selon la règle d'absence de `regles-metier.md` (RM-27), l'absence d'un utilisateur ne bloque aucune action.

**Format des réponses d'erreur**
Toutes les erreurs suivent le même format, quelle que soit leur catégorie :

    ERROR|<code>|<message>

Le client JavaFX intercepte ce message pour afficher une notification visuelle (popup) sans faire planter l'application ni bloquer l'interface.

## 5. Arrêt propre du serveur

Lorsque l'administrateur arrête le serveur (signal `SIGINT` / `SIGTERM` ou commande `stop` sur la console), le serveur prévient chaque client connecté avant de fermer les sockets :

    SERVER_SHUTDOWN

Le traitement suit les règles suivantes :

* **Côté serveur :** dès l'arrêt demandé, le serveur n'accepte plus de nouvelle connexion et refuse toute nouvelle requête avec `ERROR|503|Serveur en cours d'arrêt`. Les requêtes déjà en cours de traitement (y compris un minage) sont menées à leur terme et inscrites en blockchain avant la fermeture de la socket du client.
* **Côté client (Java) :** la couche `NetworkClient` reconnaît `SERVER_SHUTDOWN`, n'envoie plus de requête, ferme proprement sa socket et affiche une notification (« Le serveur s'arrête ») au lieu d'une erreur de connexion. L'application revient ensuite à l'écran de connexion, avec l'état local (`ClientState`) réinitialisé (voir `client.md`, section 6). Le client fermant sa socket dès la réception de `SERVER_SHUTDOWN`, la réponse d'une requête en cours peut ne pas lui parvenir : l'action reste valide dans la blockchain et `GET_CONTEXT` la restitue à la reconnexion.
* **Cohérence des données :** toutes les actions acceptées avant l'arrêt sont déjà dans la blockchain et sauvegardées en base. Au redémarrage à chaud, le contexte est restauré à partir de PostgreSQL.

```mermaid
sequenceDiagram
    participant A as Administrateur
    participant S as Serveur
    participant C as Client (JavaFX)

    A->>S: SIGINT / SIGTERM ou commande "stop"
    S->>S: Fermeture de la socket d'écoute
    S-->>C: SERVER_SHUTDOWN
    C->>C: Notification + fermeture de la socket
    S->>S: Fin des threads, PQfinish, libération mémoire
```