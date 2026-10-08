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

* **Base de données PostgreSQL :** Assure la persistance des données et la restauration du contexte au redémarrage. Le serveur C s'y connecte via la bibliothèque libpq sur le port standard 5432. Elle contient deux niveaux de données : la table `blockchain`, qui conserve les blocs validés et reste la référence (traçabilité de l'historique, sauvegarde du contexte), et des tables d'état courant (utilisateurs, cartes, recommandations, battles, votes, légitimations, revendications, authentifications) dérivées de la blockchain. S'y ajoute la table `compte` (mots de passe hachés), volontairement tenue hors de la blockchain. Les tables d'état courant sont mises à jour dans la même transaction que l'écriture du bloc et peuvent être reconstruites à partir de la blockchain (voir section 4, « Cohérence entre la blockchain et l'état courant »).

* **pgAdmin 4 (Outil d'Administration) :** Interface web de gestion du SGBD, déployée en parallèle dans un conteneur Docker sur la même VM. Cet outil est réservé à l'équipe de développement pour administrer PostgreSQL, vérifier les tables et simuler une modification frauduleuse de données lors de la démonstration de la Phase 4.

**Choix de l'hébergement sur Azure**

>Plutôt que de déployer notre serveur sur un poste physique ou sur un serveur partagé (comme Linserv), nous avons privilégié une machine virtuelle sur le cloud Azure. Cette solution nous offre un contrôle total sur l'environnement d'exécution et facilite grandement le travail collaboratif à distance. Elle nous a notamment permis de démarrer et d'arrêter le serveur à la demande pour nos sessions de développement et de test.

**Sélection de PostgreSQL et de son interface**

>Pour la gestion de la base de données, notre choix s'est naturellement porté sur PostgreSQL. Il s'agit non seulement de l'un des systèmes de gestion de bases de données relationnelles les plus robustes et utilisés sur le marché, mais également de l'outil que notre équipe maîtrise le mieux. Afin de gagner en efficacité, nous avons intégré une interface graphique (pgAdmin) permettant une administration visuelle, intuitive et beaucoup plus pratique de nos tables et de nos données.

## 2. Architecture logicielle du serveur C

### 2.1 Modules

```mermaid
graph TD
    Client([Client JavaFX]) <-->|Socket TCP| Reseau[Module Réseau<br>Écoute & Réception]

    Reseau <-->|Données brutes / Réponses| Parser[Module Protocole<br>Décodage / Encodage des requêtes]

    Parser <-->|Commandes prêtes / Résultat| Metier[Module Contrôleur<br>Vérification des règles & Logique]
    Timer[Thread timer<br>des battles] -->|Clôture des battles échues| Metier

    Metier -->|Lecture pour validation| Etat[(Module État<br>état courant en RAM)]
    Metier -->|1. Minage| Blockchain[(Module Blockchain<br>chaîne en RAM, SHA-256, PoW)]
    Metier -->|2. Transaction unique :<br>bloc + état dérivé| Persistance[(Module BDD<br>Interface libpq / SQL)]
    Metier -->|3. Chaînage du bloc<br>et application à l'état| Etat

    Persistance <-->|Port 5432| DB[(PostgreSQL)]
```

Le flux de traitement de l'application s'organise selon des modules à responsabilité unique :

* **Client JavaFX & Communication :** L'interface graphique permet aux utilisateurs d'interagir avec les cartes des villes (ex. création d'une carte "Paris", recommandation de "Lyon", ou vote lors d'une battle). Elle communique avec le serveur via un Socket TCP.

* **Module Réseau (Écoute & Réception) :** Premier niveau du serveur, il gère la socket d'écoute, accepte les connexions entrantes dans la limite fixée (section 2.2), reçoit les données brutes et expédie les réponses et les messages poussés.

* **Module Protocole (Décodage / Encodage) :** Il traduit les flux bruts en commandes exploitables par l'application, et s'occupe du formatage inverse pour les réponses destinées au client, y compris les refus (section 7.3).

* **Module Contrôleur (Logique Métier) :** Véritable cœur décisionnel du système, il réceptionne les commandes, valide systématiquement les opérations (règles métier, autorisations) à partir de l'état en RAM et orchestre l'inscription des actions validées. Il ne contient ni appel socket ni requête SQL.

* **Module Blockchain (RAM) :** Gère la construction des blocs, le minage, le chaînage et la vérification de cohérence (section 5.4) de la chaîne privée en mémoire vive. Ses fonctions sont pures (elles ne font ni réseau ni SQL), ce qui les rend testables isolément.

* **Module État (RAM) :** Contient l'état courant de la plateforme sous forme de structures C (section 3) : utilisateurs, cartes, recommandations, battles, votes, légitimations, revendications, authentifications. Il est reconstruit au démarrage en rejouant la blockchain bloc par bloc, puis mis à jour à chaque bloc ajouté, avec les règles de la section 5.2.

* **Module Persistance (BDD) :** Seul module qui connaît SQL et libpq. Il charge la chaîne au démarrage, et enregistre chaque bloc avec ses effets sur les tables d'état dans une transaction unique.

**Ordre des écritures pour une action validée**

> Le Contrôleur n'écrit jamais séparément dans la blockchain et dans la base. Pour chaque action validée, l'ordre est fixe : (1) construction et minage du bloc à la suite du dernier bloc de la chaîne en RAM ; (2) appel unique au Module Persistance, qui exécute `BEGIN`, l'insertion du bloc, les mises à jour des tables d'état décrites en section 5.2, puis `COMMIT` ; (3) ajout du bloc à la liste chaînée en RAM et application du même bloc à l'état en RAM ; (4) réponse au client, puis diffusion des messages poussés. Le comportement en cas d'échec de la base est décrit en section 6.2.

**Pourquoi un état courant en RAM**

> Le Contrôleur valide les actions sur l'état en RAM plutôt qu'en interrogeant PostgreSQL. Ce choix rend la validation rapide et indépendante de la base, ce qui permet au serveur de fonctionner même lorsque PostgreSQL est indisponible (UC02 et UC17). Il correspond aussi directement à la restauration demandée par le sujet (UC06 et UC18) : l'état est obtenu en parcourant la blockchain. Les tables d'état de PostgreSQL en sont la copie persistée : elles rendent le contenu de la base lisible pendant la démonstration et permettent de détecter une altération des données dérivées (section 5.4).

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
| Console | 1 | Lit l'entrée standard du serveur : commandes `stop` (section 6.3), `verify` et `rebuild` (section 5.4). |
| Timer des battles | 1 | Se réveille chaque seconde et traite les battles dont la fin prévue (60 secondes après le lancement) est dépassée (UC13) : la carte qui a le plus de votes gagne ; en cas d'égalité avec au moins un vote, la battle est relancée pour une nouvelle période de 60 secondes ; après 5 égalités consécutives, un tirage au sort désigne la gagnante ; sans aucun vote, la battle est annulée. Chaque issue produit un bloc. |
| Client | 1 par client connecté | Lit les requêtes de son client, les fait traiter, envoie les réponses. |

Avec N clients connectés, le serveur compte donc **N + 3 threads**. Lors de la démonstration, ce nombre se vérifie avec `ps -T -p <pid>` ou `ls /proc/<pid>/task | wc -l`.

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

**Réponse à l'objection « une écriture attend la fin du minage d'une autre »**

> Le sujet demande qu'un calcul concernant un client ne bloque pas *le serveur* pour les autres clients (cas d'utilisation 9). Pendant un minage, le serveur continue d'accepter les connexions, de lire et décoder les requêtes de tous les clients et de répondre à toutes les consultations. La seule attente est celle d'une autre écriture, pour trois raisons. (1) Elle est inhérente à la chaîne : chaque bloc contient le hash du précédent, donc deux blocs minés en même temps auraient le même `prev_hash` et formeraient une bifurcation ; une blockchain produit ses blocs l'un après l'autre. (2) Elle est bornée : environ 65 536 essais à la difficulté 4, soit quelques dizaines de millisecondes, plus une transaction SQL ; le serveur journalise la durée de chaque minage afin de pouvoir la montrer en démonstration. (3) L'alternative a été écartée : miner hors verrou sur le dernier hash connu, puis revérifier `prev_hash` à l'inscription et recommencer si un autre bloc est passé entre-temps. Elle n'évite pas l'attente (le client « perdant » refait tout son minage), gaspille du calcul quand plusieurs clients écrivent et complique la reprise après un échec SQL.

**Messages poussés**

> Après une écriture réussie, le thread qui l'a réalisée relâche `chain_mutex`, puis diffuse les messages d'état (`CARD`, `REC`, `BATTLE`, `USER`, `ACTION`, voir `client.md` §3.1) : il copie la liste des sockets sous `clients_mutex`, puis écrit sur chaque socket sous son `send_mutex`. Le thread timer diffuse de la même façon le résultat d'une battle et le temps restant.

**Déconnexion d'un client (UC17)**

> Le thread du client détecte la déconnexion, volontaire ou due à une coupure réseau (lecture qui renvoie 0 ou une erreur). Il libère alors la socket et les ressources associées : l'entrée de la table des clients est retirée sous `clients_mutex`, ce qui libère une place (UC05), l'utilisateur est marqué comme déconnecté (`connecte = 0`) et un message poussé `USER` en informe les autres clients. Toutes les actions acceptées avant la déconnexion sont déjà inscrites dans la blockchain et sauvegardées en base si elle est disponible. **Règle d'absence :** une action qui nécessite l'intervention d'un utilisateur déconnecté est refusée par `ERROR|410|Utilisateur indisponible` ; les votes déjà émis par cet utilisateur restent valables et une battle en cours continue normalement, le timer ne dépendant d'aucun client.

## 3. Organisation des structures de données en mémoire (RAM)

```mermaid
    classDiagram
        class Bloc {
            +int index
            +int64_t timestamp
            +char data[1024]
            +char prev_hash[65]
            +int64_t nonce
            +char hash[65]
            +Bloc* suivant
        }

        class Blockchain {
            +Bloc* premier_bloc
            +Bloc* dernier_bloc
            +int taille
            +int difficulte
        }

        class EtatPlateforme {
            +Utilisateur* utilisateurs
            +Carte* cartes
            +Recommandation* recommandations
            +Battle* battles
            +Vote* votes
            +Legitimation* legitimations
            +Revendication* revendications
            +Authentification* authentifications
            +pthread_rwlock_t state_lock
        }

        class Utilisateur {
            +char pseudo[33]
            +int connecte
        }

        class Carte {
            +int id_carte
            +char ville[61]
            +char pays[61]
            +char description[301]
            +char image_url[201]
            +char createur[33]
            +char proprietaire[33]
            +StatutCarte statut
            +int nb_recommandations
            +int authentifiee
        }

        class Recommandation {
            +char pseudo[33]
            +int id_carte
            +int active
        }

        class Battle {
            +int id_battle
            +int carte_a
            +int carte_b
            +char createur[33]
            +int votes_a
            +int votes_b
            +int64_t fin_prevue
            +StatutBattle statut
            +int gagnant
            +int nb_egalites
        }

        class Vote {
            +int id_battle
            +char pseudo[33]
            +int id_carte
        }

        class Legitimation {
            +char pseudo[33]
            +int id_carte
        }

        class Revendication {
            +int id_carte
            +char pseudo[33]
            +char ancien_owner[33]
        }

        class Authentification {
            +int id_carte
            +char pseudo[33]
            +int valide
        }

        class ClientConnecte {
            +int socket
            +pthread_t thread
            +char pseudo[33]
            +pthread_mutex_t send_mutex
        }

        Blockchain "1" --> "1" Bloc : pointe vers
        Bloc "1" --> "0..1" Bloc : pointeur suivant
        EtatPlateforme "1" *-- "0..*" Utilisateur
        EtatPlateforme "1" *-- "0..*" Carte
        EtatPlateforme "1" *-- "0..*" Recommandation
        EtatPlateforme "1" *-- "0..*" Battle
        EtatPlateforme "1" *-- "0..*" Vote
        EtatPlateforme "1" *-- "0..*" Legitimation
        EtatPlateforme "1" *-- "0..*" Revendication
        EtatPlateforme "1" *-- "0..*" Authentification
```

* **Structure Bloc :** Représente une action validée unique, conformément au cahier des charges (une action = un bloc). Elle regroupe son identifiant (`index`), son horodatage en millisecondes depuis l'epoch (`timestamp`), la charge utile décrivant l'action, auteur compris (`data`, section 5.2), l'empreinte du bloc précédent (`prev_hash`), la preuve de travail (`nonce`), son empreinte propre (`hash`) et un pointeur vers le bloc suivant. Le pointeur `suivant` n'entre pas dans le calcul du hash.
* **Structure Blockchain :** Gestionnaire en RAM qui conserve les pointeurs vers la tête (`premier_bloc`, le bloc genesis) et la queue (`dernier_bloc`) de la liste chaînée, la taille totale de la chaîne et la difficulté de la preuve de travail. La difficulté vaut `4` (constante `DIFFICULTE`), valeur retenue par le groupe dans la fourchette de 3 ou 4 zéros indiquée par le sujet.
* **Structure EtatPlateforme :** Variable globale unique contenant l'état courant, sous forme de tableaux dynamiques (`realloc`) de structures. Les légitimations, revendications et authentifications y sont conservées elles aussi : elles sont nécessaires à la reconstitution du contexte d'un utilisateur (UC06), à la restauration (UC18) et à l'affichage des cartes authentifiées et revendiquées (UC10). La validation s'appuie sur `Carte.proprietaire` et `Carte.authentifiee`.
* **Structure Utilisateur :** pseudo et indicateur `connecte`, mis à jour à la connexion et à la déconnexion (UC17). Il n'y a pas de mot de passe : le pseudo saisi à la connexion identifie l'utilisateur (UC05). Un pseudo inconnu est enregistré à sa première connexion, par un bloc `INSCRIPTION` (section 7.2) : l'existence de l'utilisateur est tracée dans la blockchain, mais aucun identifiant secret n'est conservé. Conséquence assumée : l'identité n'étant pas vérifiée dans le cadre de la SAÉ, n'importe qui peut se connecter sous un pseudo libre ou déconnecté ; le refus de double connexion (409) empêche seulement deux sessions simultanées sous un même pseudo.
* **Structure Battle :** deux cartes distinctes (`carte_a`, `carte_b`), les scores, `fin_prevue` (60 secondes après le lancement, ou après chaque relance), `nb_egalites` (égalités consécutives, le tirage au sort intervient à la cinquième) et un statut `en_cours`, `terminee` ou `annulee`. `gagnant` n'est renseigné qu'à la fin (UC11 à UC13).
* **Structure ClientConnecte :** Entrée de la table des clients connectés (au plus `MAX_CLIENTS`), protégée par `clients_mutex`. Le pseudo est renseigné après un `LOGIN` accepté.

**Valeurs des cartes et des utilisateurs**

> La valeur d'une carte est son nombre de recommandations actives (`Carte.nb_recommandations`). La valeur d'un utilisateur n'est pas stockée : le serveur la calcule à la demande, comme la somme des valeurs des cartes qu'il possède plus les recommandations reçues (UC10).

**Structure de contrôle en O(1)**

> L'encapsulation de la chaîne dans une structure Blockchain dotée d'un pointeur `dernier_bloc` a été conçue pour permettre des insertions en complexité temporelle O(1). Cela évite au système de devoir reparcourir l'historique complet à chaque ajout de bloc.

**Une action, un bloc**

> Conformément au cahier des charges, chaque bloc représente une unique action validée par le serveur (création de carte, recommandation, vote, etc.), et non un lot de transactions. Ce choix simplifie la structure et fait correspondre directement chaque ligne de la table `blockchain` en base à un bloc en mémoire, sans logique d'agrégation supplémentaire.

**Sécurité et prévisibilité mémoire**

> Le typage statique des tableaux de caractères (`char hash[65]`, `char pseudo[33]`, `char data[1024]`) a été choisi pour aligner la mémoire sur la taille exacte d'une empreinte SHA-256 (64 caractères hexadécimaux + terminateur nul), pour borner la taille du pseudo (32 octets maximum, non vide) et pour borner le volume des données embarquées. Cette approche prévient la fragmentation mémoire en C et rend le poids des paquets réseau parfaitement prévisible.

**Dimensionnement du champ `data`**

> La taille de 1024 octets découle de limites explicites sur les champs saisis par les clients, exprimées en octets UTF-8 et vérifiées par le Parser avant tout traitement : pseudo 32, `ville` 60, `pays` 60, `description` 300 et `image_url` 200 octets. Le bloc le plus volumineux est `CREATE_CARTE` : ses champs occupent au plus 652 octets (auteur compris) et sa structure JSON (clés, accolades, guillemets, identifiant) environ 125 octets, soit au plus 775 octets dans le cas nominal. Il reste une marge d'environ 250 octets pour l'échappement JSON. Les caractères de contrôle sont refusés ; seuls `"` et `\` sont échappés (2 octets au lieu de 1) et les caractères non ASCII sont conservés tels quels, sans échappement `\uXXXX`. Dans le pire cas théorique (champs composés uniquement de guillemets), le JSON dépasserait 1024 octets : le serveur sérialise donc `data`, contrôle sa longueur avant de miner le bloc et refuse la demande si elle ne tient pas (erreur 400, « Champ trop long »). Les autres actions (recommandation, vote, etc.) ne transportent que l'auteur et des identifiants et restent très en deçà de cette limite.

## 4. Modèle de la base de données

```mermaid
    erDiagram
        BLOCKCHAIN {
            int index PK
            bigint timestamp "epoch en ms"
            text data "JSON tel que haché, auteur compris"
            string prev_hash
            bigint nonce
            string hash "UNIQUE"
        }

        UTILISATEUR {
            string pseudo PK
            int bloc_inscription FK
        }

        COMPTE {
            string pseudo PK, FK
            string hash_mdp
            string sel
        }

        CARTE {
            int id_carte PK
            string creator FK
            string owner FK
            statut_carte statut
            boolean authentifiee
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
            statut_battle statut
            int gagnant FK "nullable"
            bigint fin_prevue "epoch en ms"
            int bloc_debut FK
            int bloc_resultat FK "nullable"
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
            string ancien_owner FK
        }

        AUTHENTIFICATION {
            int id_carte PK, FK
            string pseudo FK
            int bloc FK
            boolean valide
        }

        RECOMMANDATION {
            int bloc_creation PK, FK
            string pseudo PK, FK
            int id_carte PK, FK
            origine_reco origine
            boolean active
            int bloc_fin FK "nullable"
            motif_fin motif_fin "nullable"
        }

        VOTE {
            int id_battle PK, FK
            string pseudo PK, FK
            int id_carte FK
            int bloc FK
        }

        %% Relations UTILISATEUR
        BLOCKCHAIN ||--o| UTILISATEUR : "inscrit au (bloc_inscription)"
        UTILISATEUR ||--o| COMPTE : "s'identifie avec"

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
        BLOCKCHAIN ||--o| REVENDICATION : "validée au (bloc)"

        %% Relations AUTHENTIFICATION
        UTILISATEUR ||--o{ AUTHENTIFICATION : "effectue"
        CARTE ||--o| AUTHENTIFICATION : "concerne"
        BLOCKCHAIN ||--o{ AUTHENTIFICATION : "validée au (bloc)"

        %% Relations RECOMMANDATION
        UTILISATEUR ||--o{ RECOMMANDATION : "recommande"
        CARTE ||--o{ RECOMMANDATION : "est recommandée"
        BLOCKCHAIN ||--o{ RECOMMANDATION : "débute au (bloc_creation)"
        BLOCKCHAIN |o--o{ RECOMMANDATION : "prend fin au (bloc_fin)"

        %% Relations VOTE
        BATTLE ||--o{ VOTE : "reçoit"
        UTILISATEUR ||--o{ VOTE : "soumet"
        CARTE ||--o{ VOTE : "en faveur de (id_carte)"
        BLOCKCHAIN ||--o{ VOTE : "enregistré au (bloc)"
```

### Schéma relationnel

**BLOCKCHAIN** (<u>index</u>, timestamp, data, prev_hash, nonce, hash)
- `timestamp` et `nonce` : `BIGINT`. Le timestamp est stocké en millisecondes depuis l'epoch, valeur identique à celle du `int64_t` C, sans conversion (un type `TIMESTAMP` modifierait la valeur relue et fausserait le hash)
- `data` : `TEXT`, et non `JSONB`, car `JSONB` normalise les espaces et l'ordre des clés, ce qui changerait la chaîne hachée. L'auteur de l'action est contenu dans `data` (section 5.2) : la table n'a donc pas de colonne `author` et ne dépend d'aucune autre table, ce qui la rend autosuffisante
- `UNIQUE(hash)`

**UTILISATEUR** (<u>pseudo</u>, #bloc_inscription)
- `#bloc_inscription` référence `BLOCKCHAIN.index` (bloc `INSCRIPTION`)
- `pseudo` : 32 octets maximum, non vide

**COMPTE** (<u>#pseudo</u>, hash_mdp, sel)
- `#pseudo` référence `UTILISATEUR.pseudo`
- `hash_mdp` : SHA-256 du sel concaténé au mot de passe, en 64 caractères hexadécimaux ; `sel` : valeur aléatoire générée par le serveur à l'inscription

**CARTE** (<u>id_carte</u>, #creator, #owner, statut, authentifiee, image_url, ville, pays, description, nb_recommandations, #bloc_creation)
- `#creator` référence `UTILISATEUR.pseudo`
- `#owner` référence `UTILISATEUR.pseudo`
- `#bloc_creation` référence `BLOCKCHAIN.index`
- `statut` ∈ statut_carte
- `authentifiee` : badge « Vérifié », `false` à la création
- `image_url` : TEXT nullable, URL `http(s)` de 200 caractères maximum (`CHECK (char_length(image_url) <= 200)`), validée par le serveur ; immuable après création, comme `ville`, `pays` et `description` (contrairement à `owner`, `statut`, `authentifiee` et `nb_recommandations`, qui évoluent avec les actions)

**BATTLE** (<u>id_battle</u>, #createur_battle, #carte_a, #carte_b, votes_a, votes_b, statut, #gagnant, fin_prevue, #bloc_debut, #bloc_resultat)
- `#createur_battle` référence `UTILISATEUR.pseudo`
- `#carte_a` référence `CARTE.id_carte`
- `#carte_b` référence `CARTE.id_carte`
- `#gagnant` référence `CARTE.id_carte` (nullable)
- `#bloc_debut` référence `BLOCKCHAIN.index`
- `#bloc_resultat` référence `BLOCKCHAIN.index` (nullable)
- `statut` ∈ statut_battle
- `fin_prevue` : `BIGINT` en millisecondes depuis l'epoch, comme dans le bloc `LANCER_BATTLE`
- `CHECK (carte_a <> carte_b)`

**LEGITIMATION** (<u>#pseudo, #id_carte</u>, #bloc)
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#id_carte` référence `CARTE.id_carte`
- `#bloc` référence `BLOCKCHAIN.index`
- La clé interdit une seconde légitimation du même utilisateur pour la même carte (refus 409)

**REVENDICATION** (<u>#bloc</u>, #pseudo, #id_carte, #ancien_owner)
- `#bloc` référence `BLOCKCHAIN.index`
- `#pseudo` et `#ancien_owner` référencent `UTILISATEUR.pseudo`
- `#id_carte` référence `CARTE.id_carte`
- La clé est le bloc : une carte peut être revendiquée plusieurs fois au fil du temps (A, puis B, puis à nouveau A), chaque revendication formant une ligne d'historique

**AUTHENTIFICATION** (<u>#id_carte</u>, #pseudo, #bloc, valide)
- `#id_carte` référence `CARTE.id_carte`
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#bloc` référence `BLOCKCHAIN.index`
- Une carte n'est authentifiée qu'une fois (refus 409 ensuite) ; `valide` passe à `false` si la carte perd une battle

**RECOMMANDATION** (<u>#bloc_creation, #pseudo, #id_carte</u>, origine, active, #bloc_fin, motif_fin)
- `#bloc_creation` et `#bloc_fin` référencent `BLOCKCHAIN.index` (`bloc_fin` nullable)
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#id_carte` référence `CARTE.id_carte`
- `origine` ∈ origine_reco ; `motif_fin` ∈ motif_fin (nullable tant que la recommandation est active)
- Index unique partiel `UNIQUE (pseudo, id_carte) WHERE active` : un utilisateur a au plus une recommandation active par carte, mais peut en avoir plusieurs inactives. Une recommandation répudiée puis redonnée crée donc une nouvelle ligne, sans collision avec l'ancienne qui reste dans l'historique

**VOTE** (<u>#id_battle, #pseudo</u>, #id_carte, #bloc)
- `#id_battle` référence `BATTLE.id_battle`
- `#pseudo` référence `UTILISATEUR.pseudo`
- `#id_carte` référence `CARTE.id_carte`
- `#bloc` référence `BLOCKCHAIN.index`
- `UNIQUE(id_battle, pseudo)`
- `id_carte` doit valoir `BATTLE.carte_a` ou `BATTLE.carte_b` de la battle `id_battle`

---

### Domaines (énumérations)

- **statut_carte** = {active, inactive, archivee}
- **statut_battle** = {en_cours, terminee}
- **origine_reco** = {directe, transfert}
- **motif_fin** = {repudiation, transfert}

### Cohérence entre la blockchain et l'état courant

La table `blockchain` est la référence. Les tables `utilisateur`, `carte`, `recommandation`, `battle`, `vote`, `legitimation`, `revendication` et `authentification` sont des données dérivées : chacune de leurs lignes résulte de l'application d'un ou plusieurs blocs, selon la colonne « effet sur la BDD » du tableau de la section 5.2. Chaque fonction d'application est écrite une seule fois et sert à la fois en fonctionnement normal et lors d'une reconstruction, ce qui garantit que les deux produisent le même état.

* **Écriture atomique :** pour chaque action validée, l'insertion du bloc et la mise à jour de l'état courant sont exécutées dans une même transaction (`BEGIN` ... `COMMIT`), par un seul appel au Module Persistance (section 2.1). En cas d'échec, un `ROLLBACK` annule l'ensemble : la base ne contient jamais un bloc sans ses effets, ni des effets sans leur bloc.
* **Contrôle :** au démarrage et sur la commande `verify`, le serveur vérifie la chaîne, puis compare les tables dérivées à l'état reconstruit en RAM (section 5.4).
* **Reconstruction :** en cas de perte ou d'incohérence, les tables dérivées sont vidées puis reconstruites en rejouant les blocs dans l'ordre, dans une seule transaction (commande `rebuild`, ou automatiquement au démarrage). En cas de désaccord entre la blockchain et l'état courant, la blockchain fait toujours foi.

**La table `compte`, hors de la blockchain**

> Le sujet ne demande pas de comptes protégés par mot de passe : c'est une extension du groupe. Elle empêche qu'un client se connecte sous le pseudo d'un autre et agisse en son nom, alors que l'auteur de chaque action est inscrit de façon définitive dans la blockchain. L'existence d'un utilisateur, elle, est tracée par un bloc `INSCRIPTION` : la table `utilisateur` est donc reconstructible, et toutes les références à un pseudo dans les tables dérivées le sont aussi. En revanche, l'empreinte du mot de passe n'est jamais placée dans la blockchain, car celle-ci ne peut être ni modifiée ni effacée : un changement de mot de passe deviendrait impossible et l'empreinte resterait exposée indéfiniment. La table `compte` n'est donc pas reconstruite. Si elle était perdue, les pseudos existeraient toujours et les mots de passe seraient réinitialisés par une procédure d'administration sur la console du serveur, hors protocole client.

## 5. Structure de la blockchain : format des blocs et du champ `data`

### 5.1 Enveloppe d'un bloc

```
BLOCK = {
  index       // position dans la chaîne (0 = genesis)
  timestamp   // horodatage à la création du bloc, en ms depuis l'epoch
  data        // voir 5.2 ci-dessous, contient l'auteur de l'action
  prev_hash   // hash du bloc précédent, "0"*64 pour le genesis
  nonce
  hash        // SHA-256, voir 5.3
}
```

Cette structure logique correspond directement à la structure C `Bloc` décrite en section 3 (`char data[1024]` contenant la sérialisation JSON du champ `data` ci-dessous) et à la table `blockchain` de la section 4.

### 5.2 Format du champ `data`

Chaque bloc encode une action unique sous une forme homogène, quelle que soit sa nature :

```json
{
  "fonction": "NOM_FONCTION",
  "author": "UTILISATEUR.pseudo",
  "contenu": { ... spécifique à la fonction ... }
}
```

`author` vaut `null` pour les blocs produits par le serveur lui-même (genesis et résultats de battle émis par le timer). Le serveur sérialise toujours les clés dans cet ordre, sans espace superflu.

| # | fonction | author | contenu | effet sur la BDD (et sur l'état en RAM) |
|---|---|---|---|---|
| 0 | `GENESIS` | `null` | `{}` | rien |
| 1 | `INSCRIPTION` | nouvel utilisateur | `{}` | `INSERT UTILISATEUR(pseudo=author, bloc_inscription=index)`. En fonctionnement normal, la ligne `COMPTE` est écrite dans la même transaction ; elle n'est jamais rejouée lors d'une reconstruction |
| 2 | `CREATE_CARTE` | créateur | `{id_carte, ville, pays, description, image_url}` | `INSERT CARTE(id_carte, creator=author, owner=author, statut='active', authentifiee=false, nb_recommandations=0, bloc_creation=index, ...)` |
| 3 | `RECOMMANDER` | recommandeur | `{id_carte}` | `INSERT RECOMMANDATION(bloc_creation=index, pseudo=author, id_carte, origine='directe', active=true)`, puis `CARTE.nb_recommandations += 1` |
| 4 | `REPUDIER` | recommandeur | `{id_carte}` | `UPDATE RECOMMANDATION SET active=false, bloc_fin=index, motif_fin='repudiation' WHERE pseudo=author AND id_carte=... AND active`, puis `nb_recommandations -= 1` |
| 5 | `LANCER_BATTLE` | initiateur | `{id_battle, carte_a, carte_b, fin_prevue}` | `INSERT BATTLE(id_battle, createur_battle=author, carte_a, carte_b, votes_a=0, votes_b=0, statut='en_cours', fin_prevue, bloc_debut=index)` |
| 6 | `VOTER_BATTLE` | votant | `{id_battle, id_carte}` | `INSERT VOTE(id_battle, pseudo=author, id_carte, bloc=index)`, puis incrémente `votes_a` ou `votes_b` |
| 7 | `RESULTAT_BATTLE` | `null` (timer serveur) | `{id_battle, votes_a, votes_b, gagnant}` (gagnant = id_carte ou `null` si égalité) | `UPDATE BATTLE SET statut='terminee', gagnant=..., bloc_resultat=index`. Si gagnant non null : transfert des recommandations vers la gagnante (voir ci-dessous), puis pour la perdante `statut='archivee'`, `nb_recommandations=0`, `authentifiee=false` et `AUTHENTIFICATION.valide=false` |
| 8 | `LEGITIMATION` | demandeur | `{id_carte}` | `INSERT LEGITIMATION(pseudo=author, id_carte, bloc=index)` (acceptation automatique, un seul bloc suffit) |
| 9 | `REVENDICATION` | revendiquant (doit être légitimé) | `{id_carte, ancien_owner}` | `INSERT REVENDICATION(bloc=index, pseudo=author, id_carte, ancien_owner)`, puis `UPDATE CARTE SET owner=author` |
| 10 | `AUTHENTIFICATION` | légitimé | `{id_carte}` | `INSERT AUTHENTIFICATION(id_carte, pseudo=author, bloc=index, valide=true)`, puis `CARTE.authentifiee=true` |
| 11 | `DESACTIVER_CARTE` | propriétaire ou légitimé | `{id_carte}` | `UPDATE CARTE SET statut='inactive'` |
| 12 | `REACTIVER_CARTE` | propriétaire ou légitimé | `{id_carte}` | `UPDATE CARTE SET statut='active'` |

**Transfert des recommandations après une battle (cas d'utilisation 17)**

> Lors d'un bloc `RESULTAT_BATTLE` avec un gagnant, chaque recommandation active de la carte perdante est traitée dans l'ordre alphabétique des pseudos, pour que le rejeu soit déterministe. Elle est d'abord close (`active=false`, `bloc_fin=index`, `motif_fin='transfert'`). Ensuite, si son auteur n'a pas déjà une recommandation active sur la carte gagnante, une nouvelle ligne est créée sur la gagnante (`bloc_creation=index`, `origine='transfert'`, `active=true`) et `nb_recommandations` de la gagnante augmente de 1. Si l'auteur recommandait déjà les deux cartes, son soutien n'est compté qu'une fois : aucune ligne n'est ajoutée, ce qui évite à la fois la collision avec l'index unique `(pseudo, id_carte) WHERE active` et un double comptage. Une recommandation transférée se comporte ensuite comme une recommandation directe : son auteur peut la répudier.

**Carte perdante et carte gagnante après une battle**

> La carte perdante passe au statut définitif `archivee`. Elle reste visible (consultation, historique, battles passées), et tous ses blocs restent dans la blockchain. Elle ne peut plus être recommandée, engagée dans une battle, légitimée, revendiquée, authentifiée ni réactivée (refus 422). Son badge d'authentification est retiré ; ses légitimations et revendications passées restent dans l'historique mais ne donnent plus aucun droit sur elle. La carte gagnante reste active, conserve son propriétaire, ses légitimations et son authentification, et voit sa valeur augmenter des recommandations transférées. En cas d'égalité, aucune carte n'est modifiée.

**Inactivation et réactivation (cas d'utilisation 21)**

> Le propriétaire de la carte ou un utilisateur légitimé pour elle peut la rendre inactive (`DESACTIVER_CARTE`), si elle est active et engagée dans aucune battle en cours (sinon refus 422). Une carte inactive ne peut plus être recommandée ni engagée dans une battle ; ses recommandations actives sont conservées et continuent de compter dans sa valeur, et leurs auteurs peuvent les répudier. Les mêmes utilisateurs peuvent la réactiver (`REACTIVER_CARTE`). Le statut `inactive` est donc réversible, contrairement à `archivee`.

**Légitimation, revendication et authentification**

> Ces trois actions sont acceptées automatiquement dès que leurs conditions sont remplies, conformément aux choix du groupe : il n'existe pas d'état intermédiaire « en attente », d'où l'absence de colonne de statut dans leurs tables. La « transaction » de revendication est le contrôle effectué par le serveur avant le transfert de propriété : le demandeur doit être légitimé pour la carte, ne pas en être déjà propriétaire, et la carte ne doit pas être archivée. Si ces modalités ne sont pas remplies, la demande est refusée (`ERROR|403` ou `ERROR|422`), le propriétaire ne change pas et aucun bloc n'est créé, puisqu'un refus n'est pas une action validée (cas d'utilisation 8).

### 5.3 Calcul du hash et représentation des champs

Pour que le hash calculé en RAM soit identique après un aller-retour par la base et un redémarrage, la chaîne hachée et le format de chaque champ sont fixés.

* **Chaîne hachée :** concaténation, dans cet ordre et séparée par `|`, de `index|timestamp|data|prev_hash|nonce`. Ce sont exactement les champs imposés par le sujet ; le pointeur `suivant` en est exclu. La découpe est sans ambiguïté même si `data` contenait un `|`, car tous les autres champs ont un format fixe (décimal ou 64 caractères hexadécimaux).
* **Format des champs :** `index`, `timestamp` (millisecondes depuis l'epoch) et `nonce` en décimal ; `data` tel que stocké, octet pour octet, sans reformatage ; `prev_hash` en 64 caractères hexadécimaux minuscules (`"0"` répété 64 fois pour le genesis).
* **Auteur :** il fait partie des données de l'action client et figure donc dans `data`. Il est ainsi couvert par le hash : réattribuer une action à un autre utilisateur modifie `data` et invalide le bloc. Les blocs sans auteur portent `"author":null` dans le JSON, ce qui évite toute valeur particulière dans une structure C.
* **Résultat :** SHA-256 (fonction `SHA256` d'OpenSSL) en 64 caractères hexadécimaux minuscules, qui doit commencer par `difficulte` zéros, soit `0000`.
* **Types en base :** `timestamp` et `nonce` en `BIGINT`, `data` en `TEXT` (voir section 4).

### 5.4 Vérification de la cohérence

La vérification est une action minimale du sujet (cas d'utilisation 26). Elle est assurée par la fonction `chain_verify()` du Module Blockchain, qui parcourt une chaîne et renvoie l'index du premier bloc invalide et la nature de l'anomalie, ou un succès. Cette fonction ne fait ni réseau ni SQL, ce qui la rend directement testable.

| Contrôle | Règle vérifiée | Anomalie détectée |
|---|---|---|
| Genesis | bloc 0 avec `prev_hash` égal à 64 zéros | chaîne tronquée ou remplacée |
| Continuité | `index` du bloc n égal à n | bloc supprimé ou inséré |
| Hash | hash recalculé selon la section 5.3 égal au `hash` stocké | **donnée modifiée frauduleusement** (`data`, `timestamp`, `nonce`...) |
| Chaînage | `prev_hash` égal au `hash` du bloc précédent | bloc remplacé avec un hash recalculé |
| Preuve de travail | `hash` commençant par `difficulte` zéros | bloc forgé sans minage |

**Déclenchement**

* **Au démarrage :** sur la chaîne chargée depuis PostgreSQL, avant toute restauration (section 6.1).
* **À la demande :** par la commande `verify` sur la console du serveur. Le serveur relit alors la table `blockchain` dans une chaîne temporaire, la vérifie, puis la compare bloc par bloc à la chaîne en RAM. Relire la base est nécessaire pour la démonstration : une modification faite avec pgAdmin pendant que le serveur tourne ne touche pas la RAM et ne serait pas visible autrement.

**Données dérivées**

> Après la chaîne, `verify` compare les tables dérivées à l'état reconstruit en RAM (cartes, propriétaires, statuts, valeurs, recommandations actives, battles). Une modification directe d'une table dérivée, par exemple un `nb_recommandations` gonflé, est donc signalée elle aussi. La commande `rebuild` reconstruit alors ces tables depuis la chaîne. La vérification n'est pas accessible aux clients : elle ne relève pas des actions d'un utilisateur et révélerait des détails internes.

**Test d'altération**

> Le test demandé par le sujet construit une chaîne de quelques blocs, vérifie qu'elle est valide, modifie un caractère du `data` d'un bloc, puis vérifie que `chain_verify()` signale un hash invalide sur ce bloc précis.

## 6. Cycle de vie du serveur : démarrage, restauration et arrêt

### 6.1 Démarrage et restauration du contexte

```mermaid
flowchart TD
    A[Lecture de la configuration<br>IP, port, connexion PostgreSQL] --> B{Connexion<br>PostgreSQL ?}
    B -->|Échec| G[Mode sans persistance<br>nouvelle chaîne : genesis en RAM]
    B -->|Succès| C{Table blockchain<br>vide ?}
    C -->|Oui| D[Minage du genesis<br>et enregistrement en base]
    C -->|Non| E[Chargement des blocs<br>ORDER BY index]
    E --> F{chain_verify}
    F -->|Invalide| X[Message : bloc et anomalie<br>arrêt, code de sortie 2]
    F -->|Valide| H[Rejeu des blocs<br>sur l'état en RAM]
    D --> H
    G --> H
    H --> I{Tables dérivées<br>conformes ?}
    I -->|Non| J[Reconstruction des tables<br>depuis la chaîne]
    I -->|Oui ou sans BDD| K[Lancement des threads<br>console et timer]
    J --> K
    K --> L[Ouverture de la socket d'écoute<br>boucle accept]
```

Le démarrage suit les cas UC01, UC02 et UC18 :

1. **Configuration :** lecture de l'adresse IP, du port d'écoute et des paramètres de connexion PostgreSQL, initialisation des verrous.
2. **Recherche de la sauvegarde :** connexion à PostgreSQL. Si la table `blockchain` est vide, le serveur mine le bloc genesis et l'enregistre. Sinon, il charge les blocs dans l'ordre des index et reconstruit la liste chaînée.
3. **Vérification :** `chain_verify()` contrôle la chaîne chargée (section 5.4). Si elle est invalide, le serveur affiche l'index et la nature de l'anomalie, puis s'arrête avec le code 2 : restaurer un contexte à partir d'une chaîne falsifiée propagerait la fraude. L'équipe décide alors de la suite.
4. **Restauration :** les blocs sont rejoués dans l'ordre sur un état vide, avec les règles de la section 5.2. On obtient les cartes actives, inactives et archivées, les propriétaires courants, les recommandations actives et répudiées, les valeurs, les battles, les légitimations, revendications et authentifications.
5. **Contrôle de l'état persisté :** les tables dérivées sont comparées à l'état en RAM ; en cas d'écart, elles sont reconstruites depuis la chaîne, qui fait foi.
6. **Reprise des battles :** le thread timer démarre et traite aussitôt, selon les règles de UC13, les battles dont la fin prévue est passée pendant l'arrêt du serveur. Les autres reprennent avec leur temps restant.
7. **Ouverture aux clients :** création de la socket d'écoute et entrée dans la boucle `accept()`. Si la socket ne peut pas être ouverte (port déjà utilisé), le serveur affiche l'erreur et s'arrête sans démarrer (UC01).

**Contexte d'un utilisateur connecté (UC06)**

> Après un `LOGIN` accepté, la requête `GET_CONTEXT` renvoie le contexte de l'utilisateur : cartes créées et possédées, recommandations données et reçues, battles en cours ou terminées, légitimations, revendications et authentifications associées. Le serveur l'extrait de l'état en RAM en filtrant sur le pseudo, sous `state_lock` en lecture. Cet état étant exactement le résultat du parcours de la blockchain, le contexte est identique à celui qu'on obtiendrait en la reparcourant à chaque connexion, sans en avoir le coût. Un utilisateur sans aucune donnée reçoit un contexte vide.

### 6.2 Base de données indisponible

* **Au démarrage :** conformément au cas d'utilisation 2, le serveur considère qu'aucune sauvegarde n'existe. Il crée une nouvelle chaîne avec un genesis en RAM et fonctionne en **mode sans persistance** pour toute la session, ce que la console signale clairement. Il ne tente pas de se reconnecter en cours de session : cette chaîne neuve ne pourrait pas être fusionnée avec une chaîne déjà sauvegardée (deux genesis différents). Les comptes créés pendant la session n'existent qu'en RAM.
* **En cours de session :** si la transaction d'un bloc échoue (`COMMIT` impossible, connexion perdue), le serveur exécute `ROLLBACK`. L'action, déjà validée et minée, reste acceptée : le bloc est ajouté à la chaîne et à l'état en RAM, puis placé dans une file de blocs en attente (avec, pour une inscription, la ligne `COMPTE`). À chaque écriture suivante, et toutes les dix secondes depuis le thread timer, le serveur tente de rétablir la connexion (`PQreset`) et écrit d'abord les blocs en attente, dans l'ordre, chacun avec ses effets. La base reste ainsi un préfixe exact de la chaîne en RAM.
* **À l'arrêt :** une dernière tentative d'écriture des blocs en attente est faite (section 6.3, étape 5). Les blocs qui n'ont pu être écrits sont signalés sur la console.

### 6.3 Arrêt propre du serveur

Le cahier des charges (§6, cas d'utilisation 10 et 27 du sujet, repris par UC04) exige « un moyen d'arrêter le serveur et de libérer les ressources utilisées ». La démonstration de la Phase 4 en dépend (« arrêt du serveur », puis « redémarrage à chaud » et restauration du contexte). Cette section décrit le déclencheur de l'arrêt et la séquence de libération des ressources.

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
    Main->>BDD: écriture des blocs en attente, PQfinish
    Main->>Main: libération blockchain, état, mutex, sockets
    Main-->>Admin: code de sortie 0
```

#### Déclenchement

L'arrêt peut être demandé de deux façons, qui aboutissent au même traitement :

* **Signal système :** le serveur intercepte `SIGINT` (Ctrl+C) et `SIGTERM` avec `sigaction()`. Le gestionnaire de signal se limite à positionner un drapeau global `volatile sig_atomic_t shutdown_requested`, car seules des opérations très restreintes sont autorisées dans un gestionnaire de signal (pas de `free`, de `printf` ni d'appel à libpq).
* **Commande d'administration :** le thread console lit l'entrée standard du serveur. La commande `stop` positionne le même drapeau. Elle est accessible uniquement depuis la console du serveur, jamais par les sockets clients : aucun client ne peut donc arrêter la plateforme.

La boucle `accept()` du thread principal utilise un délai d'attente (`poll()` avec timeout d'une seconde) afin de tester régulièrement le drapeau au lieu de rester bloquée indéfiniment.

#### Séquence de libération des ressources

Une fois le drapeau levé, le thread principal exécute les étapes suivantes, dans cet ordre :

1. **Arrêt des nouvelles connexions :** fermeture de la socket d'écoute (`close()`), ce qui libère le port 8000.
2. **Prévenir les clients :** envoi du message `SERVER_SHUTDOWN` à chaque client connecté (voir `docs/socket.md`), pour que l'interface JavaFX affiche l'arrêt au lieu d'une erreur de connexion.
3. **Terminer les threads clients :** chaque thread termine la requête en cours (y compris un minage déjà lancé, pour ne pas perdre une action validée), refuse les nouvelles requêtes, ferme sa socket puis se termine. Le thread principal attend leur fin avec `pthread_join()`.
4. **Arrêter les threads timer et console :** les battles encore ouvertes ne sont pas résolues de force. Leur bloc `LANCER_BATTLE` est déjà dans la blockchain et leur statut `en_cours` est restauré au redémarrage (section 6.1, étape 6).
5. **Finaliser la base de données :** les blocs en attente d'écriture (section 6.2) sont enregistrés si la base répond, puis la connexion est fermée avec `PQfinish()`.
6. **Libérer la mémoire :** parcours de la liste chaînée de la blockchain pour libérer chaque `Bloc`, libération des tableaux de l'état en RAM et de la table des clients connectés, puis destruction des verrous (`pthread_mutex_destroy`, `pthread_rwlock_destroy`).
7. **Sortie du processus** avec le code `0`.

#### Garanties

> Toute action acceptée avant l'arrêt a été inscrite dans un bloc, puis sauvegardée en base si celle-ci était disponible (UC17). L'arrêt n'introduit donc aucune perte de données : le redémarrage à chaud recharge la blockchain depuis PostgreSQL et reconstruit le contexte (UC02 et UC18). Une vérification de la mémoire avec `valgrind --leak-check=full` après un arrêt permet de contrôler l'absence de fuite.

## 7. Protocole applicatif côté serveur

Le protocole est décrit en détail dans `socket.md` (dictionnaire des messages, format des erreurs). Cette section précise comment le serveur le met en œuvre. Le côté client est décrit dans `client.md`.

### 7.1 Traitement d'une requête

Chaque client est servi par son propre thread, qui répète les étapes suivantes :

1. **Réception :** le Module Réseau lit une requête sur la socket du client.
2. **Décodage :** le Parser découpe la chaîne sur `|`. Il identifie la commande dans une table des commandes connues (nom et nombre d'arguments attendus), puis contrôle les arguments : identifiants numériques, longueurs maximales des champs (section 3), absence de caractères de contrôle. Une commande inconnue ou un argument invalide est refusé par `ERROR|400|...`, sans appeler le Contrôleur. Comme `|` est le séparateur, un champ qui en contient un produit un nombre d'arguments incorrect et est refusé de la même façon.
3. **Règles métier :** le Contrôleur prend `chain_mutex` et applique les règles de `regles-metier.md` à l'état en RAM. En cas de refus, il relâche le verrou, le serveur répond `ERROR|<code>|<message>` et aucun bloc n'est créé.
4. **Inscription :** si l'action est valide, le Contrôleur construit le champ `data` (`fonction`, `author` égal au pseudo du client, `contenu` ; section 5.2), mine le bloc, l'enregistre en base avec ses effets dans une transaction unique, l'ajoute à la chaîne en RAM et l'applique à l'état (section 2.1), puis relâche `chain_mutex`.
5. **Réponse :** le Parser encode la réponse `OK_*` correspondante, que le Module Réseau envoie au client, puis les messages poussés sont diffusés aux autres clients (section 2.2).

Les requêtes de consultation (`GET_CONTEXT`, `LIST_CARDS`, `LIST_USERS`) sautent les étapes 3 et 4 : elles lisent l'état en RAM sous `state_lock` en lecture, sans créer de bloc.

### 7.2 Correspondance entre commandes et blocs

| Commande client | `fonction` du bloc (section 5.2) | Réponse |
|---|---|---|
| `LOGIN` | `INSCRIPTION` si le pseudo est nouveau, sinon aucun bloc (identification de la connexion, UC05) | `OK_LOGIN` |
| `GET_CONTEXT`, `LIST_CARDS`, `LIST_USERS` | aucun bloc (consultation) | suite de messages d'état |
| `CREATE_CARD` | `CREATE_CARTE` | `OK_CARD` |
| `RECOMMEND` | `RECOMMANDER` | `OK_RECOMMEND` |
| `REPUDIATE` | `REPUDIER` | `OK_REPUDIATE` |
| `START_BATTLE` | `LANCER_BATTLE` | `OK_BATTLE` |
| `VOTE_BATTLE` | `VOTER_BATTLE` | `OK_VOTE` |
| `LEGITIMATE` | `LEGITIMATION` | `OK_LEGITIMATE` |
| `CLAIM` | `REVENDICATION` | `OK_CLAIM` |
| `AUTHENTICATE` | `AUTHENTIFICATION` | `OK_AUTHENTICATE` |
| *(aucune : timer du serveur)* | `RESULTAT_BATTLE` | *(aucune, le résultat est poussé par un message `BATTLE`)* |

**Inscription au premier `LOGIN`**

> `LOGIN|pseudo` est la seule commande d'identification : il n'existe ni `REGISTER`, ni mot de passe. Le Parser contrôle le pseudo (non vide, 32 octets au plus, sans caractère de contrôle ; sinon 400). Le Contrôleur refuse ensuite la connexion si ce pseudo est déjà connecté (409). Si le pseudo est inconnu, il prend `chain_mutex`, mine un bloc `INSCRIPTION` et l'enregistre comme toute action validée avant de répondre `OK_LOGIN` ; si le pseudo est connu, aucun bloc n'est créé. Dans les deux cas, le client enchaîne avec `GET_CONTEXT` (UC06).

Deux messages ne suivent pas le schéma requête puis réponse : `ERROR|<code>|<message>` répond à toute requête refusée, et `SERVER_SHUTDOWN` est émis spontanément par le serveur lors de son arrêt (section 6.3). Les messages d'état poussés (`CARD`, `REC`, `BATTLE`, `USER`, `ACTION`) sont décrits dans `client.md`.

### 7.3 Représentation des erreurs et des refus

Côté serveur, chaque fonction du Parser et du Contrôleur renvoie une structure `Resultat { int code; char message[128]; }`, où le code `0` signifie un succès. Aucune de ces fonctions n'écrit sur la socket : seul le thread client transforme un résultat non nul en `ERROR|<code>|<message>`. Les refus sont donc produits à un seul endroit et testables sans réseau, en vérifiant le code renvoyé.

| Code | Émetteur | Signification |
|---|---|---|
| 400 | Parser | Syntaxe invalide, commande inconnue, argument manquant ou trop long |
| 403 | Contrôleur | Droits insuffisants : non légitimé pour la carte, recommandation de sa propre carte, vote d'un créateur de l'une des deux cartes de la battle, requête avant `LOGIN` |
| 404 | Contrôleur | Carte, battle ou utilisateur introuvable |
| 408 | Réseau | Connexion expirée : aucun `LOGIN` reçu dans le délai imparti |
| 409 | Contrôleur | Conflit avec l'état : déjà recommandée, aucune recommandation à répudier, vote déjà enregistré, déjà légitimé, déjà authentifiée, déjà propriétaire, pseudo déjà connecté |
| 410 | Contrôleur | Utilisateur indisponible : action nécessitant l'intervention d'un utilisateur déconnecté (UC17) |
| 422 | Contrôleur | Action impossible dans l'état de l'objet : carte archivée, carte déjà engagée dans une battle, deux cartes identiques, battle terminée ou vote hors délai, vote pour une carte hors de la battle |
| 503 | Réseau | Serveur complet ou en cours d'arrêt |
| 500 | Serveur | Erreur interne inattendue (échec d'allocation par exemple) |

**Délai de connexion (408) :** un client qui ne s'identifie pas par `LOGIN` dans le délai fixé par la constante `LOGIN_TIMEOUT_S` (30 secondes) reçoit `ERROR|408|Connexion expirée` et sa connexion est fermée, ce qui libère sa place (UC05).

Un refus intervient toujours avant le minage : l'état en RAM, la chaîne et la base restent inchangés, aucun bloc n'est créé et aucun message n'est poussé aux autres clients. La liste détaillée des cas et de leurs messages figure dans `regles-metier.md` §12.

## 8. Arborescence (des changements pourront être effectués selon l'évolution du projet)

    SAE301/
    ├── README.md                          # vue d'ensemble + sommaire renvoyant vers docs/
    │
    ├── docs/
    │   ├── architecture.md                # archi serveur, concurrence, schéma BDD, blockchain, cycle de vie
    │   ├── client.md                      # modèle client JavaFX (MVC)
    │   ├── socket.md                      # protocole applicatif, format des messages, erreurs (§5.4)
    │   ├── roles.md                       # répartition des rôles (ajouté)
    │   ├── regles-metier.md               # règles métier, points ouverts du §13 (ajouté)
    │   ├── diagrammes-sequence.md         # diagrammes de séquence (encore manquant, à faire)
    │   └── Charte_Graphique/
    │       └── ...                        # images, maquettes, palette de couleurs
    │
    ├── server/                            # (phase 2 - code C, vide pour l'instant)
    │   ├── src/
    │   │   ├── main.c                     # démarrage, threads principal, console et timer
    │   │   ├── network/                   # sockets, threads clients, diffusion
    │   │   ├── protocol/                  # Parser : décodage et encodage des messages
    │   │   ├── blockchain/                # bloc, chaînage, SHA-256, preuve de travail, vérification
    │   │   ├── state/                     # état courant en RAM et fonctions d'application des blocs
    │   │   ├── db/                        # interface PostgreSQL (libpq)
    │   │   └── business/                  # Contrôleur : règles métier (cartes, battles, légitimations...)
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