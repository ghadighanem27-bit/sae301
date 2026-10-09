# Protocole de communication (sockets)

Ce document décrit comment le client JavaFX et le serveur C dialoguent : le transport, le format des messages, la liste des commandes, la gestion des erreurs et l'arrêt du serveur. Les règles qui décident si une action est acceptée sont dans [`regles-metier.md`](./regles-metier.md).

## 1. Transport et connexions

Toute la communication passe par des sockets TCP. Le serveur écoute sur le port 8000 par défaut ; le client saisit lui-même l'adresse IP et le port du serveur. Le serveur accepte au plus 20 connexions simultanées (RM-08) et traite chaque client dans son propre thread : la requête d'un client, ou le minage d'un bloc pour lui, ne bloque jamais les autres.

## 2. Choix du protocole applicatif

Le cahier des charges laisse le protocole libre. Nous avons comparé plusieurs options :

| Option | Avantages | Inconvénients | Décision |
|---|---|---|---|
| Messages binaires (structures C envoyées telles quelles) | Compacts et rapides | Dépendent de l'architecture de la machine, difficiles à lire et à déboguer, pénibles à décoder en Java | Écartée |
| JSON | Format standard, champs nommés | Demande une bibliothèque en C, alors que seules OpenSSL, libpq et les bibliothèques système sont autorisées | Écartée |
| Texte à champs séparés (`COMMANDE\|arg1\|arg2`), une ligne par message | Lisible à l'œil, facile à tester avec `nc`, découpage trivial en C et en Java, même format que le champ `data` des blocs | Il faut interdire le séparateur dans les données | **Retenue** |

Avec ce format, chaque message est **une ligne terminée par `\n`**. Le retour à la ligne délimite les messages, car TCP transporte un flux d'octets sans frontière. Le caractère `|` et les caractères de contrôle sont interdits dans les champs (RM-01) : aucun échappement n'est donc nécessaire.

## 3. Dictionnaire des messages

### 3.1. Requêtes du client et réponses du serveur

