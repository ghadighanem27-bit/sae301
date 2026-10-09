# Cas d'utilisation

Ce document décrit les cas d'utilisation de la plateforme de recommandations de villes. Il reprend les cas du cahier des charges, précisés par les choix d'architecture du serveur et du client. Le serveur fait autorité : toutes les règles ci-dessous sont appliquées côté serveur, le client ne fait que demander des actions et afficher les résultats.

Les cas sont regroupés par acteur (serveur au §4, utilisateur au §5, traitement des demandes au §6) ; leur numérotation suit la vue d'ensemble et ne suit donc pas strictement l'ordre du document.

## 1. Acteurs

| Acteur | Description |
|---|---|
| **Utilisateur** | Utilisateur humain connecté via le client JavaFX, identifié par son pseudo et protégé par un mot de passe. |
| **Serveur** | Processus C unique et multi-thread. Il valide les actions, mine les blocs et les sauvegarde dans PostgreSQL. |
| **Administrateur** | Personne qui démarre le serveur et agit depuis sa **console** (arrêt, vérification de la blockchain, reconstruction des tables dérivées). Aucun client ne peut effectuer ces actions. |
| **Timer du serveur** | Thread interne du serveur qui clôture les battles échues (UC13). Les blocs qu'il produit ont pour auteur `SERVEUR`. |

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

## 3. Règles transverses

- **Blockchain privée :** un seul serveur, SHA-256, preuve de travail de **difficulté 4** (le hash commence par quatre zéros hexadécimaux).
- **Une action validée, un bloc :** seules les actions validées sont inscrites, chacune dans son propre bloc. Un refus de validation intervient toujours **avant** le minage : aucun bloc n'est créé, l'état n'est pas modifié et aucun message n'est envoyé aux autres clients. Seul un échec d'écriture en base (500) survient après le minage : le bloc miné est alors abandonné, avec les mêmes effets (aucun bloc ajouté à la chaîne, état inchangé). Rien n'est jamais supprimé de la blockchain.
- **Auteur des actions :** l'auteur de chaque action est le pseudo du client connecté, enregistré dans le bloc. Les blocs produits par le serveur (genesis, résultat et relance de battle) ont pour auteur le pseudo réservé `SERVEUR` (RM-07).
- **Statuts d'une carte :** `ACTIVE`, `INACTIVE` ou `ARCHIVEE` (RM-06). `INACTIVE` est une désactivation volontaire du propriétaire, réversible (UC20, UC21). L'archivage est définitif.
- **Immuabilité :** une fois créée, les données descriptives d'une carte (titre, ville, pays, description, image et crédit de l'image) ne sont plus modifiables. Seuls le propriétaire, le statut, le nombre de recommandations et le badge évoluent, par les actions décrites ci-dessous.
- **Acceptations automatiques :** légitimation, revendication (par un utilisateur légitimé) et authentification sont acceptées automatiquement dès que leurs conditions sont remplies.
- **Limite de connexions :** 20 utilisateurs connectés simultanément.
- **Valeurs :**
  - valeur d'une carte = nombre de ses recommandations actives ;
  - valeur d'un utilisateur = somme des valeurs des cartes dont il est propriétaire courant, calculée à la demande (les recommandations reçues sont déjà comprises dans la valeur des cartes, RM-13).
- **Limites des champs (RM-01, RM-07), exprimées en caractères :** pseudo 3 à 32 (`A-Z a-z 0-9 _ . -`), mot de passe 8 à 64, titre 60, ville 60, pays 60, description 400, URL de l'image 200 (`http(s)`), crédit de l'image 100 (obligatoire si une image est fournie, interdit sinon). L'action sérialisée ne dépasse pas **1023 octets UTF-8**. Les caractères de contrôle sont refusés et le caractère `|` est interdit dans les champs : aucun échappement n'est nécessaire.
- **Format des erreurs :** `ERROR|<code>|<message>`. Les erreurs sont affichées par le client sans bloquer l'interface.

