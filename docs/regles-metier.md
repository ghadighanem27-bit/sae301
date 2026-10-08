# Règles métier

Ce document est la **référence unique des règles métier** de la plateforme. Il tranche les points que le cahier des charges laisse volontairement ouverts (§14 du cahier), en cohérence avec le thème choisi par le groupe : des cartes représentant des villes.

## Principes

* **Le serveur fait seul autorité** sur ces règles. Le client se limite à demander des actions et à afficher les résultats : lorsqu'il désactive un bouton ou affiche un compteur, c'est une aide visuelle, la décision reste celle du serveur.

* **Les règles vivent dans une couche métier du serveur**, distincte du code des sockets et du code SQL, afin d'être testables sans réseau ni base.

* **Une seule fonction d'application.** Une action validée est appliquée à l'état courant par la même fonction lors de l'exécution normale et lors de la restauration (RM-26). Cette fonction ne dépend d'aucun élément aléatoire ni horaire : tout ce qui est aléatoire ou horaire est inscrit dans le bloc.

* **La blockchain est la référence.** L'état courant n'en est qu'une projection.

Chaque règle porte un identifiant `RM-xx`, repris dans les autres documents (cas d'utilisation, protocole, tests) pour assurer la traçabilité. La section 11 relie ces règles aux cas d'utilisation du cahier des charges, et la section 12 récapitule les choix à justifier dans la spécification technique.

## Conventions

* Une action est dite **validée** lorsque le serveur l'accepte et l'inscrit dans la blockchain. Une demande **refusée** n'est jamais inscrite : le client reçoit seulement un message `ERROR` (section 10).

* Les valeurs numériques marquées *(paramètre)* sont des constantes de configuration, réglables au lancement du serveur pour pouvoir les réduire lors des tests et de la démonstration.

| Paramètre | Valeur par défaut | Règle | Inscrit dans la blockchain |
|---|---|---|---|
| Durée d'une battle | 60 s | RM-16 | oui, sous forme de `fin_prevue` dans `LANCER_BATTLE` ou `RELANCER_BATTLE` |
| Limite d'égalités | 5 | RM-16 | oui, dans `LANCER_BATTLE` |
| Difficulté (zéros hexadécimaux) | 4 | RM-24 | oui, dans le genesis |
| Connexions simultanées maximales | 20 | RM-08 | non |
| Délai d'authentification d'une socket | 60 s | RM-08 | non |
| Taille maximale d'une action sérialisée | 1023 octets | RM-01 | non |
| Intervalle de nouvelle tentative de la base | 5 s | RM-26 | non |

Les paramètres inscrits dans la blockchain sont figés au moment de leur inscription : les modifier ensuite n'affecte que les nouvelles battles ou une nouvelle blockchain, et ne peut pas fausser la restauration ni la vérification.

Pour une battle, la durée configurée sert à calculer `fin_prevue` au moment du lancement ou de la relance. C'est **l'horodatage `fin_prevue` inscrit dans le bloc** qui fait foi pour la battle concernée.

* **Comparaison de textes.** Pour comparer deux noms de pays (RM-14) ou de villes (RM-19), le serveur compare leur *forme normalisée* : espaces de début et de fin supprimés, espaces multiples réduits à un seul, lettres ASCII ramenées en minuscules. Les accents restent significatifs. Le client peut proposer une liste de pays pour guider la saisie.

* **Identifiants.** Les identifiants de cartes et de battles sont des entiers générés par le serveur, strictement croissants et uniques dans la blockchain. Le compteur est reconstruit à la restauration à partir de la blockchain.

---

## 1. Cartes

**RM-01 - Objet représenté et contenu d'une carte.** Une carte représente une ville.

| Champ | Obligatoire | Contrainte *(paramètre)* |
|---|---|---|
| `titre` | oui | 60 caractères maximum, non vide |
| `ville` (nom de la ville) | oui | 60 caractères maximum, non vide |
| `pays` | oui | 60 caractères maximum, non vide |
| `description` | oui | 400 caractères maximum, non vide |
| `image` | non | URL `http(s)`, 200 caractères maximum |
| `credit_image` | oui si `image` est renseignée, interdit sinon | 100 caractères maximum |

* Les limites par champ sont exprimées en **caractères** : le client les applique pour guider la saisie. « Non vide » s'entend après suppression des espaces de début et de fin.

* Le titre est obligatoire : chaque carte possède un titre permettant de l'identifier dans les interfaces de la plateforme.

* Le crédit de l'image est obligatoire dès qu'une image est fournie : le cahier impose d'indiquer les crédits des images utilisées.

* Les champs ne peuvent contenir ni le séparateur du protocole `|` ni de caractère de contrôle (retour à la ligne compris). Dans ce cas, la demande est refusée (422, « Données invalides »). Ces caractères étant exclus, **aucun échappement n'est nécessaire** : l'action sérialisée est la simple juxtaposition de champs séparés par `|`.

* **Règle de référence :** le serveur sérialise l'action telle qu'elle sera inscrite dans le champ `data` d'un bloc (fonction, auteur, identifiant de la carte qui sera attribué, puis champs de la carte) et mesure sa taille **en octets UTF-8**. Si elle dépasse **1023 octets** *(paramètre : 1024 moins le terminateur)*, la demande est refusée (422, « Données invalides ») et n'est pas inscrite. Aucune troncature silencieuse n'est jamais effectuée.

* Le serveur vérifie aussi que le texte reçu est de l'UTF-8 valide.

* Le client peut afficher un compteur d'octets, mais c'est une aide visuelle : la décision reste celle du serveur.

Cette règle de référence garantit que la création d'une carte tient toujours dans le champ `data` (1024 octets), quels que soient les accents ou les emojis : les limites par champ seules ne le garantissent pas (4 octets possibles par caractère).

**RM-02 - Données attribuées par le serveur.** L'identifiant est généré par le serveur à la création. Le créateur est l'utilisateur demandeur. À la création, le propriétaire courant est le créateur et le statut est `ACTIVE`. La valeur (RM-12) et le badge « Vérifié » (RM-21) sont calculés par le serveur. Toutes les cartes sont visibles de tous les utilisateurs connectés, quel que soit leur statut.

**RM-03 - Immuabilité.** Les données descriptives d'une carte (`titre`, `ville`, `pays`, `description`, `image`, `credit_image`) ne peuvent jamais être modifiées après la création. Seuls le propriétaire, le statut, la valeur et le badge évoluent, par des actions validées.

**RM-04 - Doublons autorisés.** Plusieurs cartes peuvent représenter la même ville. C'est ce qui donne un sens aux battles : deux cartes concurrentes sur un même objet se départagent par le vote (RM-14).

**RM-05 - Pas de limite du nombre de cartes.**

* **Décision :** un utilisateur peut créer et posséder autant de cartes qu'il le souhaite (la limitation est facultative dans le cahier, cas 11).

* **Justification :** les cartes inutiles ne gagnent aucune valeur sans recommandations d'autres utilisateurs, et les doublons se règlent par les battles. Chaque création coûte un minage, ce qui limite naturellement le débit d'un utilisateur.

**RM-06 - Statuts d'une carte.**

| Statut | Signification | Actions possibles |
|---|---|---|
| `ACTIVE` | Carte normale | Toutes les actions de la plateforme |
| `INACTIVE` | Désactivée par son propriétaire (RM-22) | Répudier une recommandation, réactivation par le propriétaire |
| `ARCHIVEE` | Carte perdante d'une battle (RM-17) | Aucune. État définitif |

Les cartes `INACTIVE` et `ARCHIVEE` restent visibles dans les listes avec leur statut. Leur historique n'est jamais supprimé de la blockchain.

---

## 2. Comptes et connexions

**RM-07 - Compte.**

* Un utilisateur est identifié par un **pseudo unique** de 3 à 32 caractères parmi `A-Z a-z 0-9 _ . -` (donc 32 octets au plus). L'unicité est insensible à la casse. Le pseudo `SERVEUR` est réservé : il désigne l'auteur des blocs produits par le serveur lui-même (RM-23).

* Le **mot de passe** fait 8 à 64 caractères, sans `|` ni caractère de contrôle. Il est stocké haché avec SHA-256 et un sel aléatoire de 16 octets propre à chaque compte (OpenSSL) ; il n'apparaît jamais dans la blockchain et n'est jamais transmis à un autre client.

* Le mot de passe circule en clair sur la socket, dans le réseau local de l'IUT : le chiffrement du transport est hors périmètre et sera signalé comme limite dans la spécification technique.

**RM-08 - Connexions.**

* Le serveur accepte au plus **20 connexions simultanées** *(paramètre)*, authentifiées ou non : chaque socket acceptée mobilise une tâche. Au-delà, le serveur répond `ERROR|503|Serveur complet` et ferme la socket.

* Une socket qui ne s'authentifie pas dans les **60 secondes** *(paramètre)* est fermée après `ERROR|408|Délai dépassé`, pour qu'une socket inactive ne monopolise pas une place.

* Un pseudo ne peut avoir qu'une seule connexion active à la fois (409, « Utilisateur déjà connecté »).

**RM-09 - Inscription hors blockchain.** La création d'un compte n'est pas une action de la plateforme : elle n'est pas inscrite dans la blockchain. Les comptes sont conservés dans leur propre table, sauvegardée en base (voir l'exception de RM-26).

