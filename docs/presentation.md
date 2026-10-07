# Présentation du projet

> SAÉ BUT 2, semestre 3 : année universitaire 2026-2027
> Plateforme de recommandations de villes fondée sur une blockchain privée

---

## 1. Contexte

Ce projet s'inscrit dans la situation d'apprentissage et d'évaluation (SAÉ) du troisième semestre du BUT Informatique. Il consiste à concevoir et réaliser, en équipe, une plateforme client-serveur de recommandations structurées autour de **cartes**.

Le cahier des charges impose un cadre technique précis : communication par sockets, serveur multitâche, blockchain privée simplifiée avec preuve de travail, sauvegarde dans une base de données PostgreSQL, tests et documentation. Il laisse en revanche au groupe de nombreux choix fonctionnels, notamment la nature des objets recommandés, les règles de vote et les conditions de légitimation. Ces choix sont explicités et justifiés dans l'ensemble de la spécification technique.

Le projet mobilise des compétences complémentaires : développement logiciel en C et en Java, programmation système (sockets, multitâche), cryptographie appliquée (hachage SHA-256), bases de données relationnelles, conception d'interfaces graphiques, qualité logicielle, gestion de projet et communication technique.

## 2. Objectifs

L'objectif général est de réaliser une plateforme où des utilisateurs, connectés depuis plusieurs clients, peuvent créer des cartes, les recommander, les confronter, les revendiquer et les authentifier, chaque action validée étant inscrite de manière infalsifiable dans une blockchain.

Cet objectif général se décline en objectifs précis :

- **Fonctionnel :** proposer l'ensemble des actions attendues (création de cartes, recommandation, répudiation, battle, vote, légitimation, revendication, authentification) avec des règles cohérentes et observables.
- **Technique :** développer un serveur en C capable de traiter plusieurs clients en parallèle, et des clients Java/JavaFX réactifs communiquant exclusivement par sockets TCP.
- **Intégrité :** garantir la traçabilité de toutes les actions validées et permettre la détection de toute modification frauduleuse des données.
- **Persistance :** sauvegarder la blockchain dans PostgreSQL et restaurer intégralement le contexte de la plateforme au redémarrage du serveur.
- **Qualité :** produire un code structuré, testé et documenté, dont la conception reste fidèle à l'implémentation.
- **Gestion de projet :** organiser le travail d'équipe en phases successives, de la conception à la démonstration finale.

## 3. Finalité

La plateforme a pour finalité de démontrer qu'un mécanisme de confiance (une blockchain privée simplifiée) peut garantir l'historique d'un service collaboratif de recommandation sans dépendre d'une confiance aveugle envers les utilisateurs ni envers l'administrateur du système.

Elle offre à l'utilisateur une expérience simple et familière : soutenir des contenus qu'il apprécie, à la manière d'un « like ». Elle s'appuie en coulisses sur un mécanisme rigoureux : chaque action est validée par le serveur, minée dans un bloc chaîné par son empreinte, puis sauvegardée. L'historique ne peut pas être réécrit sans que l'altération soit détectée.

Sur le plan pédagogique, le projet constitue un cas d'application complet : il relie réseau, concurrence, cryptographie, persistance et interface graphique au sein d'un même produit cohérent.

## 4. Présentation générale

### 4.1. Principe de la plateforme

La plateforme permet de **recommander des villes**. Chaque ville est représentée par une carte que les utilisateurs peuvent soutenir, confronter à une autre ville lors d'une battle, revendiquer ou faire authentifier. Un serveur central unique fait autorité : il reçoit les demandes des clients, applique les règles, enregistre les actions validées dans la blockchain et en sauvegarde la trace en base de données.

### 4.2. Le choix de la ville comme objet recommandé

Le cahier des charges laisse libre la nature des objets représentés par les cartes. Nous avons retenu la ville, pour plusieurs raisons :

- **un objet naturellement recommandable :** chacun a des villes préférées et des arguments pour les défendre ;
- **une confrontation intuitive :** comparer deux villes, par exemple Paris et Lyon, est immédiatement compréhensible, ce qui donne tout son sens aux battles ;
- **une description simple :** une carte se décrit par sa ville, son pays, un texte de présentation et une image ;
- **des notions de légitimité cohérentes :** un utilisateur peut raisonnablement se dire « porteur » de sa ville (Maire), ce qui justifie la légitimation et la revendication dans un cadre simulé.