| Code | Signification |
|---|---|
| 400 | Syntaxe invalide, commande inconnue ou nombre d'arguments incorrect |
| 401 | Connexion requise ou identifiants invalides |
| 403 | Droits insuffisants (action refusée, non légitimé, vote interdit) |
| 404 | Carte ou battle introuvable |
| 408 | Délai dépassé (aucune identification dans les 60 secondes) |
| 409 | Conflit avec l'état (déjà recommandée, aucune recommandation à répudier, vote déjà enregistré, battle terminée, battle déjà en cours, déjà légitimé, légitimé pour une autre ville, déjà authentifiée, déjà propriétaire, carte déjà active, pseudo déjà utilisé ou déjà connecté) |
| 422 | Données invalides ou carte non éligible (carte non active, carte archivée, cartes non éligibles, carte hors battle) |
| 500 | Erreur interne, y compris base de données indisponible lors d'une action à inscrire |
| 503 | Serveur complet, en cours d'arrêt ou service indisponible |

Ce jeu de codes est exclusif (RM-31) et l'ordre des contrôles est celui de RM-29.

---

## 4. Cas d'utilisation côté serveur

### UC01. Démarrer le serveur

- **Acteur :** Administrateur
- **Préconditions :** l'adresse IP, le port et les paramètres de connexion à PostgreSQL sont configurés.
- **Scénario nominal :**
  1. L'administrateur lance le serveur sur la VM Azure.
  2. Le serveur exécute UC02 (initialisation ou chargement de la blockchain), puis UC03 (vérification de cohérence) et, si elle réussit, UC18 (restauration du contexte).
  3. Il démarre le thread console et le thread timer des battles.
  4. Il ouvre la socket d'écoute et attend les clients.
- **Erreurs :** si le port est déjà utilisé, le serveur affiche l'erreur et s'arrête sans démarrer.

### UC02. Initialiser ou charger la blockchain

- **Acteur :** Serveur
- **Scénario nominal :**
  1. Le serveur se connecte à PostgreSQL et cherche une sauvegarde de la blockchain.
  2. Si elle existe, les blocs sont chargés en mémoire dans l'ordre. Le contexte n'est restauré (UC18) qu'après la vérification de la chaîne (UC03).
  3. Sinon, le serveur crée une nouvelle blockchain dont le premier bloc, `genesis`, a un hash précédent nul, et l'enregistre en base.
- **Base de données indisponible ou en erreur :**
  - au démarrage, le serveur considère qu'aucun contexte de sauvegarde n'existe. Il crée une nouvelle chaîne en mémoire (comptes vides compris) et fonctionne en **mode mémoire seule** pour toute la session : les actions sont validées sans être sauvegardées, la console et les clients en sont avertis, et le serveur n'écrit jamais en base même si elle redevient disponible (RM-26) ;
  - en cours de session (base disponible au démarrage), si l'écriture d'un bloc échoue, l'action est **refusée** par `ERROR|500|Erreur interne`, le bloc est abandonné et l'état reste inchangé : aucun bloc n'est mis en attente. Les consultations continuent. Si la fin d'une battle arrive pendant la panne, le timer retente l'inscription toutes les 5 secondes et les votes de cette battle sont refusés (RM-16, RM-26).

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
- **À la demande :** la vérification relit les blocs en base (en mode mémoire seule, elle porte sur la chaîne en mémoire) et signale le premier bloc invalide sans arrêter le serveur. Elle prend `chain_mutex` pendant la relecture, ce qui détecte une modification faite directement en base pendant que le serveur tourne mais fait attendre les écritures des clients. La commande console `rebuild` reconstruit de la même façon les tables dérivées depuis la blockchain vérifiée.
- **Restriction :** cette action n'est jamais accessible aux clients.

### UC04. Arrêter proprement le serveur