---

## 3. Recommandations

**RM-10 - Recommander une carte.**

* **Conditions :** utilisateur connecté, carte `ACTIVE`, aucune recommandation active de cet utilisateur sur cette carte.

* **Effet :** la recommandation contribue à la valeur de la carte.

* Un utilisateur peut recommander n'importe quelle carte active, y compris la sienne : il ne dispose que d'**une recommandation active par carte**, donc l'influence d'un utilisateur est bornée à un point par carte.

* Un utilisateur peut recommander de nouveau une carte après avoir répudié sa recommandation. C'est une nouvelle action, inscrite dans un nouveau bloc.

**RM-11 - Répudier une recommandation.**

* **Conditions :** seul l'auteur d'une recommandation active peut la répudier. L'action reste possible sur une carte `INACTIVE`, mais pas sur une carte `ARCHIVEE` : les recommandations de cette dernière ont été transférées à la gagnante (RM-17) et se répudient sur celle-ci.

* **Effet :** la recommandation ne contribue plus à la valeur de la carte. Son historique reste dans la blockchain.

---

## 4. Valeurs

**RM-12 - Valeur d'une carte.** La valeur d'une carte est le **nombre d'utilisateurs distincts ayant une recommandation active sur elle**. Elle est recalculée à chaque recommandation, à chaque répudiation et à chaque victoire ou défaite de battle (RM-17). Une carte `ARCHIVEE` vaut toujours 0.

