# Architecture du Système SAE-301

## 1. Diagramme de Déploiement

```mermaid
graph LR
    Client[Client JavaFX<br>PC Client] -->|TCP 8000| Serveur

    subgraph Azure["VM Azure"]
        Serveur[Serveur C]
        DB[(PostgreSQL)]
        PgAdmin[pgAdmin<br>Docker]

        Serveur -->|SQL 5432| DB
        PgAdmin --> DB
    end
```

Le système repose sur une architecture centralisée de type client-serveur, où le serveur joue le rôle d'unique intermédiaire de confiance. Cette topologie garantit la sécurité et l'intégrité de la plateforme en interdisant aux clients tout accès direct à la base de données.

L'architecture s'articule autour des composants suivants :

* **Client JavaFX (Poste Utilisateur) :** Application desktop développée en Java servant de point d'entrée pour les utilisateurs. Son interface graphique permet de formuler des requêtes (création de cartes, recommandations, lancement de battles, revendications) et d'afficher les résultats. Elle communique avec le serveur de manière exclusive via des Sockets TCP sur le port 8000.

* **Serveur Central C (VM Azure) :** Processus principal hébergé sur une Machine Virtuelle sous Linux Debian dans le cloud Azure. Développé en C, ce serveur multi-thread traite les requêtes de multiples clients en parallèle, sans que les temps de traitement ou les calculs cryptographiques ne bloquent la boucle principale (section 2.2). Il fait autorité sur la logique métier : il valide les actions, calcule la preuve de travail, conserve en RAM la blockchain privée (hashage SHA-256) et l'état courant de la plateforme qui en est déduit.

* **Base de données PostgreSQL :** Assure la persistance des données et la restauration du contexte au redémarrage. Le serveur C s'y connecte via la bibliothèque libpq sur le port standard 5432. Elle contient deux niveaux de données : la table `blockchain`, qui conserve les blocs validés et reste la référence (traçabilité de l'historique, sauvegarde du contexte), et des tables d'état courant (cartes, recommandations, battles, votes, légitimations, revendications, authentifications) dérivées de la blockchain. S'y ajoutent les tables `utilisateur` et `compte` (pseudos et mots de passe hachés), volontairement tenues hors de la blockchain (RM-09) : elles ne sont pas dérivées et ne peuvent pas être reconstruites. Les tables d'état courant sont mises à jour dans la même transaction que l'écriture du bloc et peuvent être reconstruites à partir de la blockchain.

