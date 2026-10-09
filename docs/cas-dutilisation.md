# Cas d'utilisation

Ce document décrit ce que font les acteurs de la plateforme, cas par cas. Il reprend les 27 cas du cahier des charges (§6), regroupés en 21 cas d'utilisation (UC). La correspondance est donnée en section 6.

Les règles elles-mêmes (conditions, limites, codes d'erreur) ne sont pas répétées ici : elles sont définies une seule fois dans [`regles-metier.md`](./regles-metier.md), et chaque cas renvoie aux règles `RM-xx` qui le concernent. Toute demande refusée reçoit une réponse `ERROR|code|message` et n'est jamais inscrite dans la blockchain (RM-29 et RM-31 pour l'ordre des contrôles et le format).

## 1. Acteurs

| Acteur | Description |
|---|---|
| **Utilisateur** | Personne connectée via le client JavaFX, identifiée par son pseudo et son mot de passe. |
| **Administrateur** | Personne qui lance le serveur et agit depuis sa console : arrêt, vérification de la blockchain, reconstruction des tables dérivées. Aucun client ne peut faire ces actions. |
| **Serveur** | Processus C unique et multi-thread. Il valide les actions, mine les blocs et les sauvegarde dans PostgreSQL. |
| **Timer du serveur** | Thread interne qui clôt les battles arrivées à échéance. Les blocs qu'il produit ont pour auteur `SERVEUR`. |

## 2. Vue d'ensemble

```mermaid
flowchart LR
    U([Utilisateur])
    A([Administrateur])

    subgraph Plateforme
        UC05(Se connecter)
        UC06(Reconstituer le contexte)
        UC07(Créer une carte)
        UC08(Recommander une carte)
        UC09(Répudier une recommandation)
        UC10(Consulter son contexte)
        UC11(Lancer une battle)
        UC12(Voter dans une battle)
        UC13(Appliquer le résultat d'une battle)
        UC14(Demander une légitimation)
        UC15(Revendiquer une carte)
        UC16(Authentifier une carte)
        UC17(Se déconnecter)
        UC01(Démarrer le serveur)
        UC02(Initialiser ou charger la blockchain)
        UC18(Restaurer le contexte de travail)
        UC03(Vérifier la cohérence de la blockchain)
        UC04(Arrêter proprement le serveur)
        UC19(Traiter une demande d'action)
        UC20(Désactiver une carte)
        UC21(Réactiver une carte)
    end

    U --- UC05
    U --- UC07
    U --- UC08
    U --- UC09
    U --- UC10
    U --- UC11
    U --- UC12
    U --- UC14
    U --- UC15
    U --- UC16
    U --- UC17
    U --- UC20
    U --- UC21
    A --- UC01
    A --- UC03
    A --- UC04
    UC01 -. include .-> UC02
    UC01 -. include .-> UC03
    UC01 -. include .-> UC18
    UC05 -. include .-> UC06
    UC07 -. include .-> UC19
    UC08 -. include .-> UC19
    UC09 -. include .-> UC19
    UC11 -. include .-> UC19
    UC12 -. include .-> UC19
    UC14 -. include .-> UC19
    UC15 -. include .-> UC19
    UC16 -. include .-> UC19
    UC20 -. include .-> UC19
    UC21 -. include .-> UC19
    T([Timer du serveur]) --- UC13
    S([Serveur]) --- UC06
    S --- UC18
    S --- UC19
```

Toutes les actions d'un utilisateur qui modifient la plateforme passent par UC19 : validation, minage du bloc, sauvegarde en base, puis réponse.

## 3. Cas côté serveur et administrateur

### UC01. Démarrer le serveur

**Acteur :** Administrateur. **Préconditions :** l'adresse IP, le port et la connexion PostgreSQL sont configurés.

1. L'administrateur lance le serveur sur la VM Azure.
2. Le serveur charge ou crée la blockchain (UC02), la vérifie (UC03) puis, si elle est valide, restaure le contexte (UC18).
3. Il démarre le thread console et le thread timer, puis ouvre la socket d'écoute.

Si le port est déjà utilisé, le serveur affiche l'erreur et s'arrête. Le déroulé complet est dans `architecture.md` §5.1.

### UC02. Initialiser ou charger la blockchain

**Acteur :** Serveur.

Si la base contient une blockchain, elle est chargée en mémoire dans l'ordre des blocs. Sinon, le serveur crée une nouvelle chaîne à partir du bloc `genesis` et l'enregistre. Si la base est indisponible au démarrage, le serveur démarre sans sauvegarde, en mode mémoire seule. Si la base tombe en cours de route, les actions à inscrire sont refusées tant qu'elle n'est pas revenue. Règles : RM-24, RM-26.

### UC03. Vérifier la cohérence de la blockchain

**Acteur :** Serveur au démarrage, ou Administrateur (commande `verify`).

Le serveur contrôle le genesis, la continuité des index, le hash de chaque bloc, le chaînage et la preuve de travail. Le résultat est « chaîne valide », ou bien l'index du premier bloc invalide avec la nature de l'anomalie. Une donnée modifiée directement en base est ainsi détectée.

Au démarrage, une chaîne invalide arrête le serveur (code de sortie 2). À la demande, l'anomalie est signalée sans arrêter le serveur. La commande `rebuild` reconstruit les tables dérivées à partir de la chaîne vérifiée. Règle : RM-25. Détail des contrôles : `architecture.md` §4.3.

### UC04. Arrêter proprement le serveur

**Acteur :** Administrateur (commande `stop`, ou signal `SIGINT` / `SIGTERM`).

1. Le serveur ferme sa socket d'écoute : plus aucune nouvelle connexion n'est acceptée.
2. Il envoie `SERVER_SHUTDOWN` à chaque client connecté. Une nouvelle requête reçue sur une connexion encore ouverte est refusée avec `ERROR|503|Serveur en cours d'arrêt`.
3. Les requêtes déjà en cours, minage compris, vont à leur terme et sont inscrites.
4. Les threads s'arrêtent, la connexion PostgreSQL est fermée, la mémoire est libérée et le serveur quitte avec le code 0.

Les battles en cours ne sont pas résolues de force : elles reprennent au redémarrage (RM-18). Le protocole d'arrêt est décrit dans `socket.md` §6.

### UC18. Restaurer le contexte de travail

**Acteur :** Serveur. **Déclenchement :** au démarrage, après une vérification réussie.

Les blocs sont rejoués dans l'ordre sur un état vide. On retrouve ainsi les cartes (actives, inactives, archivées) avec leurs propriétaires et leurs badges, les recommandations et les valeurs, les battles, les votes, les légitimations, les revendications et les authentifications. Les battles dont l'échéance est passée pendant l'arrêt sont closes aussitôt ; les autres reprennent avec leur temps restant. Si les tables de la base ne correspondent pas à l'état rejoué, elles sont reconstruites. Règles : RM-18, RM-26.

## 4. Cas côté utilisateur

### UC05. Se connecter

**Acteur :** Utilisateur. **Préconditions :** le serveur est démarré et l'utilisateur connaît son adresse IP et son port.

1. L'utilisateur saisit l'adresse, le port, son pseudo et son mot de passe.
2. Le client ouvre la socket sans figer l'interface. Si le serveur est plein, il répond aussitôt par un refus.
3. Le client envoie `LOGIN`, le serveur vérifie les identifiants.
4. Le client demande son contexte (`GET_CONTEXT`, UC06) et affiche le tableau de bord.

Un nouvel utilisateur crée d'abord son compte avec `REGISTER`. Cette inscription n'est pas inscrite dans la blockchain. Tant qu'il n'est pas connecté, l'utilisateur ne peut faire que `LOGIN` ou `REGISTER`, et une socket inactive est fermée au bout de 60 secondes. Règles : RM-07, RM-08, RM-09.

### UC06. Reconstituer le contexte d'un utilisateur

**Acteur :** Serveur. **Déclenchement :** requête `GET_CONTEXT` après la connexion.

Le serveur extrait de l'état en mémoire, qui est le résultat du parcours de la blockchain, tout ce qui concerne l'utilisateur : cartes créées et possédées, recommandations données et reçues, battles, votes déjà émis, légitimations, revendications et authentifications. Un nouvel utilisateur reçoit un contexte vide. Cette consultation ne crée aucun bloc.

### UC07. Créer une carte

**Acteur :** Utilisateur.

L'utilisateur saisit un titre, une ville, un pays, une description et, s'il le souhaite, une image avec son crédit. Si les données sont valides, le serveur attribue un identifiant et crée la carte `ACTIVE` ; l'utilisateur en est le créateur et le propriétaire. L'action est inscrite dans la blockchain et les autres clients sont prévenus. En cas de refus, le formulaire reste ouvert pour correction. Règles : RM-01 à RM-05.

### UC08. Recommander une carte

**Acteur :** Utilisateur.

L'utilisateur soutient une carte active, comme un « like ». La valeur de la carte augmente de 1. On ne peut avoir qu'une recommandation active par carte, y compris sur sa propre carte, et on peut recommander de nouveau après une répudiation. Règles : RM-10, RM-12.

### UC09. Répudier une recommandation

**Acteur :** Utilisateur.

L'utilisateur retire une recommandation qu'il avait donnée. La valeur de la carte baisse de 1, mais l'historique reste dans la blockchain. C'est possible sur une carte inactive, pas sur une carte archivée. Règles : RM-11, RM-12.

### UC10. Consulter son contexte

**Acteur :** Utilisateur.

L'interface affiche ses cartes créées et possédées, ses recommandations données et reçues, les utilisateurs connectés, les battles en cours ou terminées, les cartes authentifiées et revendiquées, et les valeurs des cartes et des utilisateurs. Elle est tenue à jour par les messages que le serveur pousse après chaque action. L'organisation des écrans est décrite dans `client.md` §4.

### UC11. Lancer une battle

**Acteur :** Utilisateur.

L'utilisateur choisit l'une de ses cartes et une carte d'un autre propriétaire, du même pays. Si les conditions sont remplies, la battle est acceptée automatiquement : l'autre propriétaire est prévenu mais ne peut pas refuser. Le vote est ouvert pour une durée fixée par le serveur (60 secondes par défaut). Règles : RM-14, RM-16.

### UC12. Voter dans une battle

**Acteur :** Utilisateur.

Tout utilisateur connecté, sauf les propriétaires des deux cartes, peut voter une fois pour l'une des deux cartes. Le score évolue en direct chez tous les clients. Le compte à rebours affiché est indicatif : c'est le serveur qui décide de la clôture. Règles : RM-15, RM-16.

### UC13. Appliquer le résultat d'une battle

**Acteur :** Timer du serveur. **Déclenchement :** l'échéance de la battle est atteinte.

Selon les votes, la battle est annulée (aucun vote), gagnée (une carte a plus de votes), relancée (égalité) ou tranchée par tirage au sort (égalité après cinq relances). La carte gagnante récupère les recommandations actives de la perdante, et la perdante est archivée définitivement et perd son badge « Vérifié ». Le résultat est inscrit dans un bloc `RESULTAT_BATTLE` et diffusé aux clients (`socket.md` §3). Règles : RM-16, RM-17.

### UC14. Demander une légitimation

**Acteur :** Utilisateur.

L'utilisateur se déclare « porteur » de la ville d'une carte active. La demande est acceptée automatiquement, sans vérification d'identité réelle. Elle lui ouvre la revendication, l'authentification et la désactivation de cette carte. On ne peut être porteur que d'une seule ville à la fois. Règle : RM-19.

### UC15. Revendiquer une carte

**Acteur :** Utilisateur légitimé.

L'utilisateur devient immédiatement propriétaire de la carte, sans contrepartie et sans l'accord de l'ancien propriétaire. La carte doit être active et hors battle. Le créateur, les recommandations et le badge ne changent pas. Règle : RM-20.

### UC16. Authentifier une carte

**Acteur :** Utilisateur légitimé.

La carte reçoit le badge « Vérifié », sans effet sur sa valeur. Le sceau renvoyé est le hash du bloc qui enregistre l'authentification. Le badge est perdu si la carte perd une battle. Règle : RM-21.

### UC17. Se déconnecter

**Acteur :** Utilisateur, ou coupure réseau.

Le serveur détecte la fermeture de la socket, libère la place et prévient les autres clients. Les actions déjà acceptées restent dans la blockchain. Aucune action n'attend la réponse d'un autre utilisateur : l'absence de quelqu'un ne bloque donc rien, et une battle en cours continue normalement. Côté client, une coupure ramène à l'écran de connexion. Règle : RM-27.

### UC20. Désactiver une carte

**Acteur :** Propriétaire légitimé de la carte.

Le propriétaire met sa carte de côté (`INACTIVE`), si elle n'est pas engagée dans une battle. Elle garde sa valeur et ses recommandations, mais ne peut plus être recommandée, engagée en battle, revendiquée, légitimée ni authentifiée. Règles : RM-06, RM-22.

### UC21. Réactiver une carte

**Acteur :** Propriétaire de la carte.

Le propriétaire remet sa carte inactive en `ACTIVE`. Une carte archivée ne peut jamais être réactivée. Règle : RM-22.

## 5. Traitement d'une demande et concurrence

### UC19. Traiter une demande d'action

**Acteur :** Serveur.

1. Le thread du client lit la requête sur sa socket, par exemple `CLAIM|42`.
2. Le parser vérifie la commande et ses arguments.
3. Le contrôleur vérifie les règles métier sur l'état en mémoire.
4. Si l'action est valide, le serveur mine le bloc, l'enregistre en base avec ses effets dans une seule transaction, puis l'ajoute à la chaîne et à l'état en mémoire.
5. Il répond `OK_*` au client, puis prévient les autres clients.

Le serveur a un thread par client, plus un thread principal, un thread console et un thread timer, soit N + 3 threads pour N clients. Les écritures passent une par une, car chaque bloc dépend du précédent. Le minage d'un client ne bloque ni les connexions, ni les consultations, ni la lecture des requêtes des autres. Règles : RM-23, RM-24, RM-28. Détail : `architecture.md` §2 et [`socket.md`](./socket.md) §4.

## 6. Correspondance avec le cahier des charges

| Cas du cahier (§6) | Cas du présent document |
|---|---|
| 1. Démarrer la plateforme | UC01 |
| 2. Initialiser ou charger la blockchain | UC02 |
| 3. Communiquer avec les clients | UC19 |
| 4. Limiter les connexions simultanées | UC05 |
| 5. Configurer la connexion d'un client | UC05 |
| 6 et 24. Client automatique | Non prévu, voir RM-30 |
| 7. Reconstituer le contexte d'un utilisateur | UC06 |
| 8 et 9. Traiter une demande, traitement concurrent | UC19 |
| 10. Actions minimales | UC03, UC04, UC07 à UC16 |
| 11. Créer une carte | UC07 |
| 12. Recommander une carte | UC08 |
| 13. Consulter recommandations et partages | UC10 |
| 14. Répudier une recommandation | UC09 |
| 15. Lancer une battle | UC11 |
| 16. Voter dans une battle | UC12 |
| 17. Appliquer le résultat d'une battle | UC13 |
| 18. Demander une légitimation | UC14 |
| 19. Revendiquer une carte | UC15 |
| 20. Authentifier une carte | UC16 |
| 21. Rendre une carte inactive | UC20, UC21 (et UC13 pour l'archivage) |
| 22. Restaurer le contexte de travail | UC18 |
| 23. Fournir une interface graphique | UC10 et `client.md` |
| 25. Gérer la déconnexion d'un client | UC17 |
| 26. Vérifier la cohérence de la blockchain | UC03 |
| 27. Arrêter proprement le serveur | UC04 |

## 7. Hors périmètre

- Vérification d'identité réelle : la légitimation est simulée.
- Toute interface autre que les sockets TCP (pas d'API REST).
- Blockchain répartie sur plusieurs serveurs.
- Modification d'une carte après sa création.
- Arrêt du serveur ou vérification de la blockchain depuis un client.
- Partage ciblé d'une carte à un autre utilisateur (facultatif dans le cahier des charges).