**RM-13 - Valeur d'un utilisateur.** C'est la somme des valeurs des cartes dont il est propriétaire courant (les cartes `INACTIVE` conservent leur valeur, les cartes `ARCHIVEE` valent 0). Elle est affichée dans le tableau de bord. Aucun classement n'est prévu. Les recommandations données par l'utilisateur n'entrent pas dans sa valeur. Le critère évite le double comptage : une recommandation reçue n'est comptée qu'une fois, via la valeur de la carte.

---

## 5. Battles

**RM-14 - Lancement d'une battle.** Une battle oppose **exactement deux cartes** (le cahier admet « deux cartes ou plus »).

* **Conditions :**
  * le demandeur est connecté et propriétaire d'au moins une des deux cartes engagées ;
  * les deux cartes sont `ACTIVE` et distinctes ;
  * les deux cartes ont des propriétaires différents ;
  * **les deux cartes concernent le même pays** (critère de proximité, forme normalisée) ;
  * aucune des deux cartes n'est déjà engagée dans une battle en cours.

* **Critère de proximité :** le cahier définit une battle sur « un même objet ou des objets suffisamment proches ». Pour des villes, le groupe retient : *même ville* (les doublons de RM-04, cas typique) ou *deux villes d'un même pays*. Ce critère unique, le même pays, couvre les deux cas. Des villes de pays différents ne s'affrontent pas.

* **Acceptation automatique :** le propriétaire de l'autre carte est informé, mais il ne peut pas refuser. S'il est hors ligne, il découvre la battle à sa reconnexion, lors de la reconstitution de son contexte (RM-27). Une battle lancée par erreur est évitée par les conditions ci-dessus, pas par un refus.

* Le lancement valide est inscrit dans la blockchain avec la date de fin prévue et la limite d'égalités en vigueur (RM-16).

**RM-15 - Droit de vote.**

* Peuvent voter tous les utilisateurs connectés, **à l'exception des propriétaires courants des deux cartes engagées**. La propriété ne peut pas changer pendant une battle (RM-20).

* Un utilisateur dispose d'**un seul vote par battle**, non modifiable. Le vote désigne l'une des deux cartes engagées.

* Aucun nombre minimal de votants n'est requis.

* Un vote enregistré reste valide si son auteur se déconnecte ensuite.

* Chaque vote validé est inscrit dans la blockchain avec l'identifiant de la battle et la carte votée. **Aucun numéro de manche n'est associé au vote.**

**RM-16 - Durée, égalité et fin d'une battle.**

* Une battle dure **60 secondes** *(paramètre)*. L'échéance est calculée par le serveur lors de la création ou de la relance de la battle et est inscrite dans le bloc sous la forme de `fin_prevue`. Le décompte affiché par le client n'est qu'indicatif.

* La fin d'une battle est déclenchée par un fil de temporisation du serveur qui passe par le même verrou d'écriture que les actions des clients (RM-28). Il revérifie sous verrou que `fin_prevue` est atteinte et que la battle est encore en cours.

* **Un vote est pris en compte s'il est validé avant `fin_prevue`.** Passée cette échéance, tout vote est refusé avec `ERROR|409|Battle terminée`, même si le bloc de clôture n'est pas encore inscrit (par exemple base indisponible, RM-26).

* Une battle ne comporte **aucune notion de manche**. En cas d'égalité, la battle courante est clôturée par un bloc `RESULTAT_BATTLE` de type `EGALITE`.

* Lorsque l'égalité ne fait pas atteindre la limite d'égalités, le serveur crée ensuite une **nouvelle battle** par un bloc `RELANCER_BATTLE`. Cette nouvelle battle possède son propre identifiant, sa propre échéance `fin_prevue` et aucun vote hérité de la battle précédente.

* Le nombre d'égalités d'une battle est calculé en remontant la chaîne des battles précédentes à partir de `id_battle_precedente`. Chaque bloc `RESULTAT_BATTLE` de type `EGALITE` rencontré dans cette chaîne compte pour une égalité.

* Le compteur d'égalités ne constitue donc pas un état indépendant à incrémenter : il est **recalculé de manière déterministe à partir de la blockchain**.

* À la fin de la battle, le serveur applique **la première ligne dont la condition est vraie**, dans l'ordre :

| N° | Situation à la fin de la battle | Résultat (`type_fin`) |
|---|---|---|
| 1 | Aucun vote | **Annulation** (`ANNULATION`) : la battle est close, les deux cartes restent `ACTIVE`, rien d'autre ne change |
| 2 | Une carte a strictement plus de votes que l'autre | **Victoire** (`VICTOIRE`) de cette carte (RM-17) |
| 3 | Égalité non nulle et le nombre d'égalités atteint la limite (**5**, paramètre) | **Tirage au sort** équitable par le serveur (`TIRAGE_AU_SORT`) ; la carte tirée gagne (RM-17) |
| 4 | Égalité non nulle et le nombre d'égalités reste inférieur à la limite | **Égalité** (`EGALITE`) : la battle est close et une nouvelle battle est créée par `RELANCER_BATTLE` |

* **Chaque fin de battle est inscrite dans la blockchain** dans un bloc `RESULTAT_BATTLE` portant son `type_fin`. Le gagnant d'un tirage au sort est inscrit dans le bloc : on ne le retire pas au hasard lors d'une restauration.

* Pour une fin `EGALITE`, le bloc `RESULTAT_BATTLE` clôt la battle courante. Le bloc `RELANCER_BATTLE` ouvre ensuite une nouvelle battle avec une nouvelle échéance `fin_prevue`.

