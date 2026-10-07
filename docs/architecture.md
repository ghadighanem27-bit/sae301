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

* **Base de données PostgreSQL :** Assure la persistance des données et la restauration du contexte au redémarrage. Le serveur C s'y connecte via la bibliothèque libpq sur le port standard 5432. Elle contient deux niveaux de données : la table `blockchain`, qui conserve les blocs validés et reste la référence (traçabilité de l'historique, sauvegarde du contexte), et des tables d'état courant (cartes, recommandations, battles, votes, légitimations, revendications, authentifications) dérivées de la blockchain pour éviter de la parcourir à chaque consultation. S'y ajoute la table des utilisateurs (comptes). Les tables d'état courant sont mises à jour dans la même transaction que l'écriture du bloc et peuvent être reconstruites à partir de la blockchain (voir section 4, « Cohérence entre la blockchain et l'état courant »).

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

Cette séparation stricte entre l'interface réseau, la validation logique des cartes urbaines et le double stockage (RAM / Persistance relationnelle) garantit la fluidité des échanges, le traitement multitâche et la sécurité des données transactionnelles.

**La séparation stricte en Modules (Réseau, Parser, Contrôleur)**

>Bien que la mise en place d'un serveur multitâche soit imposée pour traiter les requêtes en parallèle, l'organisation interne du code source C a été laissée à notre discrétion. Nous avons opté pour une architecture modulaire reposant sur une séparation stricte des responsabilités à travers trois composants : le module Réseau (gestion des sockets), le module Parser (décodage des requêtes) et le module Contrôleur (application des règles métier et de la logique applicative). Ce découpage structurel rend le code nettement plus lisible et testable, en évitant l'écueil des fonctions monolithiques pour respecter la contrainte de qualité limitant chaque fonction à un maximum de 200 lignes.

**L'utilisation de libpq**

> Pour assurer la sauvegarde et la restauration du contexte vers PostgreSQL, nous avons retenu la bibliothèque libpq, API officielle pour le langage C et l'une des bibliothèques autorisées par le sujet. Les appels sont synchrones (`PQexec`, `PQexecParams`). Ce choix est compatible avec l'exigence de serveur multitâche : chaque client étant traité par son propre thread, un accès à la base qui attend une réponse ne bloque que le thread du client concerné, jamais la boucle d'acceptation ni les autres clients. Nous n'utilisons donc pas le mode asynchrone de libpq (`PQsendQuery`), qui compliquerait le code sans bénéfice dans cette architecture.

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

* **Structure Bloc :** Représente une action validée unique, conformément au cahier des charges (une action = un bloc). Elle regroupe son identifiant (`index`), son horodatage en millisecondes (`timestamp`), l'auteur de l'action (`author`, pseudo de l'utilisateur ; chaîne vide pour les blocs sans auteur, c'est-à-dire le genesis et les résultats de battle émis par le timer du serveur, représentée par `NULL` en base), la charge utile décrivant l'action (`data`), l'empreinte du bloc précédent (`prev_hash`), la preuve de travail (`nonce`), son empreinte propre (`hash`) et un pointeur vers le bloc suivant.
* **Structure Blockchain :** Gestionnaire en RAM qui conserve les pointeurs vers la tête (`premier_bloc`, le bloc genesis) et la queue (`dernier_bloc`) de la liste chaînée, ainsi que la taille totale de la chaîne.

**Structure de contrôle en O(1)**

> L'encapsulation de la chaîne dans une structure Blockchain dotée d'un pointeur `dernier_bloc` a été conçue pour permettre des insertions en complexité temporelle O(1). Cela évite au système de devoir reparcourir l'historique complet à chaque ajout de bloc.

**Une action, un bloc**

> Conformément au cahier des charges, chaque bloc représente une unique action validée par le serveur (création de carte, recommandation, vote, etc.), et non un lot de transactions. Ce choix simplifie la structure et fait correspondre directement chaque ligne de la table `blockchain` en base à un bloc en mémoire, sans logique d'agrégation supplémentaire.

**Sécurité et prévisibilité mémoire**

> Le typage statique des tableaux de caractères (`char hash[65]`, `char author[33]`, `char data[1024]`) a été choisi pour aligner la mémoire sur la taille exacte d'une empreinte SHA-256 (64 caractères hexadécimaux + terminateur nul), pour borner la taille du pseudo (32 octets maximum, non vide) et pour borner le volume des données embarquées. Cette approche prévient la fragmentation mémoire en C et rend le poids des paquets réseau parfaitement prévisible.

**Dimensionnement du champ `data`**

> La taille de 1024 octets découle de limites explicites sur les champs d'une carte, exprimées en octets UTF-8 et vérifiées par le Parser avant tout traitement : `ville` 60, `pays` 60, `description` 300 et `image_url` 200 octets, soit 620 octets au maximum. La structure JSON de `CREATE_CARTE` (clés, accolades, guillemets, identifiant) ajoute environ 110 octets : le cas nominal occupe donc au plus 730 octets, ce qui laisse une marge d'environ 290 octets pour l'échappement JSON. Les caractères de contrôle sont refusés ; seuls `"` et `\` sont échappés (2 octets au lieu de 1) et les caractères non ASCII sont conservés tels quels, sans échappement `\uXXXX`. Dans le pire cas théorique (champs composés uniquement de guillemets), le JSON dépasserait 1024 octets : le serveur sérialise donc `data`, contrôle sa longueur avant de miner le bloc et refuse la demande si elle ne tient pas (erreur 400, « Champ trop long »). Les autres actions (recommandation, vote, etc.) ne transportent que des identifiants et restent très en deçà de cette limite.

## 4. Modèle de la base de données

```mermaid
    erDiagram
        BLOCKCHAIN {
            int index PK
            bigint timestamp "epoch en ms"
            string author FK "nullable"
            text data "JSON tel que haché"
            string prev_hash
            bigint nonce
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
- `#author` référence `UTILISATEUR.pseudo` (nullable : `NULL` pour le genesis et les blocs émis par le serveur, correspond à la chaîne vide côté C)
- `timestamp` et `nonce` : `BIGINT`. Le timestamp est stocké en millisecondes depuis l'epoch, valeur identique à celle du `long` C, sans conversion (un type `TIMESTAMP` modifierait la valeur relue et fausserait le hash)
- `data` : `TEXT`, et non `JSONB`, car `JSONB` normalise les espaces et l'ordre des clés, ce qui changerait la chaîne hachée
- `UNIQUE(hash)`

**UTILISATEUR** (<u>id_utilisateur</u>, pseudo, hash_mdp, nb_aleatoire)

**CARTE** (<u>id_carte</u>, #creator, #owner, statut, image_url, ville, pays, description, nb_recommandations, #bloc_creation)
- `#creator` référence `UTILISATEUR.pseudo`
- `#owner` référence `UTILISATEUR.pseudo`
- `#bloc_creation` référence `BLOCKCHAIN.index`
- `statut` ∈ statut_carte
- `image_url` : TEXT nullable, URL `http(s)` de 200 caractères maximum (`CHECK (char_length(image_url) <= 200)`), validée par le serveur ; immuable après création, comme `ville`, `pays` et `description` (contrairement à `owner`, `statut` et `nb_recommandations`, qui évoluent avec les actions)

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
- `id_carte` doit valoir `BATTLE.carte_a` ou `BATTLE.carte_b` de la battle `id_battle`. Cette contrainte porte sur une autre table et ne peut pas s'écrire en `CHECK` : le Contrôleur la vérifie avant de miner le bloc (refus 422), et la base la garantit par un trigger :

```sql
CREATE FUNCTION check_vote_carte() RETURNS trigger AS $$
BEGIN
  IF NOT EXISTS (SELECT 1 FROM battle
                 WHERE id_battle = NEW.id_battle
                   AND NEW.id_carte IN (carte_a, carte_b)) THEN
    RAISE EXCEPTION 'carte % hors de la battle %', NEW.id_carte, NEW.id_battle;
  END IF;
  RETURN NEW;
END;
$$ LANGUAGE plpgsql;

CREATE TRIGGER trg_vote_carte BEFORE INSERT ON vote
  FOR EACH ROW EXECUTE FUNCTION check_vote_carte();
```

---

### Domaines (énumérations)

- **statut_carte** = {active, archivee}
- **statut** = {en_cours, terminee}

### Cohérence entre la blockchain et l'état courant

La table `blockchain` est la référence. Les tables `carte`, `recommandation`, `battle`, `vote`, `legitimation`, `revendication` et `authentification` sont des données dérivées : chacune de leurs lignes résulte de l'application d'un ou plusieurs blocs, selon la colonne « effet sur la BDD au replay » du tableau de la section 5.2. La table `utilisateur` (comptes) n'est pas dérivée de la blockchain et n'est pas reconstruite.

* **Écriture atomique :** pour chaque action validée, l'insertion du bloc et la mise à jour de l'état courant sont exécutées dans une même transaction (`BEGIN` ... `COMMIT`). En cas d'échec, un `ROLLBACK` annule l'ensemble : la base ne contient jamais un bloc sans ses effets, ni des effets sans leur bloc.
* **Contrôle au démarrage :** le serveur charge les blocs, vérifie la chaîne (hash de chaque bloc, chaînage `prev_hash`, preuve de travail), puis contrôle que l'état courant correspond à la blockchain (par exemple, aucune ligne dérivée ne référence un bloc absent de la chaîne).
* **Reconstruction :** en cas de perte ou d'incohérence, les tables dérivées sont vidées puis reconstruites en rejouant les blocs dans l'ordre, dans une seule transaction, avec les règles de la section 5.2. En cas de désaccord entre la blockchain et l'état courant, la blockchain fait toujours foi.

## 5. Structure de la blockchain : format des blocs et du champ `data`

### 5.1 Enveloppe d'un bloc

```
BLOCK = {
  index       // position dans la chaîne (0 = genesis)
  timestamp   // horodatage à la création du bloc
  author      // FK UTILISATEUR.pseudo, NULL si action déclenchée par le serveur (chaîne vide en C)
  data        // voir 5.2 ci-dessous
  prev_hash   // hash du bloc précédent, "0"*64 pour le genesis
  nonce
  hash        // SHA-256, voir 5.3
}
```

Cette structure logique correspond directement à la structure C `Bloc` décrite en section 3 (`char data[1024]` contenant la sérialisation JSON du champ `data` ci-dessous).

### 5.2 Format du champ `data`

Chaque bloc encode une action unique sous une forme homogène, quelle que soit sa nature :

```json
{
  "fonction": "NOM_FONCTION",
  "author" : "UTILISATEUR.pseudo",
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
<<<<<<< HEAD
| 9 | `AUTHENTIFICATION` | légitimé | `{id_carte}` | `INSERT AUTHENTIFICATION(pseudo=author, id_carte, statut='terminee', bloc=index)` |
=======
| 9 | `AUTHENTIFICATION` | légitimé | `{id_carte}` | `INSERT AUTHENTIFICATION(pseudo=author, id_carte, statut='terminee', bloc=index)` |

### 5.3 Calcul du hash et représentation des champs

Pour que le hash calculé en RAM soit identique après un aller-retour par la base et un redémarrage, la chaîne hachée et le format de chaque champ sont fixés.

* **Chaîne hachée :** concaténation, dans cet ordre et séparée par `|`, de `index|timestamp|author|data|prev_hash|nonce`. Le séparateur est sans ambiguïté, car `|` est interdit dans tout champ saisi par un client (voir section 7) et n'apparaît pas dans la structure JSON de `data`.
* **Format des champs :** `index`, `timestamp` (millisecondes depuis l'epoch) et `nonce` en décimal ; `author` en pseudo, ou chaîne vide s'il n'y a pas d'auteur ; `data` tel que stocké, sans reformatage ; `prev_hash` en 64 caractères hexadécimaux minuscules (`"0"` répété 64 fois pour le genesis).
* **Résultat :** SHA-256 en 64 caractères hexadécimaux minuscules, qui doit commencer par `difficulté` zéros.
* **Auteur dans le hash :** le sujet liste l'identifiant, le timestamp, les données de l'action, le hash précédent et le nonce. Nous y ajoutons `author`, car l'auteur est l'identité du client qui a émis l'action et fait partie des « données de l'action client ». L'inclure dans le hash permet de détecter qu'une action a été réattribuée à un autre utilisateur.
* **Valeur `NULL` de `author` :** en C, `char author[33]` contient le pseudo (32 octets maximum, jamais vide) ou la chaîne vide pour le genesis et les blocs émis par le timer. La chaîne vide est donc sans ambiguïté et correspond à `NULL` en base : le serveur passe un paramètre `NULL` à libpq quand `author[0] == '\0'`, et relit `NULL` comme chaîne vide.
* **Types en base :** `timestamp` et `nonce` en `BIGINT`, `data` en `TEXT` (voir section 4).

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

## 7. Protocole applicatif côté serveur

Le protocole est décrit en détail dans `socket.md` (dictionnaire des messages, format des erreurs). Cette section précise comment le serveur le met en œuvre. Le côté client est décrit dans `client.md`.

### 7.1 Traitement d'une requête

Chaque client est servi par son propre thread, qui répète les étapes suivantes :

1. **Réception :** le Module Réseau lit une requête sur la socket du client.
2. **Décodage :** le Parser découpe la chaîne sur `|`. Il identifie la commande dans une table des commandes connues (nom et nombre d'arguments attendus), puis contrôle les arguments : identifiants numériques, longueurs maximales des champs (section 3), absence de caractères de contrôle. Une commande inconnue ou un argument invalide est refusé par `ERROR|400|...`, sans appeler le Contrôleur. Comme `|` est le séparateur, un champ qui en contient un produit un nombre d'arguments incorrect et est refusé de la même façon.
3. **Règles métier :** le Contrôleur applique les règles de `regles-metier.md`. En cas de refus, le serveur répond `ERROR|<code>|<message>` et aucun bloc n'est créé.
4. **Inscription :** si l'action est valide, le Contrôleur construit le champ `data` (`fonction` et `contenu`, section 5.2), mine le bloc avec le pseudo du client comme `author`, l'ajoute à la blockchain en RAM et l'enregistre en base (section 4).
5. **Réponse :** le Parser encode la réponse `OK_*` correspondante, que le Module Réseau envoie au client.

### 7.2 Correspondance entre commandes et blocs

| Commande client | `fonction` du bloc (section 5.2) | Réponse |
|---|---|---|
| `LOGIN` | aucun bloc (identification de la connexion) | `OK_LOGIN` |
| `CREATE_CARD` | `CREATE_CARTE` | `OK_CARD` |
| `RECOMMEND` | `RECOMMANDER` | `OK_RECOMMEND` |
| `REPUDIATE` | `REPUDIER` | `OK_REPUDIATE` |
| `START_BATTLE` | `LANCER_BATTLE` | `OK_BATTLE` |
| `VOTE_BATTLE` | `VOTER_BATTLE` | `OK_VOTE` |
| `LEGITIMATE` | `LEGITIMATION` | `OK_LEGITIMATE` |
| `CLAIM` | `REVENDICATION` | `OK_CLAIM` |
| `AUTHENTICATE` | `AUTHENTIFICATION` | `OK_AUTHENTICATE` |
| *(aucune : timer du serveur)* | `RESULTAT_BATTLE` | *(aucune, le résultat est visible dans l'état de la battle)* |

Deux messages ne suivent pas le schéma requête puis réponse : `ERROR|<code>|<message>` répond à toute requête refusée, et `SERVER_SHUTDOWN` est émis spontanément par le serveur lors de son arrêt (section 6).

## 8. Arborescence (des changements pourront être effectués selon l'évolution du projet)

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
>>>>>>> 9cd3399af49ca1484d6589659c8daa8dea218011
