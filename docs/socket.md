## 5. Protocole de Communication (Sockets)

### 5.1. Choix Technologiques et Gestion des Connexions

La communication entre la plateforme cliente (qu'il s'agisse d'un utilisateur humain via l'interface JavaFX ou d'un client automatique de type bot) et le serveur central s'effectue de manière exclusive par le biais de Sockets TCP sur le port 8000.

Pour initier la connexion, le client doit explicitement fournir l'adresse IP et le port du serveur. Afin de garantir la stabilité de la plateforme, le serveur accepte les connexions entrantes dans la limite d'un nombre maximum d'utilisateurs connectés que nous avons établie à 100.

Grâce à l'architecture multitâche du serveur, les demandes des différents clients sont exécutées en parallèle : la réception d'un paquet réseau ou l'exécution d'un calcul cryptographique lourd pour un client spécifique ne bloque jamais le traitement des requêtes des autres utilisateurs.

### 5.2. Architecture des Échanges (Parser et Asynchronisme)

Le traitement des messages obéit à un flux strict et bidirectionnel :

* **Côté Serveur (C) :** Le **Module Réseau** intercepte les connexions entrantes et réceptionne les données brutes sur la socket. Ces données sont ensuite passées au **Module Protocole (Parser)**, chargé de décoder les chaînes de caractères pour les transformer en commandes exploitables par le **Module Contrôleur (Logique Métier)**.

* **Côté Client (Java) :** Les échanges sont gérés par la couche `NetworkClient`. Ce composant réseau s'exécute de manière asynchrone pour garantir que l'interface graphique JavaFX ne soit jamais bloquée pendant l'attente d'une réponse du serveur. Les réponses décodées mettent ensuite à jour le Modèle (POJO) local.

Pour assurer une lecture réseau simple, légère et prévisible, la syntaxe de notre protocole applicatif repose sur des chaînes de caractères utilisant le symbole `|` comme séparateur standard entre l'instruction principale et ses différents arguments.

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
        R-->>C: Réponse "ERROR|403|Carte inactive"
    end
```

### 5.3. Dictionnaire du Protocole Applicatif (Requêtes et Réponses)

Conformément aux exigences du cahier des charges, le protocole supporte l'intégralité des actions métier de la plateforme. Les informations récupérées suite aux requêtes permettent de renseigner automatiquement les données des classes du modèle Java.

| Action Métier | Requête envoyée au Serveur (Client) | Réponse attendue du Serveur (Validation) |
| :--- | :--- | :--- |
| **Connexion / Authentification** | LOGIN\|pseudo | OK_LOGIN\|idUtilisateur\|valeur |
| **Création d'une carte** | CREATE_CARD\|titre\|pays\|description\|imageUrl | OK_CARD\|idCarte\|titre\|proprietaireId\|valeur\|imageUrl |
| **Soutenir / Recommander** | RECOMMEND\|idCarte | OK_RECOMMEND\|idCarte\|nouvelleValeur |
| **Répudier une recommandation** | REPUDIATE\|idCarte | OK_REPUDIATE\|idCarte\|nouvelleValeur |
| **Lancement d'une battle** | START_BATTLE\|carteAId\|carteBId | OK_BATTLE\|idBattle\|carteAId\|carteBId\|temps |
| **Voter lors d'une battle** | VOTE_BATTLE\|idBattle\|idCarte | OK_VOTE\|idBattle\|votesA\|votesB |
| **Demander une légitimation** | LEGITIMATE\|idCarte | OK_LEGITIMATE\|idCarte\|statut |
| **Revendiquer une carte** | CLAIM\|idCarte | OK_CLAIM\|idCarte\|nouveauProprietaireId |
| **Authentifier une carte** | AUTHENTICATE\|idCarte | OK_AUTHENTICATE\|idCarte\|sceauAuthenticite |

### 5.4. Gestion des Erreurs, Refus et Déconnexions

Le client ne fait pas autorité sur l'état de la plateforme ; il se contente de demander des actions. C'est le serveur qui valide ou refuse systématiquement les opérations, selon trois catégories d'erreurs. La liste complète des cas traités et de leurs codes est détaillée dans `regles-metier.md` (§12) ; cette section décrit uniquement le mécanisme de traitement.

**1. Erreurs de Protocole (4xx bas — syntaxe)**
Si le client envoie un paquet mal formaté (absence du séparateur `|`, commande inconnue, nombre d'arguments incorrect), le Parser du serveur rejette immédiatement la requête sans solliciter le module métier. Aucune inscription en blockchain n'a lieu, puisque l'action n'a même pas été identifiée.

**2. Erreurs Métier (4xx — règles non respectées)**
Si l'action est syntaxiquement valide mais interdite par les règles définies dans `regles-metier.md` (carte inexistante, droits insuffisants, action sur une carte inactive, recommandation déjà active, etc.), le Contrôleur bloque l'opération. L'action n'est **pas** inscrite dans la blockchain.

**3. Erreurs Réseau et Déconnexions (5xx / codes dédiés)**
Recouvre les incidents indépendants de la validité de la demande : déconnexion brutale d'un client, serveur ayant atteint son nombre maximum d'utilisateurs connectés. Si un client se déconnecte, le serveur détecte la fermeture de la socket, libère immédiatement les ressources allouées et l'enregistre dans les journaux. Toutes les actions acceptées avant la déconnexion demeurent valides dans la blockchain. Toute interaction nécessitant ensuite l'intervention de cet utilisateur absent est traitée selon la règle d'absence définie dans `regles-metier.md`.

**Format des réponses d'erreur**
Toutes les erreurs suivent le même format, quelle que soit leur catégorie :

    ERROR|<code>|<message>

Le client JavaFX intercepte ce message pour afficher une notification visuelle (popup) sans faire planter l'application ni bloquer l'interface.


Le client ne fait pas autorité sur l'état de la plateforme ; il se contente de demander des actions. C'est le serveur qui valide ou refuse systématiquement les opérations, selon trois catégories d'erreurs. La liste complète des cas traités et de leurs codes est détaillée dans `regles-metier.md` (§12) ; cette section décrit uniquement le mécanisme de traitement.

**1. Erreurs de Protocole (4xx bas - syntaxe)**
Si le client envoie un paquet mal formaté (absence du séparateur `|`, commande inconnue, nombre d'arguments incorrect, URL d'image contenant le séparateur `|` ou ne respectant pas le format `http(s)` de 200 caractères maximum), le Parser du serveur rejette immédiatement la requête sans solliciter le module métier. Aucune inscription en blockchain n'a lieu, puisque l'action n'a même pas été identifiée.

**2. Erreurs Métier (4xx - règles non respectées)**
Si l'action est syntaxiquement valide mais interdite par les règles définies dans `regles-metier.md` (carte inexistante, droits insuffisants, action sur une carte inactive, recommandation déjà active, etc.), le Contrôleur bloque l'opération. L'action n'est **pas** inscrite dans la blockchain.

**3. Erreurs Réseau et Déconnexions (5xx / codes dédiés)**
Recouvre les incidents indépendants de la validité de la demande : déconnexion brutale d'un client, serveur ayant atteint son nombre maximum d'utilisateurs connectés. Si un client se déconnecte, le serveur détecte la fermeture de la socket, libère immédiatement les ressources allouées et l'enregistre dans les journaux. Toutes les actions acceptées avant la déconnexion demeurent valides dans la blockchain. Toute interaction nécessitant ensuite l'intervention de cet utilisateur absent est traitée selon la règle d'absence définie dans `regles-metier.md`.

**Format des réponses d'erreur**
Toutes les erreurs suivent le même format, quelle que soit leur catégorie :

    ERROR|<code>|<message>

Le client JavaFX intercepte ce message pour afficher une notification visuelle (popup) sans faire planter l'application ni bloquer l'interface.