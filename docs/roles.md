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
| Ghadi GHANEM | Serveur C — réseau, sockets & infrastructure | Module réseau (écoute, acceptation des connexions), charte graphique, gestion du multitâche, boucle principale du serveur ; interface PostgreSQL (libpq) ; initialisation et configuration du serveur sur la VM Azure |
| Nathan BEYELER & Gabriel BERGEROT | Serveur C — blockchain & BDD | Structure et logique de la blockchain (chaînage, hashage SHA-256, preuve de travail), architecture et schéma relationnel de la base de données PostgreSQL, sauvegarde et restauration du contexte du serveur |
| Simon ROSA | Client JavaFX + tests | Contrôleurs JavaFX, couche NetworkClient, tests unitaires côté client |
| Gabriel BOURDAS | Client JavaFX & protocole | Vues FXML, modèle client (POJO), intégration graphique, protocole applicatif (sockets), diagrammes de séquence, charte graphique |

## Rôle transversal : gestion de projet

L'équipe fonctionne sans chef de projet désigné : la coordination générale (suivi d'avancement, arbitrage des points ouverts, organisation des échéances) est assurée collectivement par l'ensemble des membres.

* **Suivi des tâches :** répartition et suivi via les issues GitLab, assignées à chaque membre selon le tableau ci-dessus
* **Documentation :** rédaction et mise à jour de la spécification technique partagée entre tous les membres, chacun documentant la partie qu'il développe

## Modalités de collaboration

* **Communication :** l'équipe utilise Microsoft Teams pour les échanges quotidiens, les notifications de changement et les votes de décision sur les points ouverts du cahier des charges (§13)
* **Réunions :** pas de rythme fixe imposé, points organisés à la demande sur Teams selon l'avancement et les blocages rencontrés
* **Convention de branches Git :**
  * `main` : code stable, correspondant aux livrables labellisés (`phase1`, `phase2`, etc.)
  * `dev` : branche d'intégration continue
  * `feature/<nom-fonctionnalite>` : une branche par fonctionnalité (ex. `feature/battle`, `feature/blockchain-hash`)
  * Fusion vers `dev` via merge request, avec relecture par au moins un autre membre avant validation
* **Prise de décision :** toute question sur un point ouvert (§13 du cahier des charges) ou toute décision d'organisation est votée collectivement sur Teams, sans hiérarchie fixe, et actée dans la spécification technique avant implémentation

## Justification du choix de répartition

La répartition suit les compétences en C et en Java déjà acquises par les membres au cours des semestres 1 et 2. Le fonctionnement sans chef de projet reflète une organisation horizontale où chaque membre est responsable de son périmètre technique tout en participant aux décisions communes. Une rotation partielle est envisagée en phase 2 afin que chaque membre acquière une compréhension transversale du projet, notamment sur la partie blockchain et sur l'interface graphique.