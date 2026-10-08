# Cas d'utilisation

Ce document décrit les cas d'utilisation de la plateforme de recommandations de villes. Il reprend les cas du cahier des charges, précisés par les choix d'architecture du serveur et du client. Le serveur fait autorité : toutes les règles ci-dessous sont appliquées côté serveur, le client ne fait que demander des actions et afficher les résultats.

## 1. Acteurs

| Acteur | Description |
|---|---|
| **Utilisateur** | Utilisateur humain connecté via le client JavaFX, identifié par son pseudo et protégé par un mot de passe. |
| **Serveur** | Processus C unique et multi-thread. Il valide les actions, mine les blocs et les sauvegarde dans PostgreSQL. |
| **Administrateur** | Personne qui démarre le serveur et agit depuis sa **console** (arrêt, vérification de la blockchain). Aucun client ne peut effectuer ces actions. |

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
    A --- UC01
    A --- UC03
    A --- UC04
    UC01 -. include .-> UC02
    UC01 -. include .-> UC03
    UC02 -. include .-> UC18
    UC05 -. include .-> UC06
    UC07 -. include .-> UC19
    UC08 -. include .-> UC19
    UC09 -. include .-> UC19
    UC11 -. include .-> UC19
    UC12 -. include .-> UC19
    UC14 -. include .-> UC19
    UC15 -. include .-> UC19
    UC16 -. include .-> UC19
    UC12 -. déclenche à échéance .-> UC13