| Action | Requête du client | Réponse en cas de succès |
| :--- | :--- | :--- |
| Inscription (hors blockchain, RM-09) | `REGISTER\|pseudo\|motDePasse` | `OK_REGISTER\|pseudo` |
| Connexion | `LOGIN\|pseudo\|motDePasse` | `OK_LOGIN\|pseudo\|valeur` |
| Restaurer le contexte | `GET_CONTEXT` | Suite de messages `CARD`, `REC`, `BATTLE`, `VOTE`, `ACTION`, terminée par `CONTEXT_END` |
| Lister les cartes | `LIST_CARDS` | Suite de messages `CARD` |
| Lister les utilisateurs | `LIST_USERS` | Suite de messages `USER` |
| Créer une carte | `CREATE_CARD\|titre\|ville\|pays\|description\|imageUrl\|creditImage` (les deux derniers vides s'il n'y a pas d'image) | `OK_CARD\|idCarte\|titre\|ville\|pays\|description\|imageUrl\|creditImage\|proprietaire\|createur\|statut\|nbRecommandations\|authentifiee` |
| Recommander | `RECOMMEND\|idCarte` | `OK_RECOMMEND\|idCarte\|nouvelleValeur` |
| Répudier | `REPUDIATE\|idCarte` | `OK_REPUDIATE\|idCarte\|nouvelleValeur` |
| Lancer une battle | `START_BATTLE\|carteAId\|carteBId` | `OK_BATTLE\|idBattle\|carteAId\|carteBId\|temps` |
| Voter | `VOTE_BATTLE\|idBattle\|idCarte` | `OK_VOTE\|idBattle\|votesA\|votesB` |
| Demander une légitimation | `LEGITIMATE\|idCarte` | `OK_LEGITIMATE\|idCarte` |
| Revendiquer | `CLAIM\|idCarte` | `OK_CLAIM\|idCarte\|nouveauProprietaire` |
| Authentifier | `AUTHENTICATE\|idCarte` | `OK_AUTHENTICATE\|idCarte\|sceauAuthenticite` |
| Désactiver une carte | `DEACTIVATE\|idCarte` | `OK_DEACTIVATE\|idCarte` |
| Réactiver une carte | `ACTIVATE\|idCarte` | `OK_ACTIVATE\|idCarte` |
| Toute requête refusée | - | `ERROR\|code\|message` |

Il n'existe pas de commande d'arrêt côté client : l'arrêt se décide uniquement sur la console du serveur. Un client se déconnecte en fermant sa socket.

### 3.2. Messages poussés par le serveur

Le serveur envoie aussi des messages sans requête préalable. Ils tiennent l'affichage à jour quand un autre utilisateur agit, et servent à transmettre le contexte restauré. Chaque message décrit l'objet complet, si bien qu'un client désynchronisé se remet à jour avec `GET_CONTEXT` ou `LIST_CARDS`.

| Message poussé | Contenu |
| :--- | :--- |
| `CARD\|id\|titre\|ville\|pays\|description\|imageUrl\|creditImage\|proprietaire\|createur\|statut\|nbRecommandations\|authentifiee` | Une carte créée ou modifiée |
| `USER\|pseudo\|valeur\|connecte` | Connexion, déconnexion ou changement de valeur d'un utilisateur |
| `REC\|pseudo\|idCarte\|active` | Une recommandation donnée ou répudiée |
| `BATTLE\|id\|carteAId\|carteBId\|createur\|votesA\|votesB\|temps\|etat\|gagnant\|typeFin\|idBattlePrecedente` | Une battle : nouveau vote, temps restant ou résultat (`gagnant` et `typeFin` vides tant qu'elle est en cours) |
| `VOTE\|idBattle\|idCarte` | Le vote déjà émis par l'utilisateur dans une battle. Envoyé seulement à ce client, dans la réponse à `GET_CONTEXT` |
| `ACTION\|type\|pseudo\|idCarte` | Une légitimation, revendication ou authentification acceptée |
| `SERVER_SHUTDOWN` | Arrêt du serveur (section 5) |

**Fin d'une battle.** Le client ne recalcule aucune règle : le serveur lui envoie tout ce qui a changé. Pour une victoire ou un tirage au sort, il pousse dans cet ordre :

1. le `BATTLE` terminé, avec le gagnant et le type de fin ;
2. un `REC|pseudo|idPerdante|false` pour chaque recommandation active de la perdante ;
3. un `REC|pseudo|idGagnante|true` pour chaque recommandation transférée, sauf si son auteur recommandait déjà la gagnante ;
4. un `CARD` pour chacune des deux cartes ;
5. un `USER` pour chaque propriétaire dont la valeur change.

Pour une égalité, il pousse le `BATTLE` de clôture puis celui de la nouvelle battle (avec `idBattlePrecedente`). Pour une annulation, seul le `BATTLE` de clôture est envoyé. L'ordre n'est garanti qu'au sein d'un même thread du serveur (`architecture.md` §2.2).

## 4. Traitement d'une requête

Le **module Réseau** reçoit la ligne sur la socket. Le **module Parser** la découpe et vérifie la commande et ses arguments. Le **module Contrôleur** applique les règles métier sur l'état en mémoire, puis fait inscrire l'action si elle est valide. Côté client, la couche `NetworkClient` envoie et lit les messages sur des threads séparés, si bien que l'interface JavaFX ne se fige jamais.

Le diagramme ci-dessous suit une revendication de la carte 42. Il montre l'ordre des écritures d'une action validée (RM-28, `architecture.md` §2.1) : validation, minage, transaction SQL, puis ajout en mémoire.

```mermaid
sequenceDiagram
    autonumber
    actor U as Utilisateur
    participant C as Client (Java/JavaFX)
    box Serveur C (VM Azure)
        participant R as Module Réseau
        participant P as Module Parser
        participant M as Module Contrôleur
    end
    participant B as Blockchain (RAM) / BDD

    U->>C: Clique sur "Revendiquer"
    C->>R: "CLAIM|42"
    R->>P: Ligne reçue
    P->>M: revendiquer_carte(42, pseudo)

    M->>M: Prise du verrou d'écriture (chain_mutex)
    M->>M: Vérification des règles (légitimé, carte ACTIVE, hors battle, pas déjà propriétaire)

    alt Conditions remplies
        M->>B: Minage du bloc REVENDICATION
        M->>B: Transaction SQL : bloc + état courant (COMMIT)
        M->>B: Ajout du bloc à la chaîne en RAM et application à l'état
        M->>M: Libération du verrou d'écriture
        M-->>P: Succès
        P-->>R: "OK_CLAIM|42|pseudo"
        R-->>C: Réponse
        C-->>U: Nouveau propriétaire affiché
    else Conditions non remplies (ex. utilisateur non légitimé)
        M->>M: Libération du verrou d'écriture
        M-->>P: Erreur 403
        P-->>R: "ERROR|403|Non légitimé pour cette carte"
        R-->>C: Refus
        C-->>U: Notification d'erreur non bloquante
    end
```

## 5. Erreurs et déconnexions

Le client ne fait que demander : c'est le serveur qui accepte ou refuse. Toute erreur a la même forme, `ERROR|<code>|<message>`, et le client l'affiche dans une notification sans bloquer l'interface. La liste des codes et des cas est dans `regles-metier.md` §10 ; l'ordre des contrôles est fixé par RM-29. On distingue trois familles :

- **Requête mal formée ou non autorisée à ce stade (400, 401, 422)** : syntaxe, commande inconnue, mauvais nombre d'arguments, requête avant connexion, données invalides. Le serveur refuse avant même d'examiner les règles métier.
- **Règle métier non respectée (403, 404, 409, 422)** : carte inexistante, droits insuffisants, carte inactive, recommandation déjà donnée… Rien n'est inscrit dans la blockchain.
- **Incidents (408, 500, 503, fermeture de socket)** : socket restée sans connexion pendant 60 secondes (408), erreur interne ou base indisponible (500), serveur plein dès l'ouverture de la connexion ou en cours d'arrêt (503), coupure réseau.

Quand un client se déconnecte, le serveur détecte la fermeture de la socket et libère ses ressources. Les actions acceptées avant restent valides, et l'absence d'un utilisateur ne bloque aucune action (RM-27).

## 6. Arrêt propre du serveur

L'administrateur arrête le serveur par la commande `stop` de la console, ou par `SIGINT` / `SIGTERM` :

- **Serveur :** il ferme sa socket d'écoute, si bien qu'aucune nouvelle connexion n'est acceptée. Il envoie `SERVER_SHUTDOWN` à chaque client. Les requêtes en cours, minage compris, vont à leur terme ; une nouvelle requête sur une connexion encore ouverte reçoit `ERROR|503|Serveur en cours d'arrêt`.
- **Client :** `NetworkClient` reconnaît `SERVER_SHUTDOWN`, ferme sa socket, affiche « Le serveur s'arrête » et revient à l'écran de connexion (`client.md` §6). Si une réponse se perd, l'action reste valide et `GET_CONTEXT` la restitue à la reconnexion.
- **Données :** toutes les actions acceptées sont déjà dans la blockchain et en base. Au redémarrage, le contexte est restauré depuis PostgreSQL.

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