### 4.3. Les notions clés

| Notion | Description |
| :--- | :--- |
| **Carte** | Représentation d'une ville. Elle possède un identifiant unique, un créateur, un propriétaire, un statut et des données descriptives. Par défaut, elle appartient à son créateur. |
| **Recommandation** | Soutien apporté par un utilisateur à une carte, sur le modèle d'un « like ». Elle contribue à la valeur de la carte et peut être répudiée. |
| **Battle** | Confrontation entre deux cartes, tranchée par le vote des utilisateurs. La carte gagnante récupère les recommandations de la perdante. |
| **Légitimation** | Reconnaissance d'un utilisateur comme légitime vis-à-vis d'une carte. Le processus est simulé et ne nécessite aucune vérification d'identité réelle. |
| **Revendication** | Prise de propriété d'une carte par un utilisateur légitimé. |
| **Authentification** | Attribution d'un badge « Vérifié » à une carte par un utilisateur légitimé. |

### 4.4. Utilisateurs de la plateforme

Le **client humain** peut se connecter au serveur et est doté d'une interface graphique JavaFX.

## 5. Principes directeurs

**Le serveur fait autorité.** Toutes les règles sont appliquées côté serveur. Les clients demandent des actions et affichent les résultats.

**La blockchain est la référence.** Les actions validées sont conservées dans des blocs chaînés par hachage. Rien n'est jamais supprimé : une carte archivée ou une recommandation répudiée laisse une trace permanente.

**Un accès unique aux données.** Les clients n'accèdent jamais à la base de données ; seul le serveur lit et écrit.

**Une séparation stricte des responsabilités.** Réseau, protocole, logique métier, blockchain et persistance forment des blocs distincts, de même que l'interface, le modèle et la couche réseau côté client.

## 6. Périmètre

**Inclus :** l'ensemble des actions minimales du cahier des charges, la restauration du contexte au redémarrage, la vérification de cohérence de la blockchain, l'arrêt propre du serveur, une interface graphique complète et un client automatique optionnel.

**Exclu :** la vérification d'identité réelle, tout mode d'accès autre que les sockets (aucune API REST), une blockchain distribuée sur plusieurs serveurs, ainsi que le partage ciblé de cartes et le bot automatique, qui relève du périmètre optionnel.

## 7. Technologies

| Domaine | Choix |
| :--- | :--- |
| Système | Linux Debian |
| Serveur | Langage C, multitâche |
| Clients | Java et JavaFX, tests JUnit |
| Communication | Sockets TCP |
| Blockchain | Implémentation propre au projet, SHA-256, preuve de travail |
| Persistance | PostgreSQL |
| Versions | Git (dépôt GitLab) |
| Hébergement | Machine virtuelle Azure |

## 8. Qualités visées

- **Intégrité :** toute modification d'un bloc est détectable.
- **Traçabilité :** l'historique complet de chaque carte est conservé.
- **Robustesse :** erreurs, refus et déconnexions sont gérés sans interrompre le service.
- **Concurrence :** les demandes des clients sont traitées en parallèle sans blocage mutuel.
- **Réactivité :** l'interface graphique n'est jamais figée par un échange réseau.
- **Testabilité et maintenabilité :** code modulaire, tests automatisés, documentation à jour.

## 9. Déroulement du projet

Le projet est mené en quatre phases successives, chacune livrée sous une étiquette Git dédiée.

| Phase | Objet | Période |
| :--- | :--- | :--- |
| **1. Conception et spécification** | Prise en main de la blockchain, architecture, structures de données, protocole, diagrammes | Septembre au 10 octobre 2026 |
| **2. Codage et tests** | Développement du serveur et des clients, tests associés | 12 octobre au 18 décembre 2026 |
| **3. Qualité** | Consolidation du code, refactorisation, compléments de tests, mise à jour de la spécification | 4 au 15 janvier 2027 |
| **4. Présentation et démonstration** | Démonstration du logiciel, soutenance et questions-réponses | 18 au 21 janvier 2027 |

La conception est itérative : l'implémentation permet de préciser les besoins et de réexaminer les choix initiaux, et la documentation est maintenue à jour pour rester fidèle au code livré.