* Les votes sont propres à une battle et ne sont jamais transférés d'une battle à une autre.

**RM-17 - Résultat d'une battle.** Le résultat (types `VICTOIRE` et `TIRAGE_AU_SORT`) est appliqué en une seule opération, inscrite dans un seul bloc :

* **carte gagnante :** elle récupère les recommandations actives de la carte perdante. Si un utilisateur recommandait déjà la gagnante, il n'est compté qu'une fois (RM-10). Un utilisateur dont la recommandation a été transférée peut ensuite la répudier sur la gagnante (RM-11) ; s'il recommandait les deux cartes, cette répudiation met fin à son unique recommandation sur la gagnante ;

* **carte perdante :**
  * elle passe au statut `ARCHIVEE` ;
  * ses recommandations actives cessent de contribuer à sa valeur (elles sont transférées à la gagnante, leur historique reste dans la blockchain) ; sa valeur devient 0 ;
  * elle perd son badge « Vérifié » ;
  * ses légitimations, revendications et authentifications sont **conservées comme historique** sur la carte archivée, mais ne sont pas transférées à la gagnante : la légitimité d'un utilisateur concerne une carte précise ;
  * elle ne peut plus être légitimée, revendiquée, authentifiée, recommandée ni répudiée.

* **Contenu du bloc :** `RESULTAT_BATTLE` contient l'identifiant de la battle, le `type_fin` et, pour les types `VICTOIRE` et `TIRAGE_AU_SORT` seulement, l'identifiant de la carte gagnante et de la carte perdante (champs vides pour `EGALITE` et `ANNULATION`).

* Aucun numéro de manche n'est stocké dans `RESULTAT_BATTLE`.

* Pour une fin `EGALITE`, les cartes restent `ACTIVE` et le bloc suivant `RELANCER_BATTLE` référence la battle terminée au moyen de `id_battle_precedente`.

* Les recommandations transférées ne sont pas listées : le transfert est recalculé de façon déterministe à partir de l'état issu des blocs précédents, aussi bien lors de l'application initiale que lors de la restauration (RM-26).

* Aucun bloc précédent n'est supprimé ni modifié.

**RM-18 - Battle en cours lors d'un redémarrage.** Le serveur restaure la battle actuellement en cours à partir de la blockchain seule :

* les votes de la battle courante (blocs `VOTER_BATTLE` portant son identifiant) ;
* l'identifiant de la battle courante et, si elle résulte d'une relance, sa chaîne de `id_battle_precedente` ;
* le nombre d'égalités, recalculé en remontant les `id_battle_precedente` et en comptant les résultats `EGALITE` ;
* la limite d'égalités inscrite dans le `LANCER_BATTLE` initial ;
* l'échéance `fin_prevue` inscrite dans le `LANCER_BATTLE` ou le dernier `RELANCER_BATTLE` ayant ouvert la battle courante.

Si `fin_prevue` est dépassée pendant l'arrêt, la battle est close au démarrage, **une seule fois**, selon RM-16, une fois la vérification de la blockchain réussie (RM-25).

En cas d'égalité avec relance, la battle suivante est ouverte par le bloc `RELANCER_BATTLE`, qui contient sa propre `fin_prevue`. Le temps d'arrêt n'est pas reporté artificiellement à la nouvelle battle et plusieurs battles ne sont jamais closes d'un coup.

Sinon, le décompte reprend avec le temps restant.

Un changement des paramètres entre-temps n'a aucun effet sur une battle existante, puisque sa `fin_prevue` et sa limite d'égalités sont déjà déterminées par les blocs correspondants.

---

## 6. Légitimation, revendication, authentification

Dans le cadre de la SAÉ, ces processus sont **simulés** : aucune vérification d'identité réelle n'est effectuée et l'acceptation est automatique.

**RM-19 - Légitimation.**

* **Processus :** l'utilisateur déclare être le « porteur » de la ville représentée par la carte.

* **Conditions :** utilisateur connecté, carte `ACTIVE`, utilisateur pas encore légitimé sur cette carte, et **utilisateur pas légitimé pour une autre ville**.

* **Une seule ville par porteur :** un utilisateur ne peut être légitimé que pour une seule ville à la fois, c'est-à-dire un seul couple (`ville`, `pays`) en forme normalisée ; il peut en revanche être légitimé sur plusieurs cartes doublons de cette ville. Les légitimations portant sur des cartes `ARCHIVEE` ne comptent plus pour cette limite. Cette règle donne un sens à la légitimation : on ne peut pas se déclarer porteur de toutes les villes pour revendiquer ou authentifier n'importe quelle carte.

* **Effet :** l'utilisateur devient « légitimé » pour cette carte, ce qui lui ouvre l'accès à la revendication, à l'authentification et à l'inactivation de cette carte. La légitimité est attachée au couple (utilisateur, carte) et survit à un changement de propriétaire.

**RM-20 - Revendication.**

* **Modalités de la transaction :** aucune contrepartie ; le transfert est immédiat et ne demande l'acceptation de personne.

* **Justification :** la légitimation et la revendication étant simulées dans le cadre de la SAÉ, le groupe choisit un transfert sans acceptation du propriétaire, pour garder un protocole simple et des règles sans état d'attente (RM-27). Aucune action de la plateforme n'exige donc de mécanisme d'acceptation côté client. La légitimation par ville (RM-19) borne la portée de la revendication aux cartes de la ville dont l'utilisateur est le porteur. Des revendications successives d'une même carte restent possibles : c'est la limite assumée de ce choix.