* **pgAdmin 4 (Outil d'Administration) :** Interface web de gestion du SGBD, déployée en parallèle dans un conteneur Docker sur la même VM. Cet outil est réservé à l'équipe de développement pour administrer PostgreSQL, vérifier les tables et simuler une modification frauduleuse de données lors de la démonstration de la Phase 4.

**Choix de l'hébergement sur Azure**

>Plutôt que de déployer notre serveur sur un poste physique ou sur un serveur partagé (comme Linserv), nous avons privilégié une machine virtuelle sur le cloud Azure. Cette solution nous offre un contrôle total sur l'environnement d'exécution et facilite grandement le travail collaboratif à distance. Elle nous a notamment permis de démarrer et d'arrêter le serveur à la demande pour nos sessions de développement et de test. Cet écart avec l'hébergement proposé par le cahier des charges (linserv-info-01) est un choix assumé par le groupe et validé.

**Sélection de PostgreSQL et de son interface**

>Pour la gestion de la base de données, notre choix s'est naturellement porté sur PostgreSQL. Il s'agit non seulement de l'un des systèmes de gestion de bases de données relationnelles les plus robustes et utilisés sur le marché, mais également de l'outil que notre équipe maîtrise le mieux. Afin de gagner en efficacité, nous avons intégré une interface graphique (pgAdmin) permettant une administration visuelle, intuitive et beaucoup plus pratique de nos tables et de nos données.

## 2. Architecture logicielle du serveur C

### 2.1 Modules

```mermaid
graph TD
    Client([Client JavaFX]) <-->|Socket TCP| Reseau[Module Réseau<br>Écoute, réception & envoi]

    Reseau <-->|Données brutes / Réponses| Parser[Module Parser<br>Décodage / Encodage du protocole]

    Parser <-->|Commandes prêtes / Résultats et messages poussés| Metier[Module Contrôleur<br>Vérification des règles & Logique]
    Timer[Thread timer<br>des battles] -->|Clôture et relance des battles échues| Metier
    Console[Thread console<br>stop, verify, rebuild] -->|Commandes d'administration| Metier

    Metier -->|Lecture pour validation| Etat[(Module État<br>état courant en RAM)]
    Metier -->|1. Minage| Blockchain[(Module Blockchain<br>chaîne en RAM, SHA-256, PoW, vérification)]
    Metier -->|2. Transaction unique :<br>bloc + état dérivé| Persistance[(Module Persistance<br>Interface libpq / SQL)]
    Metier -->|3a. Ajout du bloc à la chaîne| Blockchain
    Metier -->|3b. Application du bloc à l'état| Etat

    Persistance <-->|Port 5432| DB[(PostgreSQL)]
```

Le flux de traitement de l'application s'organise selon des modules à responsabilité unique :

* **Client JavaFX & Communication :** L'interface graphique permet aux utilisateurs d'interagir avec les cartes des villes (ex. création d'une carte "Paris", recommandation de "Lyon", ou vote lors d'une battle). Elle communique avec le serveur via un Socket TCP.

* **Module Réseau (Écoute, réception & envoi) :** Premier niveau du serveur, il gère la socket d'écoute, accepte les connexions entrantes dans la limite fixée (section 2.2), reçoit les données brutes et expédie les réponses et les messages poussés.

* **Module Parser (Décodage / Encodage) :** Il traduit les flux bruts en commandes exploitables par l'application, et s'occupe du formatage inverse pour les réponses destinées au client, y compris les refus.

* **Module Contrôleur (Logique Métier) :** Véritable cœur décisionnel du système, il réceptionne les commandes des clients, ainsi que les ordres du thread timer (clôture et relance des battles échues) et du thread console (`stop`, `verify`, `rebuild`). Il valide systématiquement les opérations (règles métier, autorisations) à partir de l'état en RAM et orchestre l'inscription des actions validées. Il ne contient ni appel socket ni requête SQL.

* **Module Blockchain (RAM) :** Gère la construction des blocs, le minage, le chaînage et la vérification de cohérence (section 4.3) de la chaîne privée en mémoire vive. Ses fonctions sont pures (elles ne font ni réseau ni SQL), ce qui les rend testables isolément.

* **Module État (RAM) :** Contient l'état courant de la plateforme sous forme de structures C : utilisateurs (pseudo, hash et sel du mot de passe, indicateur de connexion), cartes, recommandations, battles, votes, légitimations, revendications, authentifications. Il est reconstruit au démarrage en rejouant la blockchain bloc par bloc, puis mis à jour à chaque bloc ajouté, avec les règles de la section 4.2. Les légitimations, revendications et authentifications y sont conservées : elles sont nécessaires à la reconstitution du contexte d'un utilisateur (UC06), à la restauration (UC18) et à l'affichage des cartes authentifiées et revendiquées (UC10). La valeur d'une carte est son nombre de recommandations actives ; la valeur d'un utilisateur n'est pas stockée : le serveur la calcule à la demande, comme la somme des valeurs des cartes qu'il possède (UC10).

* **Module Persistance :** Seul module qui connaît SQL et libpq. Il charge la chaîne et les comptes (table `compte`) au démarrage, enregistre chaque bloc avec ses effets sur les tables d'état dans une transaction unique, lit les tables dérivées pour les comparer à l'état rejoué et les reconstruit au besoin (section 5.1). Les comptes ne font pas partie de la blockchain : ils ne sont pas reconstructibles depuis la chaîne, et sans base de données ils n'existent en RAM que pour la durée du processus.

**Ordre des écritures pour une action validée**

> Le Contrôleur n'écrit jamais séparément dans la blockchain et dans la base. Pour chaque action validée, l'ordre est fixe : (1) construction et minage du bloc à la suite du dernier bloc de la chaîne en RAM ; (2) appel unique au Module Persistance, qui exécute `BEGIN`, l'insertion du bloc, les mises à jour des tables d'état décrites en section 4.2, puis `COMMIT` ; (3) ajout du bloc à la liste chaînée en RAM (Module Blockchain) et application du même bloc à l'état en RAM (Module État) ; (4) après relâchement de `chain_mutex` (section 2.2), réponse au client, puis diffusion des messages poussés.

**Échec de la base de données**

> Deux situations sont distinguées. Si la base est inaccessible ou illisible au démarrage, le serveur fonctionne en mode mémoire seule pour toute la durée du processus : l'étape (2) est omise et aucune écriture en base n'est tentée, même si la base redevient disponible. Sinon, la base contiendrait une chaîne incomplète et `chain_verify` signalerait `INDEX_DISCONTINU` au redémarrage suivant. Si la base était disponible au démarrage et qu'une transaction échoue en fonctionnement, l'action est refusée par `ERROR|500|Erreur interne`, le bloc miné est abandonné et ni la chaîne ni l'état en RAM ne sont modifiés : le prochain bloc reprendra le même `id_bloc`. Aucun bloc n'est mis « en attente ». Si la fin d'une battle arrive pendant la panne, le thread timer retente l'inscription toutes les 5 secondes (RM-26) pendant que les votes de cette battle sont refusés. La chaîne en RAM et celle de la base restent ainsi identiques.

**Pourquoi un état courant en RAM**

> Le Contrôleur valide les actions sur l'état en RAM plutôt qu'en interrogeant PostgreSQL. Ce choix rend la validation rapide et indépendante de la base, ce qui permet au serveur de fonctionner en mode mémoire seule lorsque PostgreSQL est indisponible au démarrage (UC02). Il correspond aussi directement à la restauration demandée par le sujet (UC06 et UC18) : l'état est obtenu en parcourant la blockchain. Les tables d'état de PostgreSQL en sont la copie persistée : elles rendent le contenu de la base lisible pendant la démonstration et permettent de détecter une altération des données dérivées (section 4.3).

**La séparation stricte en Modules (Réseau, Parser, Contrôleur)**

>Bien que la mise en place d'un serveur multitâche soit imposée pour traiter les requêtes en parallèle, l'organisation interne du code source C a été laissée à notre discrétion. Nous avons opté pour une architecture modulaire reposant sur une séparation stricte des responsabilités : le module Réseau (gestion des sockets), le module Parser (décodage des requêtes), le module Contrôleur (règles métier), et les modules Blockchain, État et Persistance. Les sockets, le SQL et les règles métier sont ainsi chacun regroupés en un seul endroit. Ce découpage rend le code plus lisible et testable, en évitant l'écueil des fonctions monolithiques pour respecter la contrainte de qualité limitant chaque fonction à un maximum de 200 lignes.

**L'utilisation de libpq**

> Pour assurer la sauvegarde et la restauration du contexte vers PostgreSQL, nous avons retenu la bibliothèque libpq, API officielle pour le langage C et l'une des bibliothèques autorisées par le sujet. Les appels sont synchrones (`PQexec`, `PQexecParams`). Le serveur utilise une seule connexion, accessible uniquement sous le verrou `chain_mutex` (section 2.2) : une connexion libpq ne doit pas être utilisée par deux threads à la fois, et toutes les écritures sont de toute façon sérialisées par ce verrou. Une attente de la base ne retarde donc que les autres écritures, jamais la boucle d'acceptation, les consultations ni les réponses aux autres clients. Le mode asynchrone de libpq (`PQsendQuery`) n'apporterait rien dans ce modèle et compliquerait le code.

### 2.2 Modèle de concurrence

Le serveur est **multi-thread** (threads POSIX, `pthread`), et non multi-process. La blockchain et l'état courant sont partagés par tous les clients : avec des threads, ils résident dans la mémoire commune du processus et sont protégés par des verrous, alors que des processus séparés (`fork`) imposeraient une mémoire partagée ou des échanges inter-processus pour chaque action.

**Threads du serveur**

| Thread | Nombre | Rôle |
|---|---|---|
| Principal | 1 | Boucle `accept()` avec `poll()` (délai d'une seconde pour tester le drapeau d'arrêt), contrôle du nombre de clients, création d'un thread par client accepté. |
| Console | 1 | Lit l'entrée standard du serveur : commandes `stop` (section 5.2), `verify` (section 4.3) et `rebuild` (section 5.1). `verify` et `rebuild` prennent `chain_mutex` pendant la relecture de la base, car la connexion libpq n'est utilisable que sous ce verrou : les écritures des clients attendent la fin de la commande. `rebuild` reconstruit les tables dérivées à partir de la blockchain vérifiée. |
| Timer des battles | 1 | Se réveille chaque seconde et traite les battles dont la fin prévue (60 secondes après le lancement) est dépassée (UC13) : sans aucun vote, la battle est annulée (`ANNULATION`) ; la carte qui a le plus de votes gagne (`VICTOIRE`) ; en cas d'égalité avec au moins un vote, la battle est close (`EGALITE`) puis une nouvelle battle, d'identifiant différent, est ouverte par `RELANCER_BATTLE` pour 60 secondes ; lorsque le nombre d'égalités déjà inscrites dans la chaîne des battles atteint la limite inscrite dans le bloc `LANCER_BATTLE` (`limite_egalites`, 5 par défaut), un tirage au sort désigne la gagnante (`TIRAGE_AU_SORT`). Chaque fin de battle produit un bloc `RESULTAT_BATTLE` (RM-16). |
| Client | 1 par client connecté | Lit les requêtes de son client, les fait traiter, envoie les réponses. |

**Nombre maximal de clients**

> La limite est fixée à `MAX_CLIENTS = 20` utilisateurs connectés simultanément (UC05). Le compteur des clients connectés est protégé par `clients_mutex`. Lorsque la limite est atteinte, le thread principal accepte la connexion, envoie `ERROR|503|Serveur complet` puis la ferme aussitôt : le client reçoit un refus explicite au lieu d'une attente indéfinie. La place est libérée à la déconnexion d'un client.

**Verrous**

| Verrou | Type | Données protégées |
|---|---|---|
| `chain_mutex` | `pthread_mutex_t` | Tout le traitement d'une écriture : validation, minage, transaction SQL, ajout du bloc. Un seul bloc est produit à la fois, ce qui garantit que chaque `prev_hash` désigne bien le dernier bloc. La connexion libpq n'est utilisée que sous ce verrou. |
| `state_lock` | `pthread_rwlock_t` | L'état en RAM. Lecture partagée pour les consultations (`GET_CONTEXT`, `LIST_CARDS`, `LIST_USERS`) ; écriture exclusive pendant la seule application d'un bloc à l'état, qui dure quelques microsecondes. |
| `clients_mutex` | `pthread_mutex_t` | La table des clients connectés (socket, pseudo, thread), leur nombre et l'indicateur `connecte` des utilisateurs. |
| `send_mutex` | `pthread_mutex_t`, un par client | Les écritures sur la socket d'un client, pour que sa réponse et les messages poussés par d'autres threads ne s'entremêlent pas. |

Les verrous sont toujours pris dans cet ordre : `chain_mutex`, puis `state_lock`, puis `clients_mutex`, puis `send_mutex`. Aucun thread ne les prend dans l'ordre inverse, ce qui exclut l'interblocage. La validation lit l'état sans prendre `state_lock`, car seul un thread détenant `chain_mutex` peut le modifier.

**Minage et équité entre clients**

> Le minage est effectué sous `chain_mutex`, car le bloc à miner dépend du hash du dernier bloc. Avec une difficulté de 4, il faut en moyenne 16⁴ = 65 536 essais, soit quelques dizaines de millisecondes en C avec OpenSSL. Pendant ce temps, seules les autres écritures attendent ; l'acceptation des connexions, les consultations et la lecture des requêtes des autres clients continuent. Le calcul cryptographique d'un client ne bloque donc pas le serveur pour les autres (UC19).

**Messages poussés**

> Après une écriture réussie, le thread qui l'a réalisée relâche `chain_mutex`, puis diffuse les messages d'état (`CARD`, `REC`, `BATTLE`, `USER`, `ACTION`, voir `client.md` §3.1) : il copie la liste des sockets sous `clients_mutex`, puis écrit sur chaque socket sous son `send_mutex`. Le thread timer diffuse de la même façon le résultat d'une battle et le temps restant.

**Déconnexion d'un client (UC17)**

> Le thread du client détecte la déconnexion, volontaire ou due à une coupure réseau (lecture qui renvoie 0 ou une erreur). Il libère alors la socket et les ressources associées : l'entrée de la table des clients est retirée sous `clients_mutex`, ce qui libère une place (UC05), l'utilisateur est marqué comme déconnecté (`connecte = 0`) et un message poussé `USER` en informe les autres clients. Toutes les actions acceptées avant la déconnexion sont déjà inscrites dans la blockchain et sauvegardées en base si elle est disponible. **Règle d'absence :** aucune action n'exige la réponse d'un autre utilisateur (acceptations automatiques, RM-27), l'absence d'un utilisateur ne bloque donc aucune action ; ses cartes restent actives, les votes déjà émis par cet utilisateur restent valables et une battle en cours continue normalement, le timer ne dépendant d'aucun client.

## 3. Modèle de la base de données

```mermaid
erDiagram
    BLOCKCHAIN {
        int id_bloc PK
        bigint horodatage
        text data
        char prev_hash "CHAR(64) NOT NULL, genesis = 64 zeros"
        bigint nonce
        char hash "CHAR(64) UNIQUE"
    }

    UTILISATEUR {
        string pseudo PK
    }

    COMPTE {
        string pseudo PK, FK
        string hash_mdp
        string sel
    }

    CARTE {
        int id_carte PK
        string createur FK
        string proprietaire FK
        string titre
        statut_carte statut
        string image_url
        string credit_image
        string ville
        string pays
        string description
        int nb_recommandations
        int bloc_creation FK
    }

    BATTLE {
        int id_battle PK
        string createur_battle FK
        int carte_a FK
        int carte_b FK
        statut_battle statut
        type_fin type_fin
        int gagnant FK
        int id_battle_precedente FK
        int limite_egalites
        bigint fin_prevue
        int bloc_debut FK
        int bloc_resultat FK
    }

    LEGITIMATION {
        string pseudo PK, FK
        int id_carte PK, FK
        int bloc FK
    }

    REVENDICATION {
        int bloc PK, FK
        string pseudo FK
        int id_carte FK
    }

    AUTHENTIFICATION {
        int id_carte PK, FK
        string pseudo FK
        int bloc FK
        int bloc_fin FK
    }

    RECOMMANDATION {
        int bloc_creation PK, FK
        string pseudo PK, FK
        int id_carte PK, FK
        int bloc_fin FK
    }

    VOTE {
        int id_battle PK, FK
        string pseudo PK, FK
        int id_carte FK
        int bloc FK
    }

    %% Relations UTILISATEUR
    UTILISATEUR ||--o| COMPTE : "s'identifie avec"

    %% Relations CARTE
    UTILISATEUR ||--o{ CARTE : "cree (createur)"
    UTILISATEUR ||--o{ CARTE : "possede (proprietaire)"
    BLOCKCHAIN ||--o{ CARTE : "enregistree dans (bloc_creation)"

    %% Relations BATTLE
    UTILISATEUR ||--o{ BATTLE : "organise (createur_battle)"
    CARTE ||--o{ BATTLE : "participe en tant que (carte_a)"
    CARTE ||--o{ BATTLE : "participe en tant que (carte_b)"
    CARTE |o--o{ BATTLE : "remporte (gagnant)"
    BATTLE |o--o| BATTLE : "relance (id_battle_precedente)"
    BLOCKCHAIN ||--o{ BATTLE : "debute au (bloc_debut)"
    BLOCKCHAIN |o--o{ BATTLE : "se termine au (bloc_resultat)"

    %% Relations LEGITIMATION
    UTILISATEUR ||--o{ LEGITIMATION : "effectue"
    CARTE ||--o{ LEGITIMATION : "concerne"
    BLOCKCHAIN ||--o{ LEGITIMATION : "validee au (bloc)"

    %% Relations REVENDICATION
    UTILISATEUR ||--o{ REVENDICATION : "effectue"
    CARTE ||--o{ REVENDICATION : "concerne"
    BLOCKCHAIN ||--o| REVENDICATION : "validee au (bloc)"

    %% Relations AUTHENTIFICATION
    UTILISATEUR ||--o{ AUTHENTIFICATION : "effectue"
    CARTE ||--o| AUTHENTIFICATION : "concerne"
    BLOCKCHAIN ||--o{ AUTHENTIFICATION : "validee au (bloc)"
    BLOCKCHAIN |o--o{ AUTHENTIFICATION : "prend fin au (bloc_fin)"

    %% Relations RECOMMANDATION
    UTILISATEUR ||--o{ RECOMMANDATION : "recommande"
    CARTE ||--o{ RECOMMANDATION : "est recommandee"
    BLOCKCHAIN ||--o{ RECOMMANDATION : "debute au (bloc_creation)"
    BLOCKCHAIN |o--o{ RECOMMANDATION : "prend fin au (bloc_fin)"

    %% Relations VOTE
    BATTLE ||--o{ VOTE : "recoit"
    UTILISATEUR ||--o{ VOTE : "soumet"
    CARTE ||--o{ VOTE : "en faveur de (id_carte)"
    BLOCKCHAIN ||--o{ VOTE : "enregistre au (bloc)"
```

### Schéma relationnel

**BLOCKCHAIN** (<u>id_bloc</u>, horodatage, data, prev_hash, nonce, hash)
- `id_bloc` : `INT`
- `horodatage` et `nonce` : `BIGINT`
- `data` : `TEXT`, contenu au format pipe décrit en section 4.2
- `prev_hash` et `hash` : `CHAR(64)`, `prev_hash` du bloc genesis = 64 zéros
- `UNIQUE(hash)`

**UTILISATEUR** (<u>pseudo</u>)
- `pseudo` : `VARCHAR(32)`

**COMPTE** (<u>#pseudo</u>, hash_mdp, sel)
- `#pseudo` référence `UTILISATEUR.pseudo`
- `hash_mdp` : hash du mot de passe salé (le sel est concaténé au mot de passe avant le hachage)
- `sel` : valeur aléatoire de 16 octets générée par le serveur à l'inscription

**CARTE** (<u>id_carte</u>, #createur, #proprietaire, titre, statut, image_url, credit_image, ville, pays, description, nb_recommandations, #bloc_creation)
- `#createur` référence `UTILISATEUR.pseudo`
- `#proprietaire` référence `UTILISATEUR.pseudo` (égal à `createur` à la création)
- `#bloc_creation` référence `BLOCKCHAIN.id_bloc`, `UNIQUE`
- `statut` ∈ statut_carte
- `id_carte` : `INT`
- `titre`, `ville`, `pays` : `VARCHAR(60)` ; `description` : `VARCHAR(400)` ; `image_url` : `VARCHAR(200)` (nullable) ; `credit_image` : `VARCHAR(100)` (obligatoire si `image_url` est renseignée, `NULL` sinon)
- `nb_recommandations`
- `titre`, `image_url`, `credit_image`, `ville`, `pays` et `description` sont immuables après création ; `proprietaire`, `statut` et `nb_recommandations` évoluent avec les actions

**BATTLE** (<u>id_battle</u>, #createur_battle, #carte_a, #carte_b, statut, type_fin, #gagnant, #id_battle_precedente, limite_egalites, fin_prevue, #bloc_debut, #bloc_resultat)
- `#createur_battle` référence `UTILISATEUR.pseudo`
- `#carte_a` référence `CARTE.id_carte`
- `#carte_b` référence `CARTE.id_carte`
- `#gagnant` référence `CARTE.id_carte` (nullable : renseigné seulement pour `VICTOIRE` et `TIRAGE_AU_SORT`)
- `#id_battle_precedente` référence `BATTLE.id_battle` (nullable : renseigné pour une battle ouverte par `RELANCER_BATTLE`)
- `limite_egalites` : `INT`, copiée de la battle d'origine
- `type_fin` ∈ type_fin (nullable tant que la battle est en cours)
- `#bloc_debut` référence `BLOCKCHAIN.id_bloc`, `UNIQUE`
- `#bloc_resultat` référence `BLOCKCHAIN.id_bloc` (nullable), `UNIQUE`
- `statut` ∈ statut_battle
- `fin_prevue` : `BIGINT`

**LEGITIMATION** (<u>#pseudo, #id_carte</u>, #bloc)
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#id_carte` référence `CARTE.id_carte`
- `#bloc` référence `BLOCKCHAIN.id_bloc`, `UNIQUE`

**REVENDICATION** (<u>#bloc</u>, #pseudo, #id_carte)
- `#bloc` référence `BLOCKCHAIN.id_bloc`
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#id_carte` référence `CARTE.id_carte`

**AUTHENTIFICATION** (<u>#id_carte</u>, #pseudo, #bloc, #bloc_fin)
- `#id_carte` référence `CARTE.id_carte`
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#bloc` référence `BLOCKCHAIN.id_bloc`, `UNIQUE`
- `#bloc_fin` référence `BLOCKCHAIN.id_bloc` (nullable : `NULL` = authentification valide ; renseigné quand la carte perd une battle)

**RECOMMANDATION** (<u>#bloc_creation, #pseudo, #id_carte</u>, #bloc_fin)
- `#bloc_creation` référence `BLOCKCHAIN.id_bloc`
- `#bloc_fin` référence `BLOCKCHAIN.id_bloc` (nullable : `NULL` = recommandation active)
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#id_carte` référence `CARTE.id_carte`

**VOTE** (<u>#id_battle, #pseudo</u>, #id_carte, #bloc)
- `#id_battle` référence `BATTLE.id_battle`
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#id_carte` référence `CARTE.id_carte`
- `#bloc` référence `BLOCKCHAIN.id_bloc`, `UNIQUE`

### Énumérations

**statut_carte** : état d'une carte
- `ACTIVE` : carte visible, recommandable, engageable en battle, légitimable et revendicable (valeur à la création)
- `INACTIVE` : carte mise de côté à la demande de son propriétaire légitimé ; elle ne peut plus être recommandée, engagée en battle, légitimée, revendiquée ni authentifiée, mais conserve ses recommandations actives et son authentification
- `ARCHIVEE` : carte ayant perdu une battle ; statut définitif, la carte ne peut jamais redevenir `ACTIVE` ; elle perd ses recommandations actives et son authentification, et ne peut plus être recommandée, répudiée, engagée en battle, légitimée, revendiquée ni authentifiée ; son historique reste dans la blockchain

**statut_battle** : état d'une battle
- `EN_COURS` : vote ouvert pendant 60 secondes (valeur au lancement)
- `TERMINEE` : la battle est close par un bloc `RESULTAT_BATTLE` (`bloc_resultat` renseigné) ; `type_fin` précise l'issue

**type_fin** : issue d'une battle (RM-16)
- `VICTOIRE` : une carte a strictement plus de votes ; `gagnant` renseigné
- `TIRAGE_AU_SORT` : égalité alors que la limite d'égalités est atteinte ; `gagnant` renseigné, désigné par le serveur et inscrit dans le bloc
- `EGALITE` : égalité non nulle sous la limite ; la battle est close sans gagnant et une nouvelle ligne `BATTLE` est créée par `RELANCER_BATTLE`
- `ANNULATION` : aucun vote ; les deux cartes restent `ACTIVE`

## 4. Structure de la blockchain : format des blocs et du champ `data`

### 4.1 Enveloppe d'un bloc et chaîne hachée

```
BLOCK = {
  id_bloc     // position dans la chaîne (0 = genesis), attribuée par le serveur avant le minage
  horodatage  // création du bloc
  data        // action au format pipe, voir 4.2
  prev_hash   // hash du bloc précédent, "0"*64 pour le genesis
  nonce
  hash        // SHA-256 de la chaîne hachée décrite ci-dessous
}
```

**Chaîne hachée.** Le hash d'un bloc est le SHA-256 de la chaîne suivante, encodée en UTF-8, sans terminateur ni retour à la ligne :

```
id_bloc|horodatage|data|prev_hash|nonce
```

| Champ | Écriture dans la chaîne hachée |
|---|---|
| `id_bloc` | entier en décimal, sans zéro de tête |
| `horodatage` | entier en décimal (secondes UTC), sans zéro de tête |
| `data` | contenu exact du champ, tel qu'inscrit en base (section 4.2) |
| `prev_hash` | 64 caractères hexadécimaux en minuscules |
| `nonce` | entier en décimal, sans zéro de tête |

Le `hash` produit est lui aussi écrit en 64 caractères hexadécimaux en minuscules. Le pointeur de chaînage de la liste en C ne fait pas partie de la chaîne hachée.

Le découpage reste non ambigu même si `data` contient lui-même des `|` : `id_bloc` et `horodatage` sont des entiers placés avant `data`, `prev_hash` a une longueur fixe de 64 caractères et `nonce` est un entier placé après.

### 4.2 Format du champ `data`

Chaque bloc encode une action unique sous la forme d'une ligne de champs séparés par `|` :

```
FONCTION|auteur|champ1|champ2|...
```

**Règles de sérialisation**

* Le premier champ est le nom de la fonction, le deuxième le pseudo de l'auteur. L'auteur est le pseudo réservé **`SERVEUR`** (RM-07) pour les blocs produits par le serveur lui-même (genesis, résultat et relance de battle émis par le timer). Les actions d'un client n'ont jamais cet auteur.
* Les champs suivants sont, dans l'ordre fixé par la colonne « format de `data` » du tableau ci-dessous, les paramètres propres à la fonction. Leur nombre est fixe pour chaque fonction : un paramètre absent est écrit comme un champ vide, jamais omis.
* Les entiers sont écrits en décimal, sans zéro de tête ni espace.
* Aucun champ ne peut contenir le séparateur `|` ni de caractère de contrôle (retour à la ligne compris). Ces caractères sont refusés à la saisie, si bien qu'**aucun échappement n'est nécessaire**.
* La ligne complète ne dépasse pas **1023 octets UTF-8** (1024 octets terminateur compris en C). Le serveur sérialise l'action avant validation et refuse la demande si cette taille est dépassée ; aucune troncature n'est effectuée.
* La même action donne toujours exactement la même chaîne, ce qui rend le hash reproductible lors de la vérification et du rejeu.

**Forme normalisée d'un pays ou d'une ville.** Pour comparer deux pays (fonction n°4) ou deux villes (fonction n°8), le serveur supprime les espaces de début et de fin, réduit les espaces multiples à un seul et ramène les lettres ASCII en minuscules. Les accents restent significatifs.

| # | fonction | auteur | format de `data` | effet sur la BDD (et sur l'état en RAM) |
|---|---|---|---|---|
| 0 | `GENESIS` | `SERVEUR` | `GENESIS\|SERVEUR\|difficulte` (nombre de zéros hexadécimaux exigés, 4 par défaut) | rien. La difficulté inscrite dans le genesis est celle que le minage et `chain_verify` utilisent pour toute la chaîne (RM-24) |
| 1 | `CREATE_CARTE` | créateur | `CREATE_CARTE\|auteur\|id_carte\|titre\|ville\|pays\|description\|image_url\|credit_image` (`image_url` et `credit_image` vides s'il n'y a pas d'image) | `INSERT CARTE(id_carte, createur=auteur, proprietaire=auteur, statut='ACTIVE', nb_recommandations=0, bloc_creation=id_bloc, ...)` |
| 2 | `RECOMMANDER` | recommandeur | `RECOMMANDER\|auteur\|id_carte` | Carte `ACTIVE` et sans recommandation active de l'auteur (sinon refus). `INSERT RECOMMANDATION(bloc_creation=id_bloc, pseudo=auteur, id_carte, bloc_fin=NULL)`, puis `nb_recommandations += 1` |
| 3 | `REPUDIER` | recommandeur | `REPUDIER\|auteur\|id_carte` | `UPDATE RECOMMANDATION SET bloc_fin=id_bloc WHERE pseudo=auteur AND id_carte=... AND bloc_fin IS NULL`, puis `nb_recommandations -= 1` |
| 4 | `LANCER_BATTLE` | initiateur | `LANCER_BATTLE\|auteur\|id_battle\|carte_a\|carte_b\|fin_prevue\|limite_egalites` | Conditions (sinon refus) : deux cartes `ACTIVE` et distinctes ; aucune des deux déjà dans une battle `EN_COURS` ; **même pays** pour les deux cartes (forme normalisée) ; **l'auteur est propriétaire courant d'une des deux cartes** ; **les deux cartes ont des propriétaires différents**. `INSERT BATTLE(id_battle, createur_battle=auteur, carte_a, carte_b, statut='EN_COURS', type_fin=NULL, gagnant=NULL, id_battle_precedente=NULL, limite_egalites, fin_prevue, bloc_debut=id_bloc, bloc_resultat=NULL)`. `limite_egalites` (5 par défaut) est lue dans ce bloc par le timer et lors de la restauration : un changement du paramètre n'affecte que les battles suivantes |
| 5 | `VOTER_BATTLE` | votant | `VOTER_BATTLE\|auteur\|id_battle\|id_carte` | Battle `EN_COURS`, timer non écoulé, `id_carte` égal à `carte_a` ou `carte_b`, aucun vote précédent de l'auteur (sinon refus). `INSERT VOTE(id_battle, pseudo=auteur, id_carte, bloc=id_bloc)` |
| 6 | `RESULTAT_BATTLE` | `SERVEUR` (timer) | `RESULTAT_BATTLE\|SERVEUR\|id_battle\|type_fin\|id_gagnante\|id_perdante` (`type_fin` ∈ `VICTOIRE`, `TIRAGE_AU_SORT`, `EGALITE`, `ANNULATION` ; `id_gagnante` et `id_perdante` vides pour `EGALITE` et `ANNULATION`) | **Égalité ou annulation** : `UPDATE BATTLE SET statut='TERMINEE', type_fin=..., bloc_resultat=id_bloc` ; les cartes restent `ACTIVE`. **Victoire ou tirage au sort** : (a) `UPDATE BATTLE SET statut='TERMINEE', type_fin=..., gagnant=id_gagnante, bloc_resultat=id_bloc` ; (b) pour chaque recommandation active de la perdante dont l'auteur n'a **pas** déjà une recommandation active sur la gagnante : `INSERT RECOMMANDATION(bloc_creation=id_bloc, pseudo, id_carte=gagnante, bloc_fin=NULL)` ; (c) `UPDATE RECOMMANDATION SET bloc_fin=id_bloc WHERE id_carte=perdante AND bloc_fin IS NULL` ; (d) carte perdante : `UPDATE CARTE SET statut='ARCHIVEE', nb_recommandations=0` ; (e) `UPDATE AUTHENTIFICATION SET bloc_fin=id_bloc WHERE id_carte=perdante AND bloc_fin IS NULL` ; (f) carte gagnante : `nb_recommandations` recalculé comme le nombre de ses recommandations actives. Les décomptes de votes se déduisent des lignes `VOTE`. Les recommandations transférées ne sont pas listées dans le bloc : elles se déduisent de l'état issu des blocs précédents, à l'identique lors du rejeu |
| 7 | `RELANCER_BATTLE` | `SERVEUR` (timer) | `RELANCER_BATTLE\|SERVEUR\|id_battle\|id_battle_precedente\|fin_prevue` | Suit un `RESULTAT_BATTLE` de type `EGALITE`. `INSERT BATTLE(id_battle, createur_battle, carte_a, carte_b, limite_egalites copiés depuis la précédente, statut='EN_COURS', type_fin=NULL, id_battle_precedente, fin_prevue, bloc_debut=id_bloc)`. Les votes repartent de zéro (nouvelle battle, nouvel identifiant). Le nombre d'égalités se calcule en remontant les `id_battle_precedente` et en comptant les `RESULTAT_BATTLE` de type `EGALITE` ; `limite_egalites` vient de la battle d'origine |
| 8 | `LEGITIMATION` | demandeur | `LEGITIMATION\|auteur\|id_carte` | Carte `ACTIVE`, légitimation inexistante et auteur **non légitimé pour une autre ville** (sinon refus) : un utilisateur n'est légitimé que pour un seul couple (`ville`, `pays`) en forme normalisée, mais peut l'être sur plusieurs cartes doublons de cette ville ; les légitimations sur des cartes `ARCHIVEE` ne comptent pas. `INSERT LEGITIMATION(pseudo=auteur, id_carte, bloc=id_bloc)` (acceptation automatique) |
| 9 | `REVENDICATION` | revendiquant | `REVENDICATION\|auteur\|id_carte` | Auteur légitimé pour la carte, carte `ACTIVE` et **absente de toute battle `EN_COURS`**, auteur différent du propriétaire courant (sinon refus). `INSERT REVENDICATION(bloc=id_bloc, pseudo=auteur, id_carte)`, puis `UPDATE CARTE SET proprietaire=auteur` |
| 10 | `AUTHENTIFICATION` | légitimé | `AUTHENTIFICATION\|auteur\|id_carte` | Carte `ACTIVE`, auteur légitimé, carte pas déjà authentifiée (sinon refus). `INSERT AUTHENTIFICATION(id_carte, pseudo=auteur, bloc=id_bloc, bloc_fin=NULL)`. Une carte est authentifiée quand sa ligne existe avec `bloc_fin IS NULL` |
| 11 | `DESACTIVER_CARTE` | propriétaire légitimé | `DESACTIVER_CARTE\|auteur\|id_carte` | Conditions (sinon refus) : l'auteur est **propriétaire courant** de la carte **et légitimé** sur elle (ligne `LEGITIMATION` existante pour le couple auteur, carte) ; carte `ACTIVE` et absente de toute battle `EN_COURS`. `UPDATE CARTE SET statut='INACTIVE'`. Les recommandations actives, `nb_recommandations` et l'authentification ne changent pas |
| 12 | `REACTIVER_CARTE` | propriétaire | `REACTIVER_CARTE\|auteur\|id_carte` | Conditions (sinon refus) : l'auteur est **propriétaire courant** de la carte ; carte `INACTIVE` (déjà `ACTIVE` : refus ; `ARCHIVEE` : refus, statut définitif). `UPDATE CARTE SET statut='ACTIVE'` |

### 4.3 Vérification de la cohérence

La vérification est une action minimale du sujet. Elle est assurée par la fonction `chain_verify(chaine)` du Module Blockchain, qui parcourt une chaîne et renvoie un statut, l'`id_bloc` du premier bloc invalide et la nature de l'anomalie. Cette fonction ne fait ni réseau ni SQL, ce qui la rend directement testable. La difficulté n'est pas un paramètre extérieur : elle est lue dans le bloc genesis de la chaîne vérifiée (4 par défaut).

Chaque bloc, genesis compris, subit les contrôles suivants, dans cet ordre :

| Contrôle | Règle vérifiée | Code d'anomalie | Anomalie détectée |
|---|---|---|---|
| Genesis | bloc 0 avec `prev_hash` égal à 64 zéros et une difficulté lisible dans `data` | `GENESIS_INVALIDE` | chaîne tronquée ou remplacée |
| Continuité | `id_bloc` du bloc n égal à n | `INDEX_DISCONTINU` | bloc supprimé ou inséré |
| Hash | hash recalculé sur la chaîne hachée (`id_bloc\|horodatage\|data\|prev_hash\|nonce`, section 4.1) égal au `hash` stocké | `HASH_INVALIDE` | **donnée modifiée frauduleusement** (`data`, `horodatage`, `nonce`...) |
| Chaînage | `prev_hash` égal au `hash` du bloc précédent (blocs 1 et suivants) | `CHAINAGE_ROMPU` | bloc remplacé avec un hash recalculé |
| Preuve de travail | `hash` commençant par autant de zéros hexadécimaux que la difficulté du genesis (4 par défaut) | `POW_INSUFFISANTE` | bloc forgé sans minage |

Le genesis est miné comme les autres blocs : son hash et sa preuve de travail sont donc contrôlés comme ceux des autres blocs.

## 5. Cycle de vie du serveur : démarrage, restauration et arrêt

### 5.1 Démarrage et restauration du contexte

```mermaid
flowchart TD
    A[Lecture de la configuration<br>IP, port, connexion PostgreSQL] --> B{Base accessible<br>et lisible ?}
    B -->|Non| G[Mode mémoire seule<br>nouvelle chaîne : genesis en RAM]
    B -->|Oui| C{Table blockchain<br>vide ?}
    C -->|Oui| D[Minage du genesis<br>et enregistrement en base]
    C -->|Non| E[Chargement des blocs<br>ORDER BY id_bloc]
    E --> F{chain_verify}
    F -->|Invalide| X[Message : bloc et anomalie<br>arrêt, code de sortie 2]
    F -->|Valide| H[Rejeu des blocs<br>sur l'état en RAM]
    D --> H
    H --> M[Chargement des comptes<br>table compte]
    M --> I{Tables dérivées<br>conformes à l'état rejoué ?}
    I -->|Non| J[Journalisation de l'écart<br>puis reconstruction des tables]
    I -->|Oui| K[Lancement des threads<br>console et timer]
    J --> K
    G --> K
    K --> L[Ouverture de la socket d'écoute<br>boucle accept]
```
### 5.2 Arrêt propre

L'arrêt est déclenché uniquement depuis le serveur : commande `stop` sur la console ou signal `SIGINT` / `SIGTERM`. Aucun client ne peut l'initier (voir `socket.md`, section 5). Le gestionnaire de signal ne fait que positionner un drapeau d'arrêt ; tout le travail est exécuté par les threads eux-mêmes.

```mermaid
flowchart TD
    A[stop / SIGINT / SIGTERM] --> B[Drapeau d'arrêt positionné]
    B --> C[Thread principal : sortie de la boucle accept<br>fermeture de la socket d'écoute]
    C --> D[Envoi de SERVER_SHUTDOWN<br>à chaque client connecté]
    D --> E[Nouvelles requêtes refusées<br>ERROR 503 Serveur en cours d'arrêt]
    E --> F[Les threads clients terminent la requête en cours<br>minage compris, puis ferment leur socket]
    F --> G[Arrêt des threads timer et console<br>battles ouvertes non résolues]
    G --> H[Attente de la fin de l'écriture en cours<br>prise puis libération de chain_mutex]
    H --> I[PQfinish, libération de la mémoire<br>destruction des verrous]
    I --> J[Sortie avec le code 0]
```

Déroulement :

1. **Arrêt des connexions entrantes.** Le thread principal teste le drapeau toutes les secondes (délai du `poll()`, section 2.2), sort de la boucle `accept()` et ferme la socket d'écoute : le port est libéré. Une nouvelle tentative de connexion est alors refusée par le système (connexion refusée) : le serveur ne peut plus répondre par `ERROR|503`, ce code ne concerne que les requêtes d'un client déjà connecté.
2. **Notification des clients.** Le serveur envoie `SERVER_SHUTDOWN` à chaque client connecté, sous le `send_mutex` de sa socket. Toute requête reçue ensuite reçoit `ERROR|503|Serveur en cours d'arrêt`.
3. **Requêtes en cours.** Une requête dont le traitement a commencé, y compris un minage, va à son terme : le bloc est miné, enregistré en base puis ajouté à la chaîne, et la réponse est envoyée avant la fermeture de la socket du client.
4. **Threads annexes.** Les threads timer et console s'arrêtent. Les battles encore ouvertes ne sont pas résolues de force : elles reprendront au redémarrage à partir de la blockchain (RM-18).
5. **Attente de l'écriture en cours.** Le thread principal prend puis relâche `chain_mutex` : cette prise ne réussit qu'une fois la dernière écriture terminée, donc aucun bloc n'est laissé à moitié inscrit (RM-28).
6. **Libération des ressources.** Fermeture de la connexion PostgreSQL (`PQfinish`), libération de la mémoire (chaîne, état, table des clients), destruction des verrous, puis sortie avec le code 0.

**Garantie.** Toute action acceptée avant l'arrêt est déjà inscrite dans la blockchain et, si la base était disponible, sauvegardée en base. Au redémarrage, la chaîne est vérifiée, l'état est rejoué et le contexte est restauré (section 5.1).

## 6. Arborescence cible

Arborescence prévue du dépôt à la fin de la phase 2. Elle suit la séparation des modules décrite en section 2.1 et sera ajustée avec l'implémentation.

```
SAE301/
├── README.md
├── docs/                          documentation de conception (ce dossier)
├── serveur/                       serveur C
│   ├── Makefile
│   ├── src/
│   │   ├── main.c                 démarrage, restauration, arrêt (section 5)
│   │   ├── reseau/                module Réseau : socket d'écoute, threads clients
│   │   ├── parser/                module Parser : décodage et encodage du protocole
│   │   ├── controleur/            module Contrôleur : règles métier RM-xx
│   │   ├── blockchain/            module Blockchain : blocs, SHA-256, minage, chain_verify
│   │   ├── etat/                  module État : état courant en RAM, application d'un bloc
│   │   ├── persistance/           module Persistance : libpq, schéma SQL, transactions
│   │   ├── timer/                 thread timer des battles
│   │   └── console/               thread console : stop, verify, rebuild
│   ├── sql/
│   │   └── schema.sql             tables, énumérations, contraintes (section 3)
│   └── tests/                     tests C (assert), un fichier par module
└── client/                        client Java / JavaFX
    ├── pom.xml
    └── src/
        ├── main/java/             modele, etat, reseau, controleurs, util
        ├── main/resources/        styles (charte graphique), images
        └── test/java/             tests JUnit (voir client.md, section 7)
```
