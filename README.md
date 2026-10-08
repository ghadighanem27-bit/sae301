# Plateforme de recommandations : SAÉ BUT2 S3

Projet de SAÉ réalisé dans le cadre du semestre 3 du BUT Informatique (IUT Nice Côte d'Azur, année 2026-2027).

## Présentation

La plateforme permet à des utilisateurs de créer, recommander et confronter des cartes représentant des villes. Toutes les actions validées par le serveur sont enregistrées dans une blockchain privée simplifiée (SHA-256, preuve de travail), elle-même sauvegardée dans une base PostgreSQL pour permettre la restauration du contexte au redémarrage.

Le serveur fait autorité sur l'état de la plateforme. Les clients JavaFX ne font que demander des actions et afficher les résultats ; ils n'accèdent jamais directement à la base de données.

## Équipe

Groupe K

| Membre | Pseudo GitLab | Rôle principal |
|---|---|---|
| Ghadi GHANEM | @gg506327 | Serveur C : réseau, sockets, multitâche, infrastructure (VM Azure), interface PostgreSQL |
| Nathan BEYELER | @bn503503 | Serveur C : blockchain (SHA-256, preuve de travail) et base de données |
| Gabriel BERGEROT | @bg505930 | Serveur C : blockchain (SHA-256, preuve de travail) et base de données |
| Simon ROSA | @rs505899 | Client JavaFX : contrôleurs, couche NetworkClient, tests unitaires |
| Gabriel BOURDAS | @bg505451 | Client JavaFX : modèle, intégration graphique, protocole applicatif, diagrammes de séquence |

Le détail des responsabilités et les modalités de collaboration sont dans [`docs/projet/roles.md`](./docs/projet/roles.md).

## Technologies

| Composant | Technologie |
|---|---|
| Serveur | C sous Linux Debian, multi-thread (threads POSIX, un thread par client) |
| Client | Java / JavaFX (MVC) |
| Communication | Sockets TCP (port 8000, 20 utilisateurs connectés au maximum) |
| Blockchain | SHA-256 (OpenSSL), preuve de travail (difficulté 4) |
| Persistance | PostgreSQL, accédé uniquement par le serveur (libpq) |
| Tests | `assert` en C, JUnit en Java |
| Hébergement | VM Azure |
| Gestion de versions | Git (GitLab) |

## Documentation

Toute la documentation de conception se trouve dans le dossier [`docs/`](./docs), dont l'index est [`docs/README.md`](./docs/README.md) :

- [Rôles](./docs/projet/roles.md) : répartition des rôles et organisation de l'équipe
- [Architecture](./docs/conception/architecture.md) : déploiement, modules du serveur, modèle de concurrence, schéma de la base, format des blocs, vérification de la blockchain, démarrage, restauration, arrêt propre et arborescence cible
- [Client](./docs/conception/client.md) : architecture du client Java/JavaFX
- [Socket](./docs/conception/socket.md) : protocole de communication et gestion des erreurs
- [Règles métier](./docs/metier/regles-metier.md) : règles retenues (cartes, battles, légitimation, revendication, authentification) et cas d'erreur
- [Cas d'utilisation](./docs/metier/cas-dutilisation.md) : décisions du groupe sur les cas d'utilisation
- [Diagramme de séquence](./docs/conception/diagramme-sequence.md) : traitement d'une requête via sockets
- [Présentation](./docs/projet/presentation.md) : support de présentation
- [Charte graphique](./docs/charte-graphique/charte-graphique-villes.pdf) : identité visuelle
- [Maquettes](./docs/maquettage) : écrans du client

## Arborescence actuelle

    SAE301/
    ├── README.md
    └── docs/
        ├── README.md
        ├── projet/
        │   ├── presentation.md
        │   └── roles.md
        ├── metier/
        │   ├── cas-dutilisation.md
        │   └── regles-metier.md
        ├── conception/
        │   ├── architecture.md
        │   ├── client.md
        │   ├── diagramme-sequence.md
        │   └── socket.md
        ├── charte-graphique/
        │   └── charte-graphique-villes.pdf
        └── maquettage/

## Compilation et lancement

Les instructions de compilation, de lancement du serveur et des clients, et d'exécution des tests seront ajoutées en phase 2, avec le code.

## Avancement

| Phase | Livrable | Échéance | Statut |
|---|---|---|---|
| Phase 1 | Spécification technique (tag `phase1`) | 10/10/2026 | En cours |
| Phase 2 | Codage et tests (tag `phase2`) | 18/12/2026 | À venir |
| Phase 3 | Qualité (tag `phase3`) | 15/01/2027 | À venir |
| Phase 4 | Présentation et démonstration (tag `phase4`) | 21/01/2027 | À venir |