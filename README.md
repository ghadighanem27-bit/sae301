
# Plateforme de recommandations : SAÉ BUT2 S3

Projet de SAÉ réalisé dans le cadre du semestre 3 du BUT Informatique (IUT Nice Côte d'Azur, année 2026-2027).

## Présentation

La plateforme permet à des utilisateurs de créer, recommander et confronter des cartes représentant des villes. Toutes les actions validées par le serveur sont enregistrées dans une blockchain privée simplifiée (SHA-256, preuve de travail), elle-même sauvegardée dans une base PostgreSQL pour permettre la restauration du contexte au redémarrage.

Le serveur fait autorité sur l'état de la plateforme. Les clients (interface JavaFX ou clients automatiques de type bot) ne font que demander des actions et afficher les résultats.

## Équipe

Groupe K

| Membre | Pseudo GitLab | Rôle principal |
|---|---|---|
| Ghadi GHANEM | @gg506327 | Serveur C : réseau, sockets, multitâche, infrastructure (VM Azure), interface PostgreSQL |
| Nathan BEYELER | @bn503503 | Serveur C : blockchain (SHA-256, preuve de travail) et base de données |
| Gabriel BERGEROT | @bg505930 | Serveur C : blockchain (SHA-256, preuve de travail) et base de données |
| Simon ROSA | @rs505899 | Client JavaFX : contrôleurs, couche NetworkClient, tests unitaires |
| Gabriel BOURDAS | @bg505451 | Client JavaFX : modèle, intégration graphique, protocole applicatif, diagrammes de séquence |

Le détail des responsabilités et les modalités de collaboration sont dans [`docs/roles.md`](./docs/roles.md).

## Technologies

| Composant | Technologie |
|---|---|
| Serveur | C (sockets, multitâche) |
| Client | Java / JavaFX (MVC) |
| Communication | Sockets TCP (port 8000, 100 utilisateurs maximum) |
| Blockchain | SHA-256, preuve de travail (difficulté 4) |
| Persistance | PostgreSQL |
| Hébergement | VM Azure |
| Gestion de versions | Git (GitLab) |

## Documentation

Toute la documentation de conception se trouve dans le dossier [`docs/`](./docs) :

- [Rôles](./docs/roles.md) : répartition des rôles et organisation de l'équipe
- [Architecture](./docs/architecture.md) : architecture du système, structures de données, schéma de la base de données, format des blocs
- [Client](./docs/client.md) : architecture du client Java/JavaFX
- [Règles métier](./docs/regles-metier.md) : règles métier retenues (cartes, battles, légitimation, revendication, authentification, blockchain)
- [Diagramme de séquence](./docs/diagramme_sequence.md) : traitement d'une requête via sockets
- [Socket](./docs/socket.md) : protocole de communication
- [Charte graphique](./docs/Charte_Graphique/Charte_Graphique_Villes.pdf) : identité visuelle et icônes

## Arborescence

    SAE301/
    ├─ [README.md](http://_vscodecontentref_/0)
    ├─ .git/
    │
    ├─ docs/
    │  ├─ [architecture.md](http://_vscodecontentref_/1)
    │  ├─ [client.md](http://_vscodecontentref_/2)
    │  ├─ [diagramme_sequence.md](http://_vscodecontentref_/3)
    │  ├─ [socket.md](http://_vscodecontentref_/4)
    │  ├─ [roles.md](http://_vscodecontentref_/5)
    │  ├─ [cas_dutilisation.md](http://_vscodecontentref_/6)
    │  ├─ presentation.md
    │  ├─ regles-metier.md
    │  │
    │  ├─ Charte_Graphique/
    │  │  ├─ Charte_Graphique_Villes.pdf
    │  │  └─ icones/
    │  │     └─ ...
    │  │
    │  └─ image_Client/
    │     ├─ DiagrammeJava.png
    │     └─ DiagrammeJavaFX.png
    │
    └─ (aucun dossier serveur / client / database / src présent pour le moment)

## Avancement

| Phase | Livrable | Échéance | Statut |
|---|---|---|---|
| Phase 1 | Spécification technique | 10/10/2026 | Terminée |
| Phase 2 | Codage et tests | 18/12/2026 | En cours |
| Phase 3 | Qualité | 15/01/2027 | En cours |
| Phase 4 | Présentation et démonstration | 19/01/2027 | En cours |
=======

