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

* **Serveur Central C (VM Azure) :** Processus principal hébergé sur une Machine Virtuelle sous Linux Debian dans le cloud Azure. Développé en C, ce serveur multitâche traite les requêtes de multiples clients en parallèle, sans que les temps de traitement ou les calculs cryptographiques ne bloquent la boucle principale. Il fait autorité sur la logique métier : il valide les actions, calcule la preuve de travail, et gère en RAM l'intégration des transactions dans une blockchain privée (hashage SHA-256).

* **Base de données PostgreSQL :** Assure la persistance des données et la restauration du contexte au redémarrage. Le serveur C s'y connecte via la bibliothèque libpq sur le port standard 5432. Au lieu de stocker des données en vrac, elle sauvegarde spécifiquement les blocs validés de la blockchain, garantissant la traçabilité de l'historique (cartes actives/inactives, recommandations, légitimations).

* **pgAdmin 4 (Outil d'Administration) ** Interface web de gestion du SGBD, déployée en parallèle dans un conteneur Docker sur la même VM. Cet outil est réservé à l'équipe de développement pour administrer PostgreSQL, vérifier les tables et potentiellement simuler une modification frauduleuse de données lors de la démonstration de la Phase 4.

**Choix de l'hébergement sur Azure**

>Plutôt que de déployer notre serveur sur un poste physique ou sur un serveur partagé (comme Linserv), nous avons privilégié une machine virtuelle sur le cloud Azure. Cette solution nous offre un contrôle total sur l'environnement d'exécution et facilite grandement le travail collaboratif à distance. Elle nous a notamment permis de démarrer et d'arrêter le serveur à la demande pour nos sessions de développement et de test.

**Sélection de PostgreSQL et de son interface**

>Pour la gestion de la base de données, notre choix s'est naturellement porté sur PostgreSQL. Il s'agit non seulement de l'un des systèmes de gestion de bases de données relationnelles les plus robustes et utilisés sur le marché, mais également de l'outil que notre équipe maîtrise le mieux. Afin de gagner en efficacité, nous avons intégré une interface graphique (pgAdmin) permettant une administration visuelle, intuitive et beaucoup plus pratique de nos tables et de nos données.

## 2. Architecture logicielle du serveur C

```mermaid
graph TD
    Client([Client JavaFX]) <-->|Socket TCP| Reseau[Module Réseau<br>Écoute & Réception]
    
    Reseau <-->|Données brutes / Réponses| Parser[Module Protocole & <br>Décodage / Encodage des requêtes]
    
    Parser <-->|Commandes prêtes| Metier[Module Contrôleur<br>Vérification des règles & Logique]
    
    Metier <-->|Mise à jour & Lecture| Blockchain[(Module Blockchain<br>Stockage en RAM)]
    Metier <-->|Sauvegarde / Chargement| Persistance[(Module BDD<br>Interface libpq / SQL)]
    
    Persistance <-->|Port 5432| DB[(PostgreSQL)]
```

Le flux de traitement de l'application s'organise selon des modules séquentiels à responsabilité unique :

* **Client JavaFX & Communication :** L'interface graphique permet aux utilisateurs d'interagir avec les cartes des villes (ex. création d'une carte "Paris", recommandation de "Lyon", ou vote lors d'une battle). Elle communique avec le serveur via un Socket TCP.

* **Module Réseau (Écoute & Réception) :** Premier niveau du serveur, il gère la connexion socket, intercepte les connexions entrantes, reçoit les données brutes et expédie les réponses.

* **Module Protocole (Décodage / Encodage) :** Il traduit les flux bruts en commandes exploitables par l'application, et s'occupe du formatage inverse pour les réponses destinées au client.

* **Module Contrôleur (Logique Métier) :** Véritable cœur décisionnel du système, il réceptionne les commandes, valide systématiquement les opérations (règles métier, autorisations) et orchestre la suite du traitement.

* **Double système de gestion des données :** Une fois les actions validées, le Contrôleur répartit la charge vers deux composants pour allier réactivité et pérennité :

* **Module Blockchain (RAM) :** Gère l'ajout, le chaînage et la vérification de la chaîne de blocs privée directement en mémoire vive, assurant une traçabilité immédiate et performante des actions.

* **Module Persistance (BDD) :**  Assure la sauvegarde à long terme et le chargement initial en exécutant des requêtes SQL vers une base de données PostgreSQL via la bibliothèque libpq (sur le port 5432).

L'arrêt du serveur et la libération des ressources sont décrits en section 6.

Cette séparation stricte entre l'interface réseau, la validation logique des cartes urbaines et le double stockage (RAM / Persistance relationnelle) garantit la fluidité des échanges, le traitement multitâche et la sécurité des données transactionnelles.

**La séparation stricte en Modules (Réseau, Parser, Contrôleur)**

>Bien que la mise en place d'un serveur multitâche soit imposée pour traiter les requêtes en parallèle, l'organisation interne du code source C a été laissée à notre discrétion. Nous avons opté pour une architecture modulaire reposant sur une séparation stricte des responsabilités à travers trois composants : le module Réseau (gestion des sockets), le module Parser (décodage des requêtes) et le module Contrôleur (application des règles métier et de la logique applicative). Ce découpage structurel rend le code nettement plus lisible et testable, en évitant l'écueil des fonctions monolithiques pour respecter la contrainte de qualité limitant chaque fonction à un maximum de 200 lignes.

**L'utilisation de libpq**

>Pour assurer la sauvegarde et la restauration du contexte vers PostgreSQL, nous avons intégré la bibliothèque native libpq. En tant qu'API officielle pour le langage C, elle s'impose comme la solution la plus standard et robuste pour s'interfacer avec ce gestionnaire de base de données. Elle offre des performances optimales et permet d'exécuter des requêtes SQL de façon asynchrone. Cette approche non bloquante est indispensable pour garantir que la boucle principale du serveur puisse continuer à accepter et traiter les actions des autres utilisateurs sans subir de latence lors des accès à la base.

## 3. Organisation des structures de données en mémoire (RAM)

```mermaid
    classDiagram
        class Bloc {
            +int index
            +long timestamp
            +char author[33]
            +char data[1024]
            +char prev_hash[65]
            +long nonce
            +char hash[65]
            +Bloc* suivant
        }

        class Blockchain {
            +Bloc* premier_bloc
            +Bloc* dernier_bloc
            +int taille
        }

        Blockchain "1" --> "1" Bloc : pointe vers
        Bloc "1" --> "0..1" Bloc : pointeur suivant
```

* **Structure Bloc :** Représente une action validée unique, conformément au cahier des charges (une action = un bloc). Elle regroupe son identifiant (`index`), son horodatage en millisecondes (`timestamp`), l'auteur de l'action (`author`, pseudo de l'utilisateur ou `NULL` pour le bloc genesis), la charge utile décrivant l'action (`data`), l'empreinte du bloc précédent (`prev_hash`), la preuve de travail (`nonce`), son empreinte propre (`hash`) et un pointeur vers le bloc suivant.
* **Structure Blockchain :** Gestionnaire en RAM qui conserve les pointeurs vers la tête (`premier_bloc`, le bloc genesis) et la queue (`dernier_bloc`) de la liste chaînée, ainsi que la taille totale de la chaîne.

**Structure de contrôle en O(1)**

> L'encapsulation de la chaîne dans une structure Blockchain dotée d'un pointeur `dernier_bloc` a été conçue pour permettre des insertions en complexité temporelle O(1). Cela évite au système de devoir reparcourir l'historique complet à chaque ajout de bloc.

**Une action, un bloc**

> Conformément au cahier des charges, chaque bloc représente une unique action validée par le serveur (création de carte, recommandation, vote, etc.), et non un lot de transactions. Ce choix simplifie la structure et fait correspondre directement chaque ligne de la table `blockchain` en base à un bloc en mémoire, sans logique d'agrégation supplémentaire.

**Sécurité et prévisibilité mémoire**

> Le typage statique des tableaux de caractères (`char hash[65]`, `char data[1024]`) a été choisi pour aligner la mémoire sur la taille exacte d'une empreinte SHA-256 (64 caractères hexadécimaux + terminateur nul) et pour borner le volume des données embarquées. Le champ `data` est fixé à 1024 caractères afin de contenir le JSON d'une création de carte, qui embarque désormais une URL d'image (200 caractères maximum) en plus de la description. Cette approche prévient la fragmentation mémoire en C et rend le poids des paquets réseau parfaitement prévisible.

## 4. Modèle de la base de données

```mermaid
    erDiagram
        BLOCKCHAIN {
            int index PK
            timestamp timestamp
            string author FK "nullable"
            string data
            string prev_hash
            string nonce
            string hash "UNIQUE"
        }

        UTILISATEUR {
            int id_utlisateur PK
            string pseudo 
            string hash_mdp
            int nb_aleatoire
        }

        CARTE {
            int id_carte PK
            string creator FK
            string owner FK
            statut_carte statut
            string image_url "nullable, 200 car. max"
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
            int votes_a
            int votes_b
            statut statut
            int gagnant FK "nullable"
            timestamp fin_prevue
            int bloc_debut FK
            int bloc_resultat FK "nullable"
        }

        LEGITIMATION {
            string pseudo PK, FK
            int id_carte PK, FK
            statut statut
            int bloc FK
        }

        REVENDICATION {
            string pseudo PK, FK
            int id_carte PK, FK
            statut statut
            int bloc FK
        }

        AUTHENTIFICATION {
            string pseudo PK, FK
            int id_carte PK, FK
            statut statut
            int bloc FK
        }

        RECOMMANDATION {
            string pseudo PK, FK
            int id_carte PK, FK
            boolean active
            int bloc_creation FK
            int bloc_repudiation FK "nullable"
        }

        VOTE {
            int id_battle PK, FK
            string pseudo PK, FK
            int id_carte FK
            int bloc FK
        }

        %% Relations BLOCKCHAIN
        UTILISATEUR |o--o{ BLOCKCHAIN : "rédige (author)"
        
        %% Relations CARTE
        UTILISATEUR ||--o{ CARTE : "crée (creator)"
        UTILISATEUR ||--o{ CARTE : "possède (owner)"
        BLOCKCHAIN ||--o{ CARTE : "enregistrée dans (bloc_creation)"
        
        %% Relations BATTLE
        UTILISATEUR ||--o{ BATTLE : "organise (createur_battle)"
        CARTE ||--o{ BATTLE : "participe en tant que (carte_a)"
        CARTE ||--o{ BATTLE : "participe en tant que (carte_b)"
        CARTE |o--o{ BATTLE : "remporte (gagnant)"
        BLOCKCHAIN ||--o{ BATTLE : "débute au (bloc_debut)"
        BLOCKCHAIN |o--o{ BATTLE : "se termine au (bloc_resultat)"
        
        %% Relations LEGITIMATION
        UTILISATEUR ||--o{ LEGITIMATION : "effectue"
        CARTE ||--o{ LEGITIMATION : "concerne"
        BLOCKCHAIN ||--o{ LEGITIMATION : "validée au (bloc)"

        %% Relations REVENDICATION
        UTILISATEUR ||--o{ REVENDICATION : "effectue"
        CARTE ||--o{ REVENDICATION : "concerne"
        BLOCKCHAIN ||--o{ REVENDICATION : "validée au (bloc)"

        %% Relations AUTHENTIFICATION
        UTILISATEUR ||--o{ AUTHENTIFICATION : "effectue"
        CARTE ||--o{ AUTHENTIFICATION : "concerne"
        BLOCKCHAIN ||--o{ AUTHENTIFICATION : "validée au (bloc)"

        %% Relations RECOMMANDATION
        UTILISATEUR ||--o{ RECOMMANDATION : "recommande"
        CARTE ||--o{ RECOMMANDATION : "est recommandée"
        BLOCKCHAIN ||--o{ RECOMMANDATION : "débute au (bloc_creation)"
        BLOCKCHAIN |o--o{ RECOMMANDATION : "annulée au (bloc_repudiation)"

        %% Relations VOTE
        BATTLE ||--o{ VOTE : "reçoit"
        UTILISATEUR ||--o{ VOTE : "soumet"
        CARTE ||--o{ VOTE : "en faveur de (id_carte)"
        BLOCKCHAIN ||--o{ VOTE : "enregistré au (bloc)"
```

### Schéma relationnel

**BLOCKCHAIN** (<u>index</u>, timestamp, #author, data, prev_hash, nonce, hash)
- `#author` référence `UTILISATEUR.pseudo` (nullable)
- `UNIQUE(hash)`

**UTILISATEUR** (<u>id_utilisateur</u>, pseudo, hash_mdp, nb_aleatoire)

**CARTE** (<u>id_carte</u>, #creator, #owner, statut, image_url, ville, pays, description, nb_recommandations, #bloc_creation)
- `#creator` référence `UTILISATEUR.pseudo`
- `#owner` référence `UTILISATEUR.pseudo`
- `#bloc_creation` référence `BLOCKCHAIN.index`
- `statut` ∈ statut_carte
- `image_url` : TEXT nullable, URL `http(s)` de 200 caractères maximum (`CHECK (char_length(image_url) <= 200)`), validée par le serveur ; immuable après création comme le reste de la carte

**BATTLE** (<u>id_battle</u>, #createur_battle, #carte_a, #carte_b, votes_a, votes_b, statut, #gagnant, fin_prevue, #bloc_debut, #bloc_resultat)
- `#createur_battle` référence `UTILISATEUR.pseudo`
- `#carte_a` référence `CARTE.id_carte`
- `#carte_b` référence `CARTE.id_carte`
- `#gagnant` référence `CARTE.id_carte` (nullable)
- `#bloc_debut` référence `BLOCKCHAIN.index`
- `#bloc_resultat` référence `BLOCKCHAIN.index` (nullable)
- `statut` ∈ statut
- `CHECK (carte_a <> carte_b)`

**LEGITIMATION** (<u>#pseudo, #id_carte</u>, statut, #bloc)
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#id_carte` référence `CARTE.id_carte`
- `#bloc` référence `BLOCKCHAIN.index`
- `statut` ∈ statut

**REVENDICATION** (<u>#pseudo, #id_carte</u>, statut, #bloc)
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#id_carte` référence `CARTE.id_carte`
- `#bloc` référence `BLOCKCHAIN.index`
- `statut` ∈ statut

**AUTHENTIFICATION** (<u>#pseudo, #id_carte</u>, statut, #bloc)
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#id_carte` référence `CARTE.id_carte`
- `#bloc` référence `BLOCKCHAIN.index`
- `statut` ∈ statut

**RECOMMANDATION** (<u>#pseudo, #id_carte</u>, active, #bloc_creation, #bloc_repudiation)
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#id_carte` référence `CARTE.id_carte`
- `#bloc_creation` référence `BLOCKCHAIN.index`
- `#bloc_repudiation` référence `BLOCKCHAIN.index` (nullable)

**VOTE** (<u>#id_battle, #pseudo</u>, #id_carte, #bloc)
- `#id_battle` référence `BATTLE.id_battle`
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#id_carte` référence `CARTE.id_carte`
- `#bloc` référence `BLOCKCHAIN.index`
- `UNIQUE(id_battle, pseudo)`

---

### Domaines (énumérations)

- **statut_carte** = {active, archivee}
- **statut** = {en_cours, terminee}

## 5. Structure de la blockchain : format des blocs et du champ `data`

### 5.1 Enveloppe d'un bloc

```
BLOCK = {
  index       // position dans la chaîne (0 = genesis)
  timestamp   // horodatage à la création du bloc
  author      // FK UTILISATEUR.pseudo, NULL si action déclenchée par le serveur
  data        // voir 5.2 ci-dessous
  prev_hash   // hash du bloc précédent, "0"*64 pour le genesis
  nonce
  hash        // SHA-256 sur (index, timestamp, author, data, prev_hash, nonce)
}
```

Cette structure logique correspond directement à la structure C `Bloc` décrite en section 3 (`char data[1024]` contenant la sérialisation JSON du champ `data` ci-dessous).

### 5.2 Format du champ `data`

Chaque bloc encode une action unique sous une forme homogène, quelle que soit sa nature :

```json
{
  "fonction": "NOM_FONCTION",
  "contenu": { ... spécifique à la fonction ... }
}
```

| # | fonction | author | contenu | effet sur la BDD au replay |
|---|---|---|---|---|
| 0 | `GENESIS` | `NULL` | `{}` | rien |
| 1 | `CREATE_CARTE` | créateur | `{id_carte, ville, pays, description, image_url}` | `INSERT CARTE(id_carte, creator=author, owner=author, statut='active', nb_recommandations=0, bloc_creation=index, ...)` |
| 2 | `RECOMMANDER` | recommandeur | `{id_carte}` | `INSERT RECOMMANDATION(pseudo=author, id_carte, active=true, bloc_creation=index)`, puis `CARTE.nb_recommandations += 1` |
| 3 | `REPUDIER` | recommandeur | `{id_carte}` | `UPDATE RECOMMANDATION SET active=false, bloc_repudiation=index WHERE pseudo=author AND id_carte=... AND active=true`, puis `nb_recommandations -= 1` |
| 4 | `LANCER_BATTLE` | initiateur | `{id_battle, carte_a, carte_b, fin_prevue}` | `INSERT BATTLE(id_battle, createur_battle=author, carte_a, carte_b, votes_a=0, votes_b=0, statut='en_cours', bloc_debut=index)` |
| 5 | `VOTER_BATTLE` | votant | `{id_battle, id_carte}` | `INSERT VOTE(id_battle, pseudo=author, id_carte, bloc=index)`, puis incrémente `votes_a` ou `votes_b` |
| 6 | `RESULTAT_BATTLE` | `NULL` (timer serveur) | `{id_battle, votes_a, votes_b, gagnant}` (gagnant = id_carte ou `null` si égalité) | `UPDATE BATTLE SET statut='terminee', gagnant=..., bloc_resultat=index` ; si gagnant non null, la carte perdante passe au statut `archivee` |
| 7 | `LEGITIMATION` | demandeur | `{id_carte}` | `INSERT LEGITIMATION(pseudo=author, id_carte, statut='terminee', bloc=index)` (acceptation automatique, un seul bloc suffit) |
| 8 | `REVENDICATION` | revendiquant (doit être légitimé) | `{id_carte}` | `INSERT REVENDICATION(pseudo=author, id_carte, statut='terminee', bloc=index)`, puis `UPDATE CARTE SET owner=author` |
| 9 | `AUTHENTIFICATION` | légitimé | `{id_carte}` | `INSERT AUTHENTIFICATION(pseudo=author, id_carte, statut='terminee', bloc=index)` |

## 6. Arrêt propre du serveur

Le cahier des charges (§6, action minimale n°10 et cas d'utilisation 27) exige « un moyen d'arrêter le serveur et de libérer les ressources utilisées ». La démonstration de la Phase 4 en dépend (« arrêt du serveur », puis « redémarrage à chaud » et restauration du contexte). Cette section décrit le déclencheur de l'arrêt et la séquence de libération des ressources.

```mermaid
sequenceDiagram
    participant Admin as Administrateur
    participant Main as Thread principal<br>(boucle accept)
    participant Clients as Threads clients
    participant Timer as Thread timer battles
    participant BDD as PostgreSQL

    Admin->>Main: SIGINT / SIGTERM ou commande "stop"
    Main->>Main: drapeau shutdown_requested = 1
    Main->>Main: fermeture de la socket d'écoute
    Main->>Clients: message SERVER_SHUTDOWN
    Clients-->>Main: fin de la requête en cours puis pthread_exit
    Main->>Timer: arrêt demandé, pthread_join
    Main->>BDD: fin des écritures en attente, PQfinish
    Main->>Main: libération blockchain, mutex, sockets
    Main-->>Admin: code de sortie 0
```

### 6.1 Déclenchement

L'arrêt peut être demandé de deux façons, qui aboutissent au même traitement :

* **Signal système :** le serveur intercepte `SIGINT` (Ctrl+C) et `SIGTERM` avec `sigaction()`. Le gestionnaire de signal se limite à positionner un drapeau global `volatile sig_atomic_t shutdown_requested`, car seules des opérations très restreintes sont autorisées dans un gestionnaire de signal (pas de `free`, de `printf` ni d'appel à libpq).
* **Commande d'administration :** un thread dédié lit l'entrée standard du serveur. La commande `stop` positionne le même drapeau. Elle est accessible uniquement depuis la console du serveur, jamais par les sockets clients : aucun client ne peut donc arrêter la plateforme.

La boucle `accept()` du thread principal utilise un délai d'attente (`select()` ou `poll()` avec timeout d'une seconde) afin de tester régulièrement le drapeau au lieu de rester bloquée indéfiniment.

### 6.2 Séquence de libération des ressources

Une fois le drapeau levé, le thread principal exécute les étapes suivantes, dans cet ordre :

1. **Arrêt des nouvelles connexions :** fermeture de la socket d'écoute (`close()`), ce qui libère le port 8000.
2. **Prévenir les clients :** envoi du message `SERVER_SHUTDOWN` à chaque client connecté (voir `docs/socket.md`), pour que l'interface JavaFX affiche l'arrêt au lieu d'une erreur de connexion.
3. **Terminer les threads clients :** chaque thread termine la requête en cours (y compris un minage déjà lancé, pour ne pas perdre une action validée), refuse les nouvelles requêtes, ferme sa socket puis se termine. Le thread principal attend leur fin avec `pthread_join()`.
4. **Arrêter le thread timer des battles :** les battles encore ouvertes ne sont pas résolues de force. Leur bloc `LANCER_BATTLE` est déjà dans la blockchain et leur statut `en_cours` est restauré au redémarrage.
5. **Finaliser la base de données :** les blocs en attente d'écriture sont enregistrés, la connexion est fermée avec `PQfinish()`.
6. **Libérer la mémoire :** parcours de la liste chaînée de la blockchain pour libérer chaque `Bloc`, puis de la table des clients connectés, et destruction des mutex (`pthread_mutex_destroy`).
7. **Sortie du processus** avec le code `0`.

### 6.3 Garanties

> Toute action acceptée avant l'arrêt a été inscrite dans un bloc, puis sauvegardée en base (cas d'utilisation 25). L'arrêt n'introduit donc aucune perte de données : le redémarrage à chaud recharge la blockchain depuis PostgreSQL et reconstruit le contexte (cas d'utilisation 2 et 22). Une vérification de la mémoire avec `valgrind --leak-check=full` après un arrêt permet de contrôler l'absence de fuite.

## 7. Arborescence (des changements pourront être effectués selon l'évolution du projet)

    SAE301/
    ├── README.md                          # vue d'ensemble + sommaire renvoyant vers docs/
    │
    ├── docs/
    │   ├── architecture.md                # archi serveur, archi client, schéma BDD, blockchain
    │   ├── client.md                      # modèle client JavaFX (MVC)
    │   ├── socket.md                      # protocole applicatif, format des messages, erreurs (§5.4)
    │   ├── roles.md                       # répartition des rôles (ajouté)
    │   ├── regles-metier.md               # règles métier, points ouverts du §13 (ajouté)
    │   ├── diagrammes-sequence.md         # diagrammes de séquence (encore manquant — à faire)
    │   └── Charte_Graphique/
    │       └── ...                        # images, maquettes, palette de couleurs
    │
    ├── server/                            # (phase 2 - code C, vide pour l'instant)
    │   ├── src/
    │   │   ├── main.c
    │   │   ├── network/                   # sockets, gestion multitâche
    │   │   ├── blockchain/                # bloc, chaînage, SHA-256, preuve de travail
    │   │   ├── db/                        # interface PostgreSQL (libpq)
    │   │   └── business/                  # logique métier (cartes, battles, légitimations...)
    │   ├── include/
    │   ├── tests/
    │   └── Makefile
    │
    ├── client/                            # (phase 2 - code Java/JavaFX, vide pour l'instant)
    │   ├── src/
    │   │   ├── main/
    │   │   │   ├── java/
    │   │   │   │   ├── model/             # classes du domaine (Carte, Utilisateur, Battle...)
    │   │   │   │   ├── controller/        # contrôleurs JavaFX
    │   │   │   │   ├── view/              # FXML
    │   │   │   │   └── network/           # NetworkClient (sockets)
    │   │   │   └── resources/
    │   │   │       └── fxml/
    │   │   └── test/
    │   └── pom.xml (ou build.gradle)
    │
    └── db/
        └── schema.sql                     # script de création des tables PostgreSQL