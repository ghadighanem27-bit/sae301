# Répartition des rôles au sein de l'équipe

## Composition de l'équipe

| Nom | Pseudo GitLab |
|---|---|
| Ghadi GHANEM | *@gg506327* |
| Simon ROSA | *@rs505899* |
| Gabriel BOURDAS | *@bg505451* |
| Gabriel BERGEROT | *@bg505930* |
| Nathan BEYELER | *@bn503503* |

## Rôles par domaine technique

| Membre | Rôle principal | Responsabilités |
|---|---|---|
| Ghadi GHANEM | Serveur C : réseau, sockets & infrastructure | Module réseau (écoute, acceptation des connexions), gestion du multitâche, boucle principale du serveur ; interface PostgreSQL (libpq) ; initialisation et configuration du serveur sur la VM Azure |
| Nathan BEYELER & Gabriel BERGEROT | Serveur C : blockchain & BDD | Structure et logique de la blockchain (chaînage, hashage SHA-256, preuve de travail), architecture et schéma relationnel de la base de données PostgreSQL, sauvegarde et restauration du contexte du serveur ; tests du serveur C (voir « Rôles transversaux ») |
| Simon ROSA | Client JavaFX + tests | Contrôleurs JavaFX, couche NetworkClient, tests unitaires côté client (JUnit) |
| Gabriel BOURDAS | Client JavaFX & protocole | modèle client (POJO), intégration graphique, protocole applicatif (sockets), diagrammes de séquence, charte graphique |