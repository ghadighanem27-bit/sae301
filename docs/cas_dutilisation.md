# Cas d'utilisation

Ce document décrit les cas d'utilisation de la plateforme de recommandations de villes. Il reprend les cas du cahier des charges, adaptés aux choix du groupe (voir `regles-metier.md`). Le serveur fait autorité : toutes les règles ci-dessous sont appliquées côté serveur, le client ne fait que demander des actions et afficher les résultats.

## 1. Acteurs

| Acteur | Description |
|---|---|
| **Utilisateur** | Utilisateur humain connecté via le client JavaFX, identifié par son pseudo. |
| **Serveur** | Processus C unique, multitâche. Il valide les actions, mine les blocs et sauvegarde dans PostgreSQL. |
| **Administrateur** | Personne qui démarre, arrête le serveur et lance la vérification manuelle de la blockchain. |

Le client automatique (bot) et le partage ciblé sont abandonnés : ils n'apparaissent dans aucun cas d'utilisation.

## 2. Vue d'ensemble

```mermaid
flowchart LR
    U([Utilisateur])
    A([Administrateur])

    subgraph Plateforme
        UC05(Se connecter)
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
        UC03(Vérifier la cohérence de la blockchain)
        UC04(Arrêter proprement le serveur)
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
    UC11 -. include .-> UC12
    UC12 -. include .-> UC13
    UC05 -. include .-> UC06(Reconstituer le contexte)
```

## 3. Règles transverses

- **Blockchain privée :** un seul serveur, SHA-256, preuve de travail de **difficulté 4** (le hash commence par 4 zéros hexadécimaux).
- **Inscription en blockchain :** seules les actions **validées** sont inscrites, chacune dans un nouveau bloc. Une action refusée n'est jamais inscrite. Rien n'est jamais supprimé de la blockchain.
- **Minage non bloquant :** le minage d'un bloc pour un client ne bloque pas le traitement des autres clients.
- **Immuabilité des cartes :** une fois créée, les données descriptives d'une carte (ville, pays, description, image) ne sont plus modifiables. Seuls son propriétaire, son statut, son nombre de recommandations et son badge évoluent, par les actions prévues ci-dessous.
- **Statuts d'une carte :** `ACTIVE` ou `ARCHIVEE`. L'archivage est définitif.
- **Acceptations automatiques :** les battles, légitimations et revendications (par un utilisateur légitimé) sont acceptées automatiquement par le serveur.
- **Connexions simultanées :** limitées à **20 utilisateurs**.
- **Format d'erreur :** `ERROR|<code>|<message>`, avec les codes définis dans `regles-metier.md` §12 (400, 403, 404, 408, 409, 410, 422, 503). Les erreurs sont affichées par le client sans bloquer l'interface.
- **Sans limite :** le nombre de cartes actives par utilisateur n'est pas limité.

---

## 4. Cas d'utilisation côté serveur

### UC01. Démarrer le serveur

- **Acteur :** Administrateur
- **Préconditions :** le serveur est arrêté, une adresse IP et un port sont configurés.
- **Scénario nominal :**
  1. L'administrateur lance le serveur (VM Azure).
  2. Le serveur exécute UC02 (initialiser ou charger la blockchain).
  3. Le serveur exécute UC03 (vérification automatique de la cohérence).
  4. Le serveur ouvre sa socket d'écoute et attend les clients.
- **Erreurs :** port déjà utilisé, le serveur ne démarre pas et affiche l'erreur.

### UC02. Initialiser ou charger la blockchain

- **Acteur :** Serveur
- **Scénario nominal :**
  1. Le serveur consulte PostgreSQL à la recherche d'une sauvegarde.
  2. Si elle existe, la blockchain est chargée en mémoire (RAM) et le contexte est restauré (UC18).
  3. Sinon, le serveur crée une nouvelle blockchain dont le premier bloc, `genesis`, a un hash précédent nul.
- **Cas particulier :** si la base de données est indisponible ou en erreur, le serveur considère qu'aucun contexte de sauvegarde n'existe et crée une nouvelle blockchain.

### UC03. Vérifier la cohérence de la blockchain

- **Acteur :** Administrateur, ou Serveur (automatique)
- **Déclenchement :** automatiquement au démarrage, et manuellement à tout moment.
- **Scénario nominal :** le serveur parcourt tous les blocs et contrôle :
  1. la validité du hash de chaque bloc (recalcul SHA-256) ;
  2. la cohérence du hash précédent avec le hash du bloc précédent ;
  3. le respect de la preuve de travail (4 zéros en tête du hash) ;
  4. l'absence de donnée modifiée frauduleusement (un hash recalculé différent du hash stocké).
