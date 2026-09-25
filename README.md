# Plateforme de recommandations : SAÉ BUT2 S3

Projet de SAÉ réalisé dans le cadre du semestre 3 du BUT Informatique (IUT Nice Côte d'Azur, année 2026-2027).

## Présentation

La plateforme permet à des utilisateurs de créer, recommander et confronter des cartes représentant des villes. Toutes les actions validées par le serveur sont enregistrées dans une blockchain privée simplifiée (SHA-256, preuve de travail), elle-même sauvegardée dans une base PostgreSQL pour permettre la restauration du contexte au redémarrage.

Le serveur fait autorité sur l'état de la plateforme. Les clients ne font que demander des actions et afficher les résultats.

## Technologies

| Composant | Technologie |
|---|---|
| Serveur | C (sockets, multitâche) |
| Client | Java / JavaFX (MVC) |
| Communication | Sockets TCP |
| Blockchain | SHA-256, preuve de travail |
| Persistance | PostgreSQL |
| Gestion de versions | Git |

## Documentation

Toute la documentation de conception se trouve dans le dossier [`docs/`](./docs) :

- [Rôles](./docs/roles.md) : Répartition des rôles au sein de l'équipe
- [Architecture](./docs/architecture.md) : Architecture du système, structures de données et schéma de la base de données
- [Client](./docs/client.md) : Architecture du client Java/JavaFX
- [Cas d'utilisation](./docs/cas_dutilisation.md) : Règles métier retenues (cartes, battles, légitimation, revendication, authentification, blockchain)
- [Diagramme de séquence](./docs/diagramme_sequence.md) : Traitement d'une requête via sockets
- [Socket](./docs/socket.md) : Protocole de communication

## Avancement

| Phase | Livrable | Échéance |
|---|---|---|
| Phase 1 | Spécification technique | 02/10/2026 |
| Phase 2 | Codage et tests | 18/12/2026 |
| Phase 3 | Qualité | 15/01/2027 |
| Phase 4 | Présentation et démonstration | 19/01/2027 |