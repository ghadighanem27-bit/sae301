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

* **Client JavaFX :** Application desktop s'exécutant sur le poste de l'utilisateur. Elle communique via des Sockets TCP (Port 8000) avec le serveur.
* **Serveur C (VM Azure) :** Processus principal qui traite la logique métier, la blockchain en RAM et la gestion des connexions clients.
* **Base de données PostgreSQL :** Assure la persistance des données sur le port 5432 via la bibliothèque `libpq`.
* **pgAdmin 4 :** Interface d'administration Web déployée dans un conteneur Docker pour la gestion du SGBD.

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

* **Module Réseau :** Gère la connexion socket avec le client (écoute, réception et émission des paquets).
* **Module Parsing / Protocole :** Décode le texte ou les données reçues depuis le client en commandes compréhensibles, et met en forme les réponses.
* **Module Métier :** Cœur de l'application, il valide les opérations (ex. règles métier, autorisations) et orchestre les autres modules.
* **Module Blockchain (RAM) :** Gère l'ajout, le chaînage et la vérification des blocs en mémoire vive.
* **Module Persistance (BDD) :** Exécute les requêtes SQL vers PostgreSQL via la bibliothèque `libpq` pour sauvegarder l'historique de façon permanente.

## 3. Organisation des structures de données en mémoire (RAM)

```mermaid
    classDiagram
        class Bloc {
            +int index
            +int nonce
            +long timestamp
            +char hash[64]
            +char previous_hash[64]
            +int nb_transactions
            +Transaction* transactions
            +Bloc* suivant
        }

        class Transaction {
            +char emetteur[50]
            +char destinataire[50]
            +char donnees[256]
            +long timestamp
        }

        class Blockchain {
            +Bloc* premier_bloc
            +Bloc* dernier_bloc
            +int taille
        }

        Blockchain "1" --> "1" Bloc : pointe vers
        Bloc "1" --> "0..1" Bloc : pointeur suivant
        Bloc "1" *-- "0..*" Transaction : contient
```
* **Structure Transaction :** Représente une opération élémentaire contenant l'émetteur, le destinataire, la charge utile (donnees) et la date de création (timestamp).
* **Structure Bloc :** Regroupe un lot de transactions scellées, son identifiant (index), son empreinte cryptographique (hash), celle du bloc précédent (previous_hash) et un pointeur vers le bloc suivant.
* **Structure Blockchain :** Gestionnaire en RAM qui conserve les pointeurs vers la tête (premier_bloc) et la queue (dernier_bloc) de la liste chaînée, ainsi que la taille totale de la chaîne.

## 4. Modèle de la base de données