- **Acteur :** Administrateur
- **Déclenchement :** commande `stop` sur la console du serveur, ou signal `SIGINT` / `SIGTERM`.
- **Scénario nominal :**
  1. Le serveur arrête d'accepter les connexions (la socket d'écoute est fermée, le port est libéré). Les nouvelles tentatives reçoivent 503.
  2. Il envoie `SERVER_SHUTDOWN` à chaque client connecté.
  3. Chaque thread client termine sa requête en cours, y compris un minage déjà lancé, puis ferme sa socket. Toute nouvelle requête reçue entre-temps est refusée par `ERROR|503|Serveur en cours d'arrêt`. Le client fermant sa socket dès la réception de `SERVER_SHUTDOWN`, la réponse d'une requête en cours peut ne pas lui parvenir : l'action reste valide dans la blockchain et `GET_CONTEXT` la restitue à la reconnexion.
  4. Les threads timer et console s'arrêtent. Les battles encore ouvertes ne sont **pas** résolues de force : elles reprendront au redémarrage.
  5. Le serveur attend la fin de l'écriture en cours (aucun bloc n'est laissé à moitié inscrit), puis ferme la connexion PostgreSQL.
  6. Il libère la mémoire (blockchain, état, table des clients) et détruit les verrous, puis quitte avec le code 0.
- **Garantie :** toute action acceptée avant l'arrêt est déjà inscrite dans un bloc, et sauvegardée en base si elle était disponible.

### UC18. Restaurer le contexte de travail

- **Acteur :** Serveur
- **Déclenchement :** au démarrage, lorsqu'une sauvegarde existe et que la vérification (UC03) a réussi.
- **Scénario nominal :** les blocs sont rejoués dans l'ordre sur un état vide, ce qui reconstruit :
  - les cartes (actives, inactives et archivées), avec leurs propriétaires courants et leur badge ;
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
  2. Le client ouvre la socket TCP de façon asynchrone, sans figer l'interface.
  3. Le serveur accepte la connexion si la limite de 20 utilisateurs n'est pas atteinte (sinon il répond aussitôt 503, avant tout `LOGIN`).
  4. Le client envoie `LOGIN|pseudo|motDePasse`.
  5. Le serveur vérifie le pseudo et le mot de passe.
  6. Le client envoie `GET_CONTEXT`, le serveur exécute UC06 et le client affiche son tableau de bord.
- **Inscription :** un nouvel utilisateur crée d'abord son compte par `REGISTER|pseudo|motDePasse` (écran d'inscription), puis se connecte par `LOGIN`. Le serveur vérifie le pseudo et le mot de passe (RM-07), stocke le mot de passe haché avec un sel et répond `OK_REGISTER`. La création d'un compte n'est **pas** inscrite dans la blockchain (RM-09) et un `LOGIN` avec un pseudo inconnu ne crée aucun compte.
- **Règles :**
  - un mot de passe est obligatoire pour se connecter ;
  - le mot de passe n'est jamais placé dans la blockchain, il est conservé haché hors de celle-ci ;
  - tant que l'utilisateur n'est pas identifié, toute autre requête est refusée.
- **Erreurs :**
  - 503 « Serveur complet » : la limite de 20 utilisateurs est atteinte, ou le serveur s'arrête ;
  - 408 « Délai dépassé » : aucun `LOGIN` reçu dans les 60 secondes, la connexion est fermée et la place libérée ;
  - 409 : le pseudo est déjà connecté ;
  - 401 : pseudo inconnu ou mot de passe incorrect (« Identifiants invalides »), ou requête autre que `LOGIN` et `REGISTER` envoyée avant la connexion (« Connexion requise ») ;
  - 409 « Pseudo déjà utilisé » (`REGISTER`) ;
  - 422 « Données invalides » : pseudo ou mot de passe d'inscription non conforme.

### UC06. Reconstituer le contexte d'un utilisateur connecté

- **Acteur :** Serveur
- **Déclenchement :** après un `LOGIN` accepté, par la requête `GET_CONTEXT`.
- **Scénario nominal :** le serveur extrait de l'état en mémoire, qui est exactement le résultat du parcours de la blockchain, le contexte de l'utilisateur : cartes créées et possédées, recommandations données et reçues, battles en cours ou terminées, votes qu'il y a donnés, légitimations, revendications et authentifications associées.
- **Cas particulier :** un utilisateur sans aucune donnée reçoit un contexte vide.
- **Remarque :** les consultations ne créent aucun bloc et n'attendent pas les écritures en cours.