* **Conditions :** utilisateur légitimé sur la carte, carte `ACTIVE` non engagée dans une battle en cours, utilisateur pas déjà propriétaire.

* **Effet :** le revendiquant devient propriétaire courant. L'ancien propriétaire perd la propriété. Les recommandations et le badge de la carte sont inchangés. L'ancien propriétaire est déduit de l'état : il n'est pas répété dans le bloc.

* **Traitement d'un refus :** il n'y a pas de refus de modalités, puisque l'acceptation est automatique. Une demande qui ne respecte pas les conditions est rejetée avec un message d'erreur et **n'est pas inscrite** dans la blockchain.

**RM-21 - Authentification.**

* **Conditions :** utilisateur légitimé sur la carte, carte `ACTIVE`, carte pas encore authentifiée.

* **Effet :** la carte reçoit le badge « Vérifié ». Cela n'a aucun effet sur sa valeur. Le sceau d'authenticité renvoyé au client est le hash du bloc qui enregistre l'authentification, ce qui permet de la retrouver dans la blockchain.

* Le badge est perdu si la carte est archivée (RM-17). Il survit à un changement de propriétaire.

---

## 7. Inactivation

**RM-22 - Désactiver et réactiver une carte.**

* **Désactivation :** le propriétaire d'une carte `ACTIVE`, légitimé sur elle, peut la rendre `INACTIVE`, sauf si elle est engagée dans une battle en cours.

* **Effets :** la carte conserve sa valeur et ses recommandations. Elle ne peut plus être recommandée, engagée dans une battle, revendiquée, légitimée ni authentifiée. Une recommandation peut encore être répudiée.

* **Réactivation :** seul le propriétaire de la carte peut la remettre `ACTIVE`. La propriété ne peut pas changer pendant que la carte est `INACTIVE` (RM-20), le propriétaire est donc toujours celui qui l'a désactivée.

* L'archivage (`ARCHIVEE`) est définitif. Aucun autre critère d'inactivation n'est retenu : le cahier propose la répudiation de recommandations comme critère possible, le groupe ne le retient pas, la répudiation de recommandations ne désactive pas une carte.

* Chaque changement de statut est inscrit dans la blockchain.

---

## 8. Blockchain et état

**RM-23 - Actions inscrites.** Seules les actions validées sont inscrites, à raison d'**une action par bloc**. Le champ `data` d'un bloc contient la fonction, l'auteur et les paramètres suivants :

| Action | Fonction du bloc | Auteur | Paramètres dans `data` |
|---|---|---|---|
| Création de carte | `CREATE_CARTE` | créateur | identifiant de la carte, `titre`, `ville`, `pays`, `description`, `image`, `credit_image` |
| Recommandation | `RECOMMANDER` | recommandeur | carte |
| Répudiation | `REPUDIER` | recommandeur | carte |
| Lancement de battle | `LANCER_BATTLE` | demandeur | identifiant de la battle, les deux cartes, `fin_prevue`, limite d'égalités |
| Relance d'une battle | `RELANCER_BATTLE` | `SERVEUR` | `id_battle`, `id_battle_precedente`, `fin_prevue` |
| Vote | `VOTER_BATTLE` | votant | battle, carte votée |
| Fin d'une battle, résultat | `RESULTAT_BATTLE` | `SERVEUR` (timer) | battle, `type_fin`, gagnante et perdante (selon RM-17) |
| Légitimation | `LEGITIMATION` | demandeur | carte |
| Revendication | `REVENDICATION` | revendiquant | carte |
| Authentification | `AUTHENTIFICATION` | demandeur | carte |
| Désactivation, réactivation | `DESACTIVER_CARTE`, `REACTIVER_CARTE` | propriétaire | carte |

Le premier bloc, `GENESIS` (identifiant 0, auteur `SERVEUR`), porte la difficulté en vigueur (RM-24).

Ne sont pas inscrits : les refus, les consultations, les connexions et déconnexions, les inscriptions (RM-09).

**RM-24 - Genesis et minage.**

* Le hash est calculé avec SHA-256 sur l'identifiant, le timestamp (secondes UTC), les données de l'action (`data`, auteur compris), le hash précédent et le nonce, dans cet ordre, le format exact étant fixé par la spécification technique. Le pointeur de chaînage du C n'entre pas dans le calcul.

* La preuve de travail impose **4 zéros hexadécimaux** au début du hash *(paramètre)*. Le genesis est miné comme les autres blocs ; son hash précédent est nul (64 zéros hexadécimaux). **La difficulté est inscrite dans le genesis** : le minage et la vérification utilisent celle du genesis de la chaîne chargée, si bien que modifier le paramètre sur une chaîne existante est sans effet.

* Le minage s'exécute dans le thread de la demande, sous le verrou d'écriture décrit en RM-28 : un seul bloc est miné à la fois, car chaque bloc dépend du hash du précédent. **Le minage ne prend pas le verrou de l'état** : les clients qui se connectent ou consultent ne sont pas bloqués par le calcul d'un autre. Seules les autres demandes de modification attendent leur tour.

**RM-25 - Vérification de cohérence.**

* **Contrôles :** hash recalculé de chaque bloc, chaînage des hash précédents, preuve de travail respectée, genesis valide. Toute donnée modifiée est détectée par un hash recalculé différent.

* **Au démarrage :** la vérification est exécutée automatiquement sur les blocs relus depuis la base. Si elle échoue, le serveur n'accepte aucun client, signale l'indice du premier bloc invalide et s'arrête.

* **À la demande :** la vérification peut être lancée manuellement à tout moment depuis la console du serveur, sur les blocs relus depuis la base (en mode mémoire seule, RM-26, sur la chaîne en mémoire). Elle signale le premier bloc invalide sans arrêter le serveur.

**RM-26 - État dérivé, base de données et pannes.**

* La blockchain est la référence. Les tables d'état courant (cartes, recommandations, battles, etc.) sont des données dérivées. **Au démarrage, l'état est toujours reconstruit en rejouant la blockchain vérifiée** (RM-25) avec la fonction d'application unique (voir Principes) ; les tables dérivées qui diffèrent du résultat sont remplacées. Un bloc inapplicable lors du rejeu (carte inconnue par exemple) est traité comme une chaîne invalide : le serveur s'arrête comme en RM-25.

* **Exception : la table des comptes** (RM-09) n'est pas dérivée de la blockchain, car les mots de passe n'y figurent jamais. Elle est sauvegardée en base mais ne peut pas être reconstruite. Si elle est perdue, les utilisateurs doivent se réinscrire avec leur pseudo : l'historique de la blockchain, qui référence les pseudos, reste intact.

* **Enregistrement d'une action :** le bloc et la mise à jour de l'état courant correspondant sont enregistrés dans **une même transaction** de la base. L'état et la chaîne en mémoire ne sont modifiés qu'après le succès de cette transaction (RM-28). Aucune action n'est validée sans être sauvegardée, ce qui garde la blockchain en mémoire identique à celle de la base.

* **Base indisponible en fonctionnement** (elle était disponible au démarrage) : le serveur refuse les actions qui doivent être inscrites (500, « Erreur interne ») et signale l'anomalie ; les consultations continuent. Si la fin d'une battle arrive pendant la panne, le serveur retente l'inscription toutes les 5 secondes *(paramètre)* et l'inscrit dès le retour de la base ; entre-temps les votes de cette battle sont refusés (RM-16). Il retente aussi la connexion à la base à intervalle régulier.

* **Base indisponible au démarrage :** le serveur considère qu'aucun contexte de sauvegarde n'existe, comme le prévoit le cahier. Il démarre en **mode mémoire seule** avec une nouvelle blockchain (genesis) et une table de comptes vide en mémoire. Dans ce mode, les actions sont validées sans être sauvegardées, la console et les clients en sont avertis, et **le serveur n'écrit jamais en base, même si elle redevient disponible**, car sa chaîne n'est pas dérivée de l'éventuelle sauvegarde qui s'y trouve. Le mode ne prend fin qu'au redémarrage.

* **Base disponible mais sans sauvegarde :** le serveur crée le genesis et l'écrit en base. Il n'écrit en base qu'après avoir vérifié qu'aucune sauvegarde n'y existe, pour ne pas écraser un historique.

---

## 9. Déconnexion, absence et concurrence

**RM-27 - Déconnexion et règle d'absence.**

* Toutes les actions acceptées avant une déconnexion sont déjà inscrites dans la blockchain. Une action dont le minage a commencé va à son terme : elle est inscrite même si le client a disparu entre-temps, et il retrouvera son résultat à la reconnexion (RM-26, contexte reconstitué).

* Le serveur détecte une connexion coupée (lecture en erreur ou fin de flux, keep-alive TCP activé) ; il libère alors la socket, la tâche associée et le pseudo.

* **Règle d'absence :** aucune action de la plateforme n'exige la réponse d'un autre utilisateur (acceptations automatiques, RM-14, RM-19, RM-20, RM-21). L'absence d'un utilisateur ne bloque donc aucune action. Ses cartes restent actives, ses recommandations et ses votes restent valides, et une battle impliquant l'une de ses cartes se poursuit normalement.

**RM-28 - Demandes concurrentes.** Deux verrous distincts :

* un **verrou d'écriture** (mutex), qui sérialise toutes les actions qui modifient l'état, y compris les fins de battle déclenchées par le timer ;

* un **verrou de l'état** (verrou lecture/écriture), pris en lecture par les consultations et en écriture uniquement pour l'étape 5 ci-dessous.

Une action qui modifie l'état suit ces étapes :

1. prise du verrou d'écriture ;
2. **validation** sur l'état courant (aucune autre modification ne peut survenir, elles sont sérialisées) ;
3. **minage** du bloc (RM-24) ;
4. **transaction en base** du bloc et de l'état courant (RM-26) ; en cas d'échec : abandon, 500 et état inchangé ;
5. **ajout du bloc en mémoire et mise à jour de l'état**, sous le verrou de l'état en écriture, étape très brève ;
6. libération des verrous et réponse au client.

Chaque demande est ainsi évaluée sur l'état résultant de la précédente. Exemple : si deux utilisateurs revendiquent la même carte en même temps, le premier est validé ; le second est évalué sur le nouvel état et refusé (« Déjà propriétaire » ou « Action refusée »). Les lectures s'exécutent en parallèle entre elles et ne voient jamais un état à moitié mis à jour. Le calcul de preuve de travail d'un client n'empêche ni les connexions ni les consultations des autres. Les écritures s'attendent entre elles : c'est le prix d'une chaîne où chaque bloc dépend du précédent.

À l'arrêt propre, le serveur attend la fin de l'écriture en cours avant de fermer les connexions et de libérer ses ressources : aucun bloc n'est laissé à moitié inscrit. Une battle en cours reprend au redémarrage (RM-18).

---

## 10. Cas d'erreur traités

Toute demande refusée reçoit une réponse `ERROR|code|message` et n'est pas inscrite dans la blockchain.

Les codes d'erreur utilisent un **jeu unique et cohérent** :

| Code | Catégorie | Signification générale |
|---|---|---|
| **400** | Syntaxe / commande | Syntaxe, commande inconnue ou nombre d'arguments incorrect |
| **401** | Connexion / identifiants | Connexion requise ou identifiants invalides |
| **403** | Autorisation | Action refusée, non légitimé ou vote interdit |
| **404** | Existence | Carte ou battle introuvable |
| **408** | Délai | Délai dépassé |
| **409** | Conflit d'état | Tous les cas « déjà… », battle en cours, battle terminée, pseudo utilisé, déjà connecté, légitimé pour une autre ville, carte déjà active |
| **422** | Données / éligibilité | Données invalides, carte non active, carte archivée, cartes non éligibles ou carte hors battle |
| **500** | Erreur interne | Erreur interne du serveur ou base indisponible lors d'une action à inscrire |
| **503** | Service indisponible | Serveur complet ou service temporairement indisponible |

### Erreurs de protocole

| Cas | Code | Message |
|---|---:|---|
| Séparateur `|` manquant ou mal placé | 400 | Syntaxe invalide |
| Commande inconnue | 400 | Commande inconnue |
| Nombre d'arguments incorrect | 400 | Arguments incorrects |

### Erreurs de session et de connexion

| Cas | Code | Message |
|---|---:|---|
| Action demandée avant la connexion | 401 | Connexion requise |
| Pseudo ou mot de passe incorrect | 401 | Identifiants invalides |
| Pseudo ou mot de passe d'inscription non conforme (RM-07) | 422 | Données invalides |
| Inscription avec un pseudo existant | 409 | Pseudo déjà utilisé |
| Pseudo déjà connecté | 409 | Utilisateur déjà connecté |
| Socket non authentifiée au bout de 60 s | 408 | Délai dépassé |
| Nombre maximal de connexions atteint | 503 | Serveur complet |

### Erreurs métier

| Cas | Code | Message |
|---|---:|---|
| Carte inexistante | 404 | Carte introuvable |
| Battle inexistante | 404 | Battle introuvable |
| Champ obligatoire absent ou vide, trop long, URL invalide, crédit d'image manquant ou sans image, caractère interdit, UTF-8 invalide ou taille sérialisée supérieure à 1023 octets (RM-01) | 422 | Données invalides |
| Action sur une carte `INACTIVE` hors action autorisée | 422 | Carte non active |
| Action sur une carte `ARCHIVEE` | 422 | Carte archivée |
| Réactivation d'une carte déjà `ACTIVE` | 409 | Carte déjà active |
| Action non autorisée (droits insuffisants) | 403 | Action refusée |
| Légitimation requise (revendication, authentification, inactivation) | 403 | Non légitimé pour cette carte |
| Recommandation déjà active | 409 | Déjà recommandée |
| Répudiation d'une recommandation inexistante ou inactive | 409 | Aucune recommandation à répudier |
| Légitimation déjà accordée sur cette carte | 409 | Déjà légitimé |
| Légitimation alors que l'utilisateur est légitimé pour une autre ville (RM-19) | 409 | Légitimé pour une autre ville |
| Carte déjà authentifiée | 409 | Déjà authentifiée |
| Revendication d'une carte déjà possédée | 409 | Déjà propriétaire |
| Carte engagée dans une battle en cours (lancement, revendication, désactivation) | 409 | Battle déjà en cours |
| Battle lancée par un non-propriétaire des deux cartes | 403 | Action refusée |
| Battle entre une carte et elle-même ou deux cartes du même propriétaire | 422 | Cartes non éligibles |
| Vote par un propriétaire d'une carte engagée | 403 | Vote interdit |
| Vote pour une carte qui n'est pas dans la battle | 422 | Carte hors battle |
| Vote déjà enregistré dans la battle | 409 | Vote déjà enregistré |
| Vote sur une battle terminée ou après `fin_prevue` | 409 | Battle terminée |

### Erreurs réseau et internes

| Cas | Code | Message |
|---|---:|---|
| Coupure de connexion | fermeture de la socket | Détectée par le client (`onConnexionPerdue`) et par le serveur (RM-27) |
| Base de données indisponible lors d'une action à inscrire (RM-26) | 500 | Erreur interne |
| Erreur interne du serveur | 500 | Erreur interne |
| Service temporairement indisponible | 503 | Service indisponible |

**RM-29 - Ordre des contrôles.** Lorsqu'une demande enfreint plusieurs règles, le serveur répond avec la **première** erreur de cet ordre :

1. syntaxe et commande (400) ;
2. connexion et identifiants (401) ;
3. autorisation (403) ;
4. existence des objets (404) ;
5. délai (408), lorsqu'il s'applique avant tout autre contrôle ;
6. conflits d'état (409) ;
7. données et éligibilité (422) ;
8. inscription et erreurs internes (500) ;
9. indisponibilité du service (503), lorsqu'elle empêche le traitement.

La validation d'une demande ne garantit donc pas qu'elle sera inscrite : une erreur de base ou une autre erreur interne peut encore survenir lors de l'étape d'inscription.

Cette liste couvre les cas représentatifs et sera complétée en phase 2 au fil de l'implémentation, sans modifier la signification des catégories de codes.

**RM-30 - Client automatique.** Aucun client automatique spécifique n'est prévu à ce stade. Si un client automatique est ajouté ultérieurement, il reste un **client ordinaire** du point de vue des règles métier : il est soumis aux mêmes conditions, droits, restrictions et codes d'erreur que tout autre client. Aucun droit particulier n'est accordé à un client automatique par les règles métier.

**RM-31 - Format et catégories des erreurs.** Toute demande refusée produit une réponse de la forme :

`ERROR|code|message`

Les codes appartiennent exclusivement au jeu défini en section 10 : 400, 401, 403, 404, 408, 409, 422, 500 et 503.

Les erreurs sont regroupées en catégories selon leur origine : syntaxe/commande, connexion/identifiants, autorisation, existence, délai, conflit d'état, données/éligibilité, erreur interne et indisponibilité du service. Le protocole de transport et la gestion concrète des messages sont détaillés dans `socket.md`.

---

## 11. Traçabilité avec les cas d'utilisation du cahier des charges

| Cas d'utilisation (cahier, §6) | Règles métier |
|---|---|
| 1. Démarrer la plateforme | RM-08, RM-25, RM-26 |
| 2. Initialiser ou charger la blockchain | RM-24, RM-25, RM-26 |
| 3. Communiquer avec les clients | RM-07, RM-30, RM-31 |
| 4. Limiter les connexions simultanées | RM-08 |
| 5. Configurer la connexion d'un client | RM-08 (le reste relève du protocole) |
| 6. Prendre en charge les types de clients | RM-30 |
| 7. Reconstituer le contexte d'un utilisateur | RM-13, RM-17, RM-19, RM-20, RM-21, RM-26, RM-27 |
| 8. Traiter une demande d'action | RM-23, RM-24, RM-28, RM-29 ; protocole dans `socket.md` |
| 9. Traitement concurrent | RM-24, RM-28 |
| 10. Actions minimales | RM-23 et règles de chaque action |
| 11. Créer une carte | RM-01 à RM-06 |
| 12. Recommander une carte | RM-10, RM-12 |
| 13. Consulter recommandations et partages | RM-12, RM-13 |
| 14. Répudier une recommandation | RM-11, RM-12 |
| 15. Lancer une battle | RM-14, RM-16 |
| 16. Voter dans une battle | RM-15, RM-16 |
| 17. Appliquer le résultat d'une battle | RM-17 |
| 18. Demander une légitimation | RM-19 |
| 19. Revendiquer une carte | RM-20 |
| 20. Authentifier une carte | RM-21 |
| 21. Rendre une carte inactive | RM-06, RM-17, RM-22 |
| 22. Restaurer le contexte de travail | RM-18, RM-26 |
| 23. Fournir une interface graphique | RM-12, RM-13 (valeurs affichées) ; le reste relève de la conception du client |
| 24. Client automatique | RM-30 |
| 25. Gérer la déconnexion d'un client | RM-08, RM-27 |
| 26. Vérifier la cohérence de la blockchain | RM-25 |
| 27. Arrêter proprement le serveur | RM-28 (arrêt de l'écriture en cours) ; le reste relève de l'architecture du serveur |

Les cas 5, 23 et 27 renvoient en partie vers d'autres documents : ce n'est pas un oubli.

---

## 12. Choix laissés aux étudiants et règles correspondantes

| Choix du cahier | Décision du groupe | Règle |
|---|---|---|
| Nature des objets représentés par les cartes | Des villes | RM-01 |
| Informations contenues dans une carte | Titre, ville, pays, description, image et son crédit | RM-01 |
| Critères de proximité entre deux cartes | Même pays | RM-14 |
| Règles de vote | Un vote par battle, propriétaires exclus, pas de minimum de votants | RM-15 |
| Conditions d'organisation des battles | Deux cartes actives, propriétaires différents, acceptation automatique, durée de 60 s | RM-14, RM-16 |
| Valeur d'une carte | Nombre d'utilisateurs distincts ayant une recommandation active | RM-12 |
| Valeur d'un utilisateur | Somme des valeurs des cartes possédées | RM-13 |
| Conditions de légitimation | Carte active, un seul couple (ville, pays) par porteur | RM-19 |
| Conditions de revendication | Légitimé, carte active, hors battle | RM-20 |
| Conditions d'authentification | Légitimé, carte active, non déjà authentifiée | RM-21 |
| Modalités d'une éventuelle transaction | Aucune contrepartie, transfert immédiat | RM-20 |
| Présence d'un client automatique | Non prévu à ce stade ; s'il existe, il reste un client ordinaire | RM-30 |
| Partage ciblé | Abandonné | aucune |
| Protocole applicatif | Voir `socket.md` | section 10, RM-31 |
| Principaux cas d'erreur traités | Jeu de codes 400/401/403/404/408/409/422/500/503, catégories et ordre des contrôles | section 10, RM-29, RM-31 |
| Sort d'une carte à l'issue d'une battle | Perdante archivée, recommandations transférées à la gagnante | RM-17 |
| Gestion des égalités | Battle close avec `EGALITE`, puis nouvelle battle par `RELANCER_BATTLE` tant que la limite n'est pas atteinte | RM-16, RM-23 |
| Limitation du nombre de cartes (facultative) | Aucune limite | RM-05 |
| Durée d'une battle | 60 secondes | RM-16 |
| Nombre maximal d'égalités | 5 | RM-16 |