```

## 3. Règles transverses

- **Blockchain privée :** un seul serveur, SHA-256, preuve de travail de **difficulté 4** (le hash commence par quatre zéros hexadécimaux).
- **Une action validée, un bloc :** seules les actions validées sont inscrites, chacune dans son propre bloc. Un refus intervient toujours **avant** le minage : aucun bloc n'est créé, l'état n'est pas modifié et aucun message n'est envoyé aux autres clients. Rien n'est jamais supprimé de la blockchain.
- **Auteur des actions :** l'auteur de chaque action est le pseudo du client connecté, enregistré dans le bloc.
- **Statuts d'une carte :** `ACTIVE` ou `ARCHIVEE`. L'archivage est définitif.
- **Immuabilité :** une fois créée, les données descriptives d'une carte (ville, pays, description, image) ne sont plus modifiables. Seuls le propriétaire, le statut, le nombre de recommandations et le badge évoluent, par les actions décrites ci-dessous.
- **Acceptations automatiques :** légitimation, revendication (par un utilisateur légitimé) et authentification sont acceptées automatiquement dès que leurs conditions sont remplies.
- **Limite de connexions :** 20 utilisateurs connectés simultanément.
- **Valeurs :**
  - valeur d'une carte = nombre de ses recommandations actives ;
  - valeur d'un utilisateur = somme des valeurs des cartes qu'il possède + recommandations reçues, calculée à la demande.
- **Limites des champs (en octets UTF-8) :** pseudo 32 (non vide), ville 60, pays 60, description 300, image 200. Les caractères de contrôle sont refusés et le caractère `|` est interdit dans les champs.
- **Format des erreurs :** `ERROR|<code>|<message>`. Les erreurs sont affichées par le client sans bloquer l'interface.

| Code | Signification |
|---|---|
| 400 | Syntaxe invalide, commande inconnue, argument manquant ou trop long |
| 403 | Droits insuffisants (non légitimé, recommandation de sa propre carte, vote d'un créateur de l'une des deux cartes, requête avant connexion, identifiants invalides) |
| 404 | Carte, battle ou utilisateur introuvable |
| 408 | Connexion expirée (aucune identification dans les 30 secondes) |
| 409 | Conflit avec l'état (déjà recommandée, aucune recommandation à répudier, vote déjà enregistré, déjà légitimé, déjà authentifiée, déjà propriétaire, pseudo déjà connecté) |
| 410 | Utilisateur indisponible (déconnecté) |
| 422 | Action impossible dans l'état de l'objet (carte archivée, carte déjà engagée dans une battle, deux cartes identiques, battle terminée ou vote hors délai, vote pour une carte hors de la battle) |
| 500 | Erreur interne inattendue |
| 503 | Serveur complet ou en cours d'arrêt |

---

## 4. Cas d'utilisation côté serveur

### UC01. Démarrer le serveur

- **Acteur :** Administrateur
- **Préconditions :** l'adresse IP, le port et les paramètres de connexion à PostgreSQL sont configurés.
- **Scénario nominal :**
  1. L'administrateur lance le serveur sur la VM Azure.
  2. Le serveur exécute UC02 (initialisation ou chargement de la blockchain), puis UC03 (vérification de cohérence).
  3. Il démarre le thread console et le thread timer des battles.
  4. Il ouvre la socket d'écoute et attend les clients.
- **Erreurs :** si le port est déjà utilisé, le serveur affiche l'erreur et s'arrête sans démarrer.

### UC02. Initialiser ou charger la blockchain

- **Acteur :** Serveur
- **Scénario nominal :**
  1. Le serveur se connecte à PostgreSQL et cherche une sauvegarde de la blockchain.
  2. Si elle existe, les blocs sont chargés en mémoire dans l'ordre, puis le contexte est restauré (UC18).
  3. Sinon, le serveur crée une nouvelle blockchain dont le premier bloc, `genesis`, a un hash précédent nul, et l'enregistre en base.
- **Base de données indisponible ou en erreur :**
  - au démarrage, le serveur considère qu'aucun contexte de sauvegarde n'existe. Il crée une nouvelle chaîne en mémoire et fonctionne en **mode sans persistance** pour toute la session, ce que la console signale ;
  - en cours de session, si l'écriture d'un bloc échoue, l'action reste acceptée. Le bloc est conservé en attente, puis écrit en base dès qu'elle redevient disponible, dans l'ordre.

### UC03. Vérifier la cohérence de la blockchain

- **Acteur :** Administrateur (commande `verify` sur la console), ou Serveur (automatique au démarrage)
- **Scénario nominal :** le serveur contrôle la chaîne :
  1. le bloc genesis, avec un hash précédent nul ;
  2. la continuité des index ;
  3. la validité du hash de chaque bloc (recalcul SHA-256), ce qui détecte une **donnée modifiée frauduleusement** ;
  4. la cohérence du hash précédent avec le hash du bloc précédent ;
  5. le respect de la preuve de travail (4 zéros en tête).
- **Résultat :** « chaîne valide », ou l'index du premier bloc invalide avec la nature de l'anomalie.
- **Au démarrage :** si la chaîne chargée est invalide, le serveur affiche l'anomalie et **s'arrête** (code de sortie 2). Il ne restaure pas un contexte construit sur une chaîne falsifiée.
- **À la demande :** la vérification relit la base et la compare à la chaîne en mémoire, ce qui détecte une modification faite directement en base pendant que le serveur tourne.
- **Restriction :** cette action n'est jamais accessible aux clients.

### UC04. Arrêter proprement le serveur

- **Acteur :** Administrateur
- **Déclenchement :** commande `stop` sur la console du serveur, ou signal `SIGINT` / `SIGTERM`.
- **Scénario nominal :**
  1. Le serveur arrête d'accepter les connexions (la socket d'écoute est fermée, le port est libéré). Les nouvelles tentatives reçoivent 503.
  2. Il envoie `SERVER_SHUTDOWN` à chaque client connecté.
  3. Chaque thread client termine sa requête en cours, y compris un minage déjà lancé, puis ferme sa socket.
  4. Les threads timer et console s'arrêtent. Les battles encore ouvertes ne sont **pas** résolues de force : elles reprendront au redémarrage.
  5. Le serveur écrit en base les blocs éventuellement en attente, puis ferme la connexion PostgreSQL.
  6. Il libère la mémoire (blockchain, état, table des clients) et détruit les verrous, puis quitte avec le code 0.
- **Garantie :** toute action acceptée avant l'arrêt est déjà inscrite dans un bloc, et sauvegardée en base si elle était disponible.

### UC18. Restaurer le contexte de travail

- **Acteur :** Serveur
- **Déclenchement :** au démarrage, lorsqu'une sauvegarde existe (via UC02).
- **Scénario nominal :** les blocs sont rejoués dans l'ordre sur un état vide, ce qui reconstruit :
  - les cartes actives et archivées, avec leurs propriétaires courants et leur badge ;
  - les recommandations actives et répudiées, et les valeurs des cartes ;
  - les battles, votes, légitimations, revendications et authentifications.
- **Battles à la reprise :** le thread timer traite aussitôt, selon les règles de UC13, les battles dont l'échéance est passée pendant l'arrêt. Les autres reprennent avec leur temps restant.
- **Cohérence :** la blockchain fait foi. Si les tables d'état de la base ne correspondent pas à l'état reconstruit, elles sont reconstruites depuis la chaîne.

---

## 5. Cas d'utilisation côté utilisateur

### UC05. Se connecter

- **Acteur :** Utilisateur
- **Préconditions :** le client connaît l'adresse IP et le port du serveur, et le serveur est démarré.
- **Scénario nominal :**
  1. L'utilisateur saisit l'adresse IP, le port, son pseudo et son mot de passe.
  2. Le client ouvre la socket TCP de façon asynchrone, sans figer l'interface, puis envoie `LOGIN`.
  3. Le serveur accepte la connexion si la limite de 20 utilisateurs n'est pas atteinte.
  4. Si le pseudo est **nouveau**, le compte est créé (inscription) avec le mot de passe fourni, et l'inscription est inscrite dans un bloc. Sinon, le serveur vérifie le mot de passe.
  5. Le serveur exécute UC06 et le client affiche son tableau de bord.
- **Règles :**
  - un mot de passe est obligatoire pour se connecter ;
  - le mot de passe n'est jamais placé dans la blockchain, il est conservé haché hors de celle-ci ;
  - tant que l'utilisateur n'est pas identifié, toute autre requête est refusée.
- **Erreurs :**
  - 503 « Serveur complet » : la limite de 20 utilisateurs est atteinte, ou le serveur s'arrête ;
  - 408 « Connexion expirée » : aucun `LOGIN` reçu dans les 30 secondes, la connexion est fermée et la place libérée ;
  - 409 : le pseudo est déjà connecté ;
  - 403 : mot de passe incorrect, ou requête envoyée avant `LOGIN` ;
  - 400 : pseudo vide ou trop long.

### UC06. Reconstituer le contexte d'un utilisateur connecté

- **Acteur :** Serveur
- **Déclenchement :** après un `LOGIN` accepté, par la requête `GET_CONTEXT`.
- **Scénario nominal :** le serveur extrait de l'état en mémoire, qui est exactement le résultat du parcours de la blockchain, le contexte de l'utilisateur : cartes créées et possédées, recommandations données et reçues, battles en cours ou terminées, légitimations, revendications et authentifications associées.
- **Cas particulier :** un utilisateur sans aucune donnée reçoit un contexte vide.
- **Remarque :** les consultations ne créent aucun bloc et n'attendent pas les écritures en cours.

### UC07. Créer une carte

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur connecté et identifié.
- **Scénario nominal :**
  1. L'utilisateur saisit la ville, le pays, la description et éventuellement une image (URL http ou https).
  2. Le serveur vérifie les données : champs obligatoires renseignés, longueurs maximales respectées, taille de l'action compatible avec un bloc.
  3. Le serveur génère l'identifiant unique de la carte.
  4. La carte est créée `ACTIVE`, avec l'utilisateur pour créateur et propriétaire, sans recommandation ni badge.
  5. L'action est minée et inscrite en blockchain, puis sauvegardée en base.
  6. Le client reçoit la carte et ferme le formulaire. Les autres clients sont informés.
- **Règles :** pas de limite du nombre de cartes par utilisateur ; la carte est immuable après création.
- **Erreurs :** 400 « Arguments manquants » ou « Champ trop long » (le formulaire reste ouvert pour correction).

### UC08. Recommander une carte

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur connecté et identifié ; la carte est `ACTIVE`.
- **Scénario nominal :**
  1. L'utilisateur demande à recommander la carte.
  2. Le serveur vérifie les règles ci-dessous.
  3. La recommandation devient active et la valeur de la carte augmente de 1.
  4. L'action est inscrite en blockchain. Les clients concernés sont informés.
- **Règles :**
  - un utilisateur ne peut pas recommander sa propre carte ;
  - une seule recommandation active par couple (utilisateur, carte) ;
  - après une répudiation, l'utilisateur peut recommander de nouveau la carte.
- **Erreurs :** 404 « Carte introuvable » ; 422 : carte archivée ; 409 « Déjà recommandée » ; 403 : recommandation de sa propre carte.

### UC09. Répudier une recommandation

- **Acteur :** Utilisateur
- **Préconditions :** l'utilisateur a une recommandation active sur la carte.
- **Scénario nominal :**
  1. L'utilisateur demande la répudiation.
  2. La recommandation cesse de contribuer à la valeur de la carte, qui diminue de 1.
  3. L'action est inscrite en blockchain. L'historique de la recommandation reste présent dans la blockchain.
- **Erreurs :** 409 « Aucune recommandation à répudier » ; 404 « Carte introuvable ».

### UC10. Consulter son contexte

- **Acteur :** Utilisateur
- **Scénario nominal :** l'interface affiche :
  - les cartes créées et possédées ;
  - les cartes recommandées par l'utilisateur et les recommandations reçues par ses cartes ;
  - les utilisateurs connectés ;
  - les battles en cours ou terminées ;
  - les cartes authentifiées et revendiquées ;
  - la valeur des cartes et des utilisateurs.
- **Remarque :** les demandes de consultation (`GET_CONTEXT`, `LIST_CARDS`, `LIST_USERS`) ne créent pas de bloc. L'interface est tenue à jour par les messages que le serveur pousse après chaque action validée.

### UC11. Lancer une battle

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur connecté et identifié ; deux cartes `ACTIVE` distinctes.
- **Scénario nominal :**
  1. L'utilisateur choisit deux cartes et demande une battle.
  2. Le serveur vérifie les règles ci-dessous et l'accepte automatiquement.
  3. La battle est inscrite en blockchain. Son vote est ouvert pendant **60 secondes**.
  4. Les clients connectés sont informés.
- **Règles :**
  - une battle oppose exactement deux cartes ;
  - aucune contrainte de proximité entre les cartes ;
  - une carte ne peut être engagée que dans une seule battle à la fois ;
  - l'utilisateur n'a pas besoin de posséder l'une des cartes.
- **Erreurs :** 404 « Carte introuvable » ; 422 : carte archivée, carte déjà engagée dans une battle, ou deux cartes identiques.

### UC12. Voter dans une battle

- **Acteur :** Utilisateur
- **Préconditions :** battle en cours ; utilisateur connecté et identifié, non créateur de l'une des deux cartes.
- **Scénario nominal :**
  1. L'utilisateur vote pour l'une des deux cartes.
  2. Le serveur vérifie le vote et met à jour le score.
  3. Le vote est inscrit en blockchain. Les clients voient le score évoluer.
- **Règles :**
  - un seul vote par utilisateur et par battle ;
  - aucun nombre minimum de votants ;
  - tous les utilisateurs connectés peuvent voter, sauf les créateurs des deux cartes engagées ;
  - la clôture est décidée par le serveur. Le compte à rebours affiché par le client est indicatif.
- **Erreurs :**
  - 409 « Vote déjà enregistré » ;
  - 403 : l'utilisateur est créateur de l'une des deux cartes ;
  - 404 : battle introuvable ;
  - 422 : battle terminée, vote hors délai, ou carte qui ne fait pas partie de la battle.

### UC13. Appliquer le résultat d'une battle

- **Acteur :** Serveur (thread timer)
- **Déclenchement :** à l'échéance des 60 secondes. Le timer se réveille chaque seconde. Le bloc de résultat n'a pas d'auteur utilisateur : il est produit par le serveur.
- **Scénario nominal selon le résultat :**

| Situation | Traitement |
|---|---|
| Une carte a plus de votes | Elle gagne |
| Égalité avec au moins un vote | La battle est **relancée** pour une nouvelle période de 60 secondes |
| 5 égalités consécutives | **Tirage au sort** : la carte tirée gagne |
| Aucun vote | La battle est **annulée**, aucune carte n'est modifiée |

- **Effets pour la carte gagnante :**
  1. elle récupère les recommandations **actives** de la carte perdante (traitées dans l'ordre alphabétique des pseudos pour que le rejeu soit déterministe) ;
  2. si un utilisateur recommandait déjà les deux cartes, son soutien n'est compté qu'une fois ;
  3. une recommandation transférée se comporte ensuite comme une recommandation directe (son auteur peut la répudier) ;
  4. elle reste `ACTIVE` et conserve son propriétaire, ses légitimations et son authentification.
- **Effets pour la carte perdante :**
  1. ses recommandations sont transférées, sa valeur tombe à 0 ;
  2. elle est **archivée**, définitivement ;
  3. son badge « Vérifié » est retiré ;
  4. elle reste consultable avec son historique, mais ne peut plus être recommandée, engagée dans une battle, légitimée, revendiquée, authentifiée (422). Ses légitimations et revendications passées restent dans l'historique sans donner de droit.
- **Blockchain :** chaque issue est inscrite dans un bloc. Aucun bloc précédent n'est supprimé.

### UC14. Demander une légitimation

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur connecté et identifié ; carte `ACTIVE`.
- **Scénario nominal :**
  1. L'utilisateur déclare être le « porteur » de la ville représentée par la carte, sans aucune vérification d'identité réelle.
  2. Le serveur accepte automatiquement.
  3. L'utilisateur devient légitimé pour cette carte, ce qui lui ouvre la revendication et l'authentification.
  4. L'action est inscrite en blockchain.
- **Erreurs :** 404 « Carte introuvable » ; 422 : carte archivée ; 409 : déjà légitimé pour cette carte.

### UC15. Revendiquer une carte

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur légitimé pour cette carte ; carte `ACTIVE`.
- **Scénario nominal :**
  1. L'utilisateur demande la revendication.
  2. Le serveur contrôle la « transaction » : le demandeur est légitimé, n'est pas déjà propriétaire, et la carte n'est pas archivée. Il n'y a aucune contrepartie.
  3. Le demandeur devient propriétaire de la carte. Le créateur reste inchangé, et l'ancien propriétaire est conservé dans l'historique.
  4. L'action est inscrite en blockchain. Les cartes possédées des deux utilisateurs sont mises à jour.
- **Règles :** une carte peut être revendiquée plusieurs fois au fil du temps.
- **Erreurs :** une modalité non remplie entraîne un refus : le propriétaire ne change pas et aucun bloc n'est créé.
  - 403 : non légitimé pour cette carte ;
  - 409 : déjà propriétaire ;
  - 422 : carte archivée ;
  - 404 : carte introuvable.

### UC16. Authentifier une carte

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur légitimé pour cette carte ; carte `ACTIVE`.
- **Scénario nominal :**
  1. L'utilisateur demande l'authentification, possible à tout moment.
  2. Le serveur accepte automatiquement.
  3. La carte reçoit le badge **« Vérifié »**, sans effet sur sa valeur.
  4. L'action est inscrite en blockchain.
- **Règles :** une carte n'est authentifiée qu'une seule fois. Le badge est retiré si la carte perd une battle.
- **Erreurs :** 403 : non légitimé pour cette carte ; 409 : carte déjà authentifiée ; 422 : carte archivée ; 404 : carte introuvable.

### UC17. Se déconnecter

- **Acteur :** Utilisateur (volontaire), ou coupure réseau
- **Scénario nominal :**
  1. Le thread du client détecte la déconnexion (fermeture volontaire ou lecture en erreur).
  2. Le serveur libère la socket et retire le client de la table des clients, ce qui libère une place.
  3. L'utilisateur est marqué comme déconnecté et les autres clients en sont informés.
- **Garantie :** toutes les actions acceptées avant la déconnexion sont déjà inscrites en blockchain, et sauvegardées en base si elle est disponible.
- **Règle d'absence :**
  - toute action qui nécessite l'intervention d'un utilisateur déconnecté est refusée avec 410 « Utilisateur indisponible » ;
  - les votes déjà émis restent valables ;
  - une battle en cours continue normalement, car le timer ne dépend d'aucun client.
- **Côté client :** en cas de coupure ou d'arrêt du serveur, un message est affiché, puis retour à l'écran de connexion avec l'état local réinitialisé.

---

## 6. Traitement d'une demande et concurrence

### UC19. Traiter une demande d'action

- **Acteur :** Serveur
- **Scénario nominal :**
  1. **Réception :** le thread dédié au client lit la requête sur sa socket (par exemple `CLAIM|42`).
  2. **Décodage :** le parser découpe la requête, identifie la commande et contrôle le nombre et la validité des arguments (identifiants numériques, longueurs maximales, absence de caractères de contrôle). Une commande inconnue ou un argument invalide est refusé par 400, sans appeler la logique métier.
  3. **Règles métier :** le module contrôleur vérifie les règles sur l'état courant en mémoire. En cas de refus, une réponse `ERROR|<code>|<message>` est envoyée et rien n'est inscrit.
  4. **Inscription :** si l'action est valide, le serveur construit le bloc, le mine, l'enregistre en base dans une seule transaction avec ses effets, l'ajoute à la chaîne en mémoire et l'applique à l'état.
  5. **Réponse :** la réponse `OK_*` est envoyée au client, puis les messages d'état sont diffusés aux autres clients.
- **Concurrence :**
  - le serveur est multi-thread : un thread par client, plus un thread principal, un thread console et un thread timer, soit N + 3 threads pour N clients connectés ;
  - les écritures sont **sérialisées** : un seul bloc est produit à la fois, afin que chaque hash précédent désigne bien le dernier bloc ;
  - le minage (quelques dizaines de millisecondes à difficulté 4) retarde donc seulement les autres écritures, jamais l'acceptation des connexions, les consultations ni la lecture des requêtes des autres clients ;
  - ce nombre de threads se vérifie lors de la démonstration.

---

## 7. Hors périmètre

- Vérification d'identité réelle (la légitimation est simulée).
- Toute interface autre que les sockets TCP (aucune API REST).
- Blockchain distribuée sur plusieurs serveurs.
- Modification d'une carte après sa création.
- Arrêt du serveur ou vérification de la blockchain depuis un client.