### UC07. Créer une carte

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur connecté et identifié.
- **Scénario nominal :**
  1. L'utilisateur saisit le titre, la ville, le pays, la description et éventuellement une image (URL http ou https) accompagnée de son crédit, obligatoire dès qu'une image est fournie.
  2. Le serveur vérifie les données : champs obligatoires renseignés, longueurs maximales respectées, taille de l'action compatible avec un bloc.
  3. Le serveur génère l'identifiant unique de la carte.
  4. La carte est créée `ACTIVE`, avec l'utilisateur pour créateur et propriétaire, sans recommandation ni badge.
  5. L'action est minée et inscrite en blockchain, puis sauvegardée en base.
  6. Le client reçoit la carte et ferme le formulaire. Les autres clients sont informés.
- **Règles :** pas de limite du nombre de cartes par utilisateur ; la carte est immuable après création.
- **Erreurs :** 400 « Arguments incorrects » ; 422 « Données invalides » (champ obligatoire absent, champ trop long, URL invalide, crédit d'image manquant ou sans image, caractère interdit, taille supérieure à 1023 octets). Le formulaire reste ouvert pour correction.

### UC08. Recommander une carte

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur connecté et identifié ; la carte est `ACTIVE`.
- **Scénario nominal :**
  1. L'utilisateur demande à recommander la carte.
  2. Le serveur vérifie les règles ci-dessous.
  3. La recommandation devient active et la valeur de la carte augmente de 1.
  4. L'action est inscrite en blockchain. Les clients concernés sont informés.
- **Règles :**
  - un utilisateur peut recommander n'importe quelle carte active, y compris la sienne (RM-10) ;
  - une seule recommandation active par couple (utilisateur, carte), donc l'influence d'un utilisateur est bornée à un point par carte ;
  - après une répudiation, l'utilisateur peut recommander de nouveau la carte.
- **Erreurs :** 404 « Carte introuvable » ; 422 : carte non active ou archivée ; 409 « Déjà recommandée ».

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
- **Préconditions :** utilisateur connecté et identifié ; deux cartes `ACTIVE` distinctes, dont l'une au moins lui appartient.
- **Scénario nominal :**
  1. L'utilisateur choisit deux cartes et demande une battle.
  2. Le serveur vérifie les règles ci-dessous et l'accepte automatiquement : le propriétaire de l'autre carte est informé, mais ne peut pas refuser (RM-14).
  3. La battle est inscrite en blockchain. Son vote est ouvert pendant **60 secondes**.
  4. Les clients connectés sont informés.
- **Règles :**
  - une battle oppose exactement deux cartes ;
  - les deux cartes concernent le **même pays** (critère de proximité, forme normalisée) ;
  - les deux cartes ont des **propriétaires différents** ;
  - le demandeur est propriétaire d'au moins une des deux cartes ;
  - une carte ne peut être engagée que dans une seule battle à la fois.
- **Erreurs :** 404 « Carte introuvable » ; 403 « Action refusée » : le demandeur ne possède aucune des deux cartes ; 409 « Battle déjà en cours » : carte déjà engagée dans une battle ; 422 : carte non active ou archivée, ou « Cartes non éligibles » (deux cartes identiques, même propriétaire, pays différents).

### UC12. Voter dans une battle

- **Acteur :** Utilisateur
- **Préconditions :** battle en cours ; utilisateur connecté et identifié, non propriétaire courant de l'une des deux cartes.
- **Scénario nominal :**
  1. L'utilisateur vote pour l'une des deux cartes.
  2. Le serveur vérifie le vote et met à jour le score.
  3. Le vote est inscrit en blockchain. Les clients voient le score évoluer.
- **Règles :**
  - un seul vote par utilisateur et par battle ;
  - aucun nombre minimum de votants ;
  - tous les utilisateurs connectés peuvent voter, sauf les propriétaires courants des deux cartes engagées (la propriété ne peut pas changer pendant une battle, RM-15 et RM-20) ;
  - un propriétaire ne vote pas dans la battle de sa carte pour ne pas se voter lui-même ; la recommandation de sa propre carte reste permise (RM-10) car elle est limitée à un point par carte (UC08) ;
  - la clôture est décidée par le serveur. Le compte à rebours affiché par le client est indicatif.
- **Erreurs :**
  - 409 « Vote déjà enregistré » ;
  - 403 « Vote interdit » : l'utilisateur est propriétaire de l'une des deux cartes ;
  - 404 : battle introuvable ;
  - 409 « Battle terminée » : battle terminée ou vote après l'échéance ;
  - 422 « Carte hors battle » : la carte ne fait pas partie de la battle.

### UC13. Appliquer le résultat d'une battle

- **Acteur :** Serveur (thread timer)
- **Déclenchement :** à l'échéance des 60 secondes. Le timer se réveille chaque seconde. Le bloc de résultat n'a pas d'auteur utilisateur : il est produit par le serveur (auteur `SERVEUR`).
- **Scénario nominal selon le résultat :**

Le serveur applique la première ligne dont la condition est vraie (RM-16) :

| N° | Situation | Traitement (`type_fin`) |
|---|---|---|
| 1 | Aucun vote | **Annulation** (`ANNULATION`) : la battle est close, aucune carte n'est modifiée |
| 2 | Une carte a strictement plus de votes | **Victoire** (`VICTOIRE`) : elle gagne |
| 3 | Égalité non nulle et le nombre d'égalités déjà inscrites atteint la limite (5) | **Tirage au sort** (`TIRAGE_AU_SORT`) : la carte tirée gagne, le résultat du tirage est inscrit dans le bloc |
| 4 | Égalité non nulle sous la limite | **Égalité** (`EGALITE`) : la battle est close et une **nouvelle battle**, d'identifiant différent, est ouverte pour 60 secondes par `RELANCER_BATTLE` (sans vote hérité) |

- **Effets pour la carte gagnante :**
  1. elle récupère les recommandations **actives** de la carte perdante (traitées dans l'ordre alphabétique des pseudos pour que le rejeu soit déterministe) ;
  2. si un utilisateur recommandait déjà les deux cartes, son soutien n'est compté qu'une fois ;
  3. une recommandation transférée se comporte ensuite comme une recommandation directe (son auteur peut la répudier) ;
  4. elle reste `ACTIVE` et conserve son propriétaire, ses légitimations et son authentification.
- **Effets pour la carte perdante :**
  1. ses recommandations actives prennent fin (celles dont l'auteur recommandait déjà la gagnante ne sont pas recréées), sa valeur tombe à 0 ;
  2. elle est **archivée**, définitivement ;
  3. son badge « Vérifié » est retiré ;
  4. elle reste consultable avec son historique, mais ne peut plus être recommandée, engagée dans une battle, légitimée, revendiquée, authentifiée (422), ni répudiée (aucune recommandation active : 409). Ses légitimations et revendications passées restent dans l'historique sans donner de droit.
- **Blockchain :** chaque fin de battle est inscrite dans un bloc `RESULTAT_BATTLE` portant son `type_fin` (la nouvelle battle d'une égalité est inscrite dans un bloc `RELANCER_BATTLE`). Aucun bloc précédent n'est supprimé.
- **Diffusion :** les clients sont informés par les messages poussés décrits dans `socket.md` §3 : `BATTLE` de clôture, `REC` des recommandations terminées ou créées, `CARD` des deux cartes, `USER` des propriétaires dont la valeur change, et `BATTLE` de la nouvelle battle en cas d'égalité.

### UC14. Demander une légitimation

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur connecté et identifié ; carte `ACTIVE`.
- **Scénario nominal :**
  1. L'utilisateur déclare être le « porteur » de la ville représentée par la carte, sans aucune vérification d'identité réelle.
  2. Le serveur accepte automatiquement.
  3. L'utilisateur devient légitimé pour cette carte, ce qui lui ouvre la revendication, l'authentification et la désactivation.
  4. L'action est inscrite en blockchain.
- **Règles :** un utilisateur ne peut être légitimé que pour **une seule ville** à la fois, c'est-à-dire un seul couple (ville, pays) en forme normalisée ; il peut en revanche être légitimé sur plusieurs cartes doublons de cette ville. Les légitimations portant sur des cartes archivées ne comptent plus pour cette limite (RM-19).
- **Erreurs :** 404 « Carte introuvable » ; 422 : carte non active ou archivée ; 409 : déjà légitimé pour cette carte, ou légitimé pour une autre ville.

### UC15. Revendiquer une carte

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur légitimé pour cette carte ; carte `ACTIVE` et non engagée dans une battle en cours.
- **Scénario nominal :**
  1. L'utilisateur demande la revendication.
  2. Le serveur contrôle la « transaction » : le demandeur est légitimé, n'est pas déjà propriétaire, la carte est active et n'est engagée dans aucune battle en cours (la propriété ne change pas pendant une battle, RM-20). Il n'y a aucune contrepartie.
  3. Le demandeur devient propriétaire de la carte. Le créateur reste inchangé, et l'ancien propriétaire est conservé dans l'historique.
  4. L'action est inscrite en blockchain. Les cartes possédées des deux utilisateurs sont mises à jour.
- **Règles :** une carte peut être revendiquée plusieurs fois au fil du temps. Le changement de propriétaire n'affecte ni le badge « Vérifié » ni les légitimations existantes : seule la perte d'une battle retire le badge.
- **Erreurs :** une modalité non remplie entraîne un refus : le propriétaire ne change pas et aucun bloc n'est créé.
  - 403 : non légitimé pour cette carte ;
  - 409 : déjà propriétaire, ou carte engagée dans une battle en cours (« Battle déjà en cours ») ;
  - 422 : carte non active ou archivée ;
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
- **Erreurs :** 403 : non légitimé pour cette carte ; 409 : carte déjà authentifiée ; 422 : carte non active ou archivée ; 404 : carte introuvable.

### UC17. Se déconnecter

- **Acteur :** Utilisateur (volontaire), ou coupure réseau
- **Scénario nominal :**
  1. Le thread du client détecte la déconnexion (fermeture volontaire ou lecture en erreur).
  2. Le serveur libère la socket et retire le client de la table des clients, ce qui libère une place.
  3. L'utilisateur est marqué comme déconnecté et les autres clients en sont informés.
- **Garantie :** toutes les actions acceptées avant la déconnexion sont déjà inscrites en blockchain, et sauvegardées en base si elle est disponible.
- **Règle d'absence :**
  - aucune action n'exige la réponse d'un autre utilisateur (acceptations automatiques, RM-27) : l'absence d'un utilisateur ne bloque donc aucune action ;
  - ses cartes restent actives et les votes déjà émis restent valables ;
  - une battle en cours continue normalement, car le timer ne dépend d'aucun client.
- **Côté client :** en cas de coupure ou d'arrêt du serveur, un message est affiché, puis retour à l'écran de connexion avec l'état local réinitialisé.

### UC20. Désactiver une carte

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur connecté et identifié, propriétaire courant de la carte et légitimé sur elle ; carte `ACTIVE` et non engagée dans une battle en cours.
- **Scénario nominal :**
  1. Le propriétaire demande la désactivation de sa carte (`DEACTIVATE`).
  2. Le serveur vérifie les conditions ci-dessus.
  3. La carte passe au statut `INACTIVE`. L'action (`DESACTIVER_CARTE`) est inscrite en blockchain et les clients concernés sont informés.
- **Effets :** la carte conserve sa valeur, ses recommandations et son authentification. Elle ne peut plus être recommandée, engagée dans une battle, revendiquée, légitimée ni authentifiée. Une recommandation peut encore être répudiée (RM-22).
- **Règles :** la répudiation de recommandations ne désactive pas une carte : seul le propriétaire peut la désactiver.
- **Erreurs :** 404 « Carte introuvable » ; 403 : non propriétaire (« Action refusée ») ou non légitimé (« Non légitimé pour cette carte ») ; 409 « Battle déjà en cours » ; 422 : carte non active ou archivée.

### UC21. Réactiver une carte

- **Acteur :** Utilisateur
- **Préconditions :** utilisateur connecté et identifié, propriétaire courant de la carte ; carte `INACTIVE`.
- **Scénario nominal :**
  1. Le propriétaire demande la réactivation de sa carte (`ACTIVATE`).
  2. Le serveur vérifie les conditions ci-dessus.
  3. La carte repasse au statut `ACTIVE`. L'action (`REACTIVER_CARTE`) est inscrite en blockchain et les clients concernés sont informés.
- **Règles :** la propriété ne pouvant pas changer pendant que la carte est `INACTIVE` (RM-20), le propriétaire est celui qui l'a désactivée. Une carte `ARCHIVEE` ne redevient jamais `ACTIVE`.
- **Erreurs :** 404 « Carte introuvable » ; 403 « Action refusée » : non propriétaire ; 409 « Carte déjà active » ; 422 : carte archivée.

---

## 6. Traitement d'une demande et concurrence

### UC19. Traiter une demande d'action

- **Acteur :** Serveur
- **Scénario nominal :**
  1. **Réception :** le thread dédié au client lit la requête sur sa socket (par exemple `CLAIM|42`).
  2. **Décodage :** le parser découpe la requête, identifie la commande et contrôle le nombre et la forme des arguments (identifiants numériques). Une commande inconnue ou un nombre d'arguments incorrect est refusé par 400, sans appeler la logique métier. Les données invalides (longueurs maximales, caractères de contrôle, séparateur `|`) sont refusées par 422.
  3. **Règles métier :** le module contrôleur vérifie les règles sur l'état courant en mémoire. En cas de refus, une réponse `ERROR|<code>|<message>` est envoyée et rien n'est inscrit.
  4. **Inscription :** si l'action est valide, le serveur construit le bloc, le mine, l'enregistre en base dans une seule transaction avec ses effets, l'ajoute à la chaîne en mémoire et l'applique à l'état.
  5. **Réponse :** la réponse `OK_*` est envoyée au client, puis les messages d'état sont diffusés aux autres clients.
- **Concurrence :**
  - le serveur est multi-thread : un thread par client, plus un thread principal, un thread console et un thread timer, soit N + 3 threads pour N clients connectés ;
  - les écritures sont **sérialisées** : un seul bloc est produit à la fois, afin que chaque hash précédent désigne bien le dernier bloc ;
  - le minage (quelques dizaines de millisecondes à difficulté 4) retarde donc seulement les autres écritures, jamais l'acceptation des connexions, les consultations ni la lecture des requêtes des autres clients ;
  - ce nombre de threads se vérifie lors de la démonstration.

---

## 7. Correspondance avec les cas d'utilisation du cahier des charges

| Cas du cahier (§6) | Cas du présent document |
|---|---|
| 1. Démarrer la plateforme | UC01 |
| 2. Initialiser ou charger la blockchain | UC02 |
| 3. Communiquer avec les clients | UC19 |
| 4. Limiter les connexions simultanées | UC05 |
| 5. Configurer la connexion d'un client | UC05 |
| 6 et 24. Client automatique | voir RM-30 |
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

---

## 8. Hors périmètre

- Vérification d'identité réelle (la légitimation est simulée).
- Toute interface autre que les sockets TCP (aucune API REST).
- Blockchain distribuée sur plusieurs serveurs.
- Modification d'une carte après sa création.
- Arrêt du serveur ou vérification de la blockchain depuis un client.
- Partage ciblé d'une carte à un autre utilisateur (mécanisme facultatif du cahier des charges, non implémenté).