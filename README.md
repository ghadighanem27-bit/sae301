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
| Gabriel BOURDAS | @bg505451 | Client JavaFX : modèle, intégration graphique, protocole applicatif, diagrammes de séquence, charte graphique |

Le détail des responsabilités est dans [`docs/roles.md`](./docs/roles.md).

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

Le document de **spécification technique** (livrable de la phase 1) est disponible sur OneDrive : [specification-technique.docx](https://unice-my.sharepoint.com/:w:/g/personal/gabriel_bergerot_etu_unice_fr/IQAGs-NLIyUZTo3Babr5gHp8ARNhVhA3LemmFst0X-oh-pY?e=bhm2Wg).

Toute la documentation de conception se trouve dans le dossier [`docs/`](./docs), dont l'index est [`docs/README.md`](./docs/README.md) :

- [Rôles](./docs/roles.md) : répartition des rôles par domaine technique
- [Architecture](./docs/architecture.md) : déploiement, modules du serveur, modèle de concurrence, schéma de la base, format des blocs, vérification de la blockchain, démarrage et restauration
- [Client](./docs/client.md) : architecture du client Java/JavaFX
- [Socket](./docs/socket.md) : protocole de communication, choix du format, diagramme de séquence d'une requête, gestion des erreurs
- [Règles métier](./docs/regles-metier.md) : règles retenues (cartes, battles, légitimation, revendication, authentification) et cas d'erreur
- [Cas d'utilisation](./docs/cas-dutilisation.md) : décisions du groupe sur les cas d'utilisation
- [Présentation](./docs/presentation.md) : support de présentation
- [Charte graphique](./docs/charte-graphique/charte-graphique-villes.pdf) : identité visuelle
- [Maquettes](./docs/maquettage) : écrans du client

## Arborescence actuelle

    SAE301/
    ├── README.md
    └── docs/
        ├── README.md
        ├── architecture.md
        ├── cas-dutilisation.md
        ├── client.md
        ├── presentation.md
        ├── regles-metier.md
        ├── roles.md
        ├── socket.md
        ├── charte-graphique/
        │   └── charte-graphique-villes.pdf
        └── maquettage/

## Compilation et lancement

Serveur sous Linux, depuis la racine du dépôt :

```bash
sudo apt install -y build-essential pkg-config libssl-dev libpq-dev
make -C server serveur
make -C server test
make -C server/tests test
```

Arrêt propre : taper `stop` dans la console du serveur, ou envoyer `SIGINT` (Ctrl+C) / `SIGTERM`. Le serveur ferme sa socket d'écoute, envoie `SERVER_SHUTDOWN` à chaque client, termine les requêtes en cours, joint tous les threads puis libère ses ressources (`docs/socket.md` §6).

Les instructions de lancement du client seront ajoutées avec son code.

### Déployer sur la VM Azure

Le serveur ouvre PostgreSQL au démarrage puis traite `REGISTER` et `LOGIN`.
Les comptes sont conservés dans la base. Pour démarrer manuellement, renseigner
`SAE_DB_CONNINFO` et `PGPASSFILE` dans l'environnement, puis lancer
`./server/serveur 8000 127.0.0.1` pour une connexion via tunnel SSH.

Avec la base `sae_db` et le rôle `sae301` déjà créés, charger le schéma s'il
n'a pas encore été installé :

```bash
psql -h 127.0.0.1 -U sae301 -d sae_db -W -v ON_ERROR_STOP=1 -f server/sql/schema.sql
```

Pour donner au service `sae301` son accès PostgreSQL, créer le fichier
`/etc/sae301/pgpass` avec `sudoedit`, dans un répertoire protégé :

```bash
sudo install -d -m 0700 /etc/sae301
sudoedit /etc/sae301/pgpass
```

Le fichier contient une ligne `127.0.0.1:5432:sae_db:sae301:MOT_DE_PASSE`.
Dans le mot de passe, précéder les caractères `:` et `\` d'un `\`.
Installer ensuite le binaire compilé et le complément de configuration du
service existant :

```bash
sudo chmod 0600 /etc/sae301/pgpass
sudo install -m 0755 server/serveur /usr/local/bin/sae301-serveur
sudo install -D -m 0644 server/deploy/sae301-postgresql.conf \
  /etc/systemd/system/sae301.service.d/postgresql.conf
sudo systemctl daemon-reload
sudo systemctl restart sae301
sudo systemctl status sae301 --no-pager
```

Depuis JavaFX, utiliser l'adresse locale et le port du tunnel SSH. S'inscrire,
se connecter, redémarrer le service et se reconnecter pour vérifier la
persistance. Les commandes de cartes et de contexte attendent l'intégration
du contrôleur métier au serveur réseau.

## Avancement

| Phase | Livrable | Échéance | Statut |
|---|---|---|---|
| Phase 1 | Spécification technique (tag `phase1`) | 10/10/2026 | En cours |
| Phase 2 | Codage et tests (tag `phase2`) | 18/12/2026 | À venir |
| Phase 3 | Qualité (tag `phase3`) | 15/01/2027 | À venir |
| Phase 4 | Présentation et démonstration (tag `phase4`) | 21/01/2027 | À venir |