- **Résultat :** « blockchain cohérente », ou l'identification du premier bloc altéré.
- **Remarque :** ce cas sert à la démonstration (modification d'une donnée en base, puis détection).

### UC04. Arrêter proprement le serveur

- **Acteur :** Administrateur
- **Scénario nominal :**
  1. L'administrateur demande l'arrêt.
  2. Le serveur arrête d'accepter de nouvelles connexions.
  3. Il termine ou interrompt proprement les traitements en cours, notifie et déconnecte les clients.
  4. Il libère les ressources : sockets, threads, connexion PostgreSQL, mémoire de la blockchain.
- **Postcondition :** toutes les actions validées sont déjà dans la blockchain et en base, le redémarrage restaure donc le contexte.

---

## 5. Cas d'utilisation côté utilisateur

### UC05. Se connecter

- **Acteur :** Utilisateur
- **Préconditions :** le client connaît l'adresse IP et le port du serveur ; le serveur est démarré.
- **Scénario nominal :**
  1. L'utilisateur saisit l'IP, le port et son pseudo.
  2. Le client ouvre une socket TCP, de façon asynchrone (l'interface ne se ffige pas).
  3. Le serveur accepte la connexion (maximum 20 utilisateurs) et exécute UC06.
  4. Le client affiche son tableau de bord.
- **Erreurs :**
  - 503 « Serveur complet » : le maximum de 20 utilisateurs est atteint.
  - 408 « Connexion expirée » : timeout de connexion.

### UC06. Reconstituer le contexte d'un utilisateur connecté

- **Acteur :** Serveur
- **Scénario nominal :** à l'acceptation d'un client, le serveur parcourt la blockchain pour reconstituer : les cartes créées et possédées, les recommandations données et reçues, les battles en cours ou terminées, les légitimations, revendications et authentifications associées.
- **Cas particulier :** si aucun bloc ne concerne l'utilisateur, son contexte est vide.

### UC07. Créer une carte

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur connecté.
- **Scénario nominal :**
  1. L'utilisateur saisit la ville, le pays, la description et éventuellement une image.
  2. Le serveur contrôle les données : titre (ville), description et pays obligatoires, taille totale compatible avec un bloc (256 caractères).
  3. Le serveur génère l'identifiant unique de la carte.
  4. La carte est créée avec le statut `ACTIVE`, avec pour propriétaire et créateur l'utilisateur demandeur.
  5. L'action est minée et inscrite en blockchain (bloc `CREATE`), puis sauvegardée.
  6. Le client reçoit la carte et ferme le formulaire.
- **Règles :**
  - pas de limite du nombre de cartes par utilisateur ;
  - plusieurs cartes peuvent représenter la même ville ;
  - la carte est immuable après création.
- **Erreurs :** 400 « Arguments manquants » ou données trop longues (le formulaire reste ouvert pour correction).

### UC08. Recommander une carte

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur connecté ; la carte est `ACTIVE`.
- **Scénario nominal :**
  1. L'utilisateur demande à recommander la carte.
  2. Le serveur vérifie les règles ci-dessous.
  3. La recommandation devient active et la valeur de la carte est recalculée (valeur = nombre de recommandations actives).
  4. L'action est inscrite en blockchain (bloc `RECOMMEND`).
- **Règles :**
  - un utilisateur ne peut pas recommander une carte qu'il possède ;
  - une seule recommandation active par couple (utilisateur, carte) ;
  - après une répudiation, l'utilisateur peut recommander de nouveau la carte.
- **Erreurs :**
  - 404 « Carte introuvable » ;
  - 422 « Carte(s) non éligible(s) » : carte archivée ;
  - 409 « Déjà recommandée » ;
  - 403 « Action refusée » : l'utilisateur est propriétaire de la carte.

### UC09. Répudier une recommandation

- **Acteur :** Utilisateur
- **Préconditions :** l'utilisateur a une recommandation active sur la carte.
- **Scénario nominal :**
  1. L'utilisateur demande la répudiation.
  2. La recommandation cesse de contribuer à la valeur de la carte, qui est recalculée.
  3. L'action est inscrite en blockchain (bloc `REPUDIATE`). L'historique de la recommandation reste présent dans la blockchain.
- **Erreurs :** 409 « Aucune recommandation à répudier » ; 404 « Carte introuvable ».

### UC10. Consulter son contexte

- **Acteur :** Utilisateur
- **Scénario nominal :** l'interface affiche :
  - les cartes créées et possédées ;
  - les cartes recommandées par l'utilisateur ;
  - les recommandations reçues par ses cartes ;
  - les utilisateurs connectés ;
  - les battles en cours ou terminées ;
  - les cartes authentifiées et revendiquées ;
  - la valeur des cartes et des utilisateurs.
- **Règle :** valeur d'un utilisateur = somme des valeurs de ses cartes possédées + recommandations reçues.

### UC11. Lancer une battle

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur connecté ; deux cartes `ACTIVE` distinctes.
- **Scénario nominal :**
  1. L'utilisateur choisit deux cartes et demande une battle.
  2. Le serveur vérifie les règles ci-dessous et accepte automatiquement.
  3. La battle est inscrite en blockchain (bloc `BATTLE_START`) et son vote est ouvert pendant **60 secondes**.
  4. Les clients connectés sont informés.
- **Règles :**
  - une battle oppose exactement **deux** cartes ;
  - aucune contrainte de proximité : les cartes peuvent être de n'importe quel pays, ou de la même ville ;
  - une carte ne peut être engagée que dans **une seule battle à la fois** ;
  - l'utilisateur n'a pas besoin de posséder l'une des cartes.
- **Erreurs :**
  - 404 « Carte introuvable » ;
  - 422 « Carte(s) non éligible(s) » : carte archivée ou déjà engagée dans une battle, ou les deux cartes sont identiques.

### UC12. Voter dans une battle

- **Acteur :** Utilisateur
- **Préconditions :** battle en cours ; utilisateur connecté, non créateur de l'une des deux cartes.
- **Scénario nominal :**
  1. L'utilisateur vote pour l'une des deux cartes.
  2. Le serveur enregistre le vote et met à jour le score.
  3. Le vote est inscrit en blockchain (bloc `VOTE`).
- **Règles :**
  - **1 vote par utilisateur** et par battle ;
  - aucun nombre minimum de votants ;
  - le vote se ferme à l'expiration des 60 secondes (le serveur reste seul à décider de la clôture ; le compte à rebours du client est indicatif).
- **Erreurs :**
  - 409 « Vote déjà enregistré » ;
  - 403 « Action refusée » : l'utilisateur est créateur d'une des deux cartes ;
  - 422 : battle terminée ou vote hors délai.

### UC13. Appliquer le résultat d'une battle

- **Acteur :** Serveur
- **Déclenchement :** à l'expiration des 60 secondes.
- **Scénario nominal selon le résultat :**

| Situation | Traitement |
|---|---|
| Une carte a plus de votes | Elle gagne (voir ci-dessous) |
| Égalité avec au moins un vote | La battle est **relancée automatiquement** (nouvelle période de 60 secondes) |
| 5 égalités consécutives | **Tirage au sort** entre les deux cartes, la carte tirée gagne |
| Aucun vote (0 à 0) | La battle est **annulée** : aucune carte perdante, aucun archivage |

- **Effets pour la carte gagnante :**
  1. elle récupère les recommandations **actives** de la carte perdante, sa valeur est recalculée ;
  2. les légitimations, revendications et authentifications de la carte perdante sont conservées mais **rattachées à la carte gagnante**.
- **Effets pour la carte perdante :**
  1. elle perd ses recommandations (transférées) ;
  2. elle est **archivée**, définitivement ;
  3. elle perd son statut d'authentification propre (rattaché à la gagnante) ;
  4. elle ne peut plus être recommandée, légitimée, revendiquée ni engagée dans une battle.
- **Blockchain :** le résultat est inscrit (bloc `BATTLE_RESULT`, ou `BATTLE_CANCEL` en cas d'annulation). Aucun bloc précédent n'est supprimé.

### UC14. Demander une légitimation

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur connecté ; carte `ACTIVE`.
- **Scénario nominal :**
  1. L'utilisateur déclare être le « porteur » (par exemple le maire) de la ville de la carte, sans vérification d'identité réelle.
  2. Le serveur accepte automatiquement.
  3. L'utilisateur devient « légitimé » pour cette carte. Cela lui ouvre l'accès à la revendication et à l'authentification.
  4. L'action est inscrite en blockchain (bloc `LEGITIMATE`).
- **Erreurs :**
  - 404 « Carte introuvable » ;
  - 422 « Carte(s) non éligible(s) » : carte archivée ;
  - 409 : l'utilisateur est déjà légitimé pour cette carte (code à ajouter dans `regles-metier.md`).

### UC15. Revendiquer une carte

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur légitimé pour cette carte ; carte `ACTIVE`.
- **Scénario nominal :**
  1. L'utilisateur demande la revendication.
  2. Le serveur accepte automatiquement (aucune contrepartie).
  3. L'utilisateur devient le nouveau propriétaire de la carte ; le créateur reste inchangé.
  4. L'action est inscrite en blockchain (bloc `CLAIM`).
  5. Les cartes possédées de l'ancien et du nouveau propriétaire sont mises à jour.
- **Erreurs :**
  - 403 « Non légitimé pour cette carte » : la demande est rejetée, **aucun bloc n'est créé** et le propriétaire ne change pas ;
  - 404 « Carte introuvable » ;
  - 422 « Carte(s) non éligible(s) » : carte archivée ;
  - 409 : l'utilisateur est déjà propriétaire (code à ajouter dans `regles-metier.md`).

### UC16. Authentifier une carte

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur légitimé pour cette carte ; carte `ACTIVE`.
- **Scénario nominal :**
  1. L'utilisateur demande l'authentification, possible à tout moment.
  2. Le serveur accepte automatiquement.
  3. La carte reçoit le badge **« Vérifié »**, sans effet sur sa valeur.
  4. L'action est inscrite en blockchain (bloc `AUTHENTICATE`).
- **Erreurs :**
  - 403 « Non légitimé pour cette carte » ;
  - 404 « Carte introuvable » ;
  - 422 « Carte(s) non éligible(s) » : carte archivée ;
  - 409 : carte déjà authentifiée (code à ajouter dans `regles-metier.md`).

### UC17. Se déconnecter

- **Acteur :** Utilisateur (volontaire), ou coupure réseau
- **Scénario nominal :**
  1. Le client ferme sa socket (ou le serveur détecte la fermeture).
  2. Le serveur libère la socket et les ressources associées.
  3. L'utilisateur est marqué comme déconnecté pour les autres clients.
- **Garanties :** toutes les actions acceptées avant la déconnexion sont déjà inscrites en blockchain et sauvegardées en base.
- **Règle d'absence :**
  - les actions qui nécessitent l'intervention d'un utilisateur déconnecté sont refusées avec 410 « Utilisateur indisponible » ;
  - les votes déjà émis par cet utilisateur restent valables ;
  - une battle en cours continue normalement.
- **Côté client :** en cas de coupure, un message est affiché puis retour à l'écran de connexion, avec l'état local réinitialisé.

### UC18. Restaurer le contexte de travail

- **Acteur :** Serveur
- **Déclenchement :** au démarrage (via UC02), lorsqu'une sauvegarde existe.
- **Scénario nominal :** à partir de la blockchain sauvegardée, le serveur reconstruit :
  - les cartes actives et archivées ;
  - les propriétaires courants ;
  - les recommandations données et reçues (les recommandations répudiées sont prises en compte) ;
  - les valeurs des cartes ;
  - les battles, légitimations, revendications et authentifications.
- **Cohérence :** la blockchain reste la référence ; les tables d'état courant de PostgreSQL doivent pouvoir être reconstruites à partir de son historique.

---

## 6. Traitement concurrent et erreurs transverses

### UC19. Traiter une demande d'action

- **Acteur :** Serveur
- **Scénario nominal :**
  1. Le module réseau reçoit la requête (par exemple `CLAIM|42`) et la transmet au module protocole (parser).
  2. Le parser décode la requête et appelle la fonction métier correspondante.
  3. Le module métier vérifie les règles.
  4. Si l'action est valide, elle est minée, inscrite en blockchain et sauvegardée en base. La réponse `OK_...` est renvoyée au client.
  5. Sinon, une réponse `ERROR|<code>|<message>` est renvoyée et **rien n'est inscrit** en blockchain.
- **Concurrence :** les demandes des clients sont exécutées en parallèle. Un calcul de minage pour un client ne bloque pas les autres.

| Catégorie | Exemples | Codes |
|---|---|---|
| Protocole | séparateur `\|` manquant, commande inconnue, arguments manquants | 400 |
| Métier | carte introuvable, droits insuffisants, déjà recommandée, vote déjà enregistré, carte non éligible, non légitimé | 403, 404, 409, 422 |
| Réseau | serveur complet, utilisateur indisponible, timeout | 503, 410, 408 |

---

## 7. Hors périmètre

- Client automatique (bot).
- Partage ciblé (abandonné).
- Statut de carte `INACTIVE` (seuls `ACTIVE` et `ARCHIVEE` existent).
- Modification d'une carte après création.
- Vérification d'identité réelle.
- Toute interface autre que les sockets TCP (aucune API REST).
- Blockchain distribuée sur plusieurs serveurs.
