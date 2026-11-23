# Tests et simulation du serveur

## Lancer les tests

Depuis la racine du projet, dans PowerShell :

```powershell
./server/tests/lancer_tests.ps1
```

Cette commande compile et execute les tests de valeurs, de battles, de
legitimations et les scenarios RM-01 a RM-21. GCC est cherche dans le PATH,
puis dans CodeBlocks. Chaque executable est temporaire et supprime a la fin.
Une erreur de compilation ou un test en echec arrete le script avec une erreur.

Pour cibler une suite :

```powershell
./server/tests/lancer_tests.ps1 -Cible Valeurs
./server/tests/lancer_tests.ps1 -Cible Battles
./server/tests/lancer_tests.ps1 -Cible Legitimations
./server/tests/lancer_tests.ps1 -Cible Simulation -Scenarios
```

Sous Windows, le vrai thread de temporisation se teste aussi avec :

```powershell
./server/tests/lancer_tests.ps1 -Cible Battles -Threads
```

Les anciennes commandes restent disponibles :

```powershell
./server/tests/simulation_battles.ps1
./server/tests/simulation_battles.ps1 -Scenarios
./server/tests/test_legitimations.ps1
```

Resultats attendus : **14 tests de valeurs**, **98 verifications de legitimations**,
**171 verifications dans les scenarios**, et tous les groupes de tests battles
reussis. Les assertions doivent rester actives : ne pas compiler avec `-DNDEBUG`.

## Organisation du code

| Fichier | Responsabilite |
|---|---|
| `simulation_battles.c` | Affichage, commandes du terminal et lancement interactif |
| `support/simulation.h` et `support/simulation.c` | Etat en memoire, comptes, journal, horloge et restauration |
| `scenarios.h` et `scenarios.c` | Verification des resultats et lancement des groupes de scenarios |
| `scenarios_cartes.c` | Cartes, comptes, recommandations et valeurs |
| `scenarios_battles.c` | Lancement, votes, resultats, restauration et pannes du stockage |
| `scenarios_legitimations.c` | Legitimations, revendications, authentifications et archivage |
| `test_valeurs.c` | Tests unitaires du calcul des valeurs |
| `test_battles.c` | Tests unitaires des battles, du rejeu et du timer |
| `test_legitimations.c` | Tests unitaires des trois actions et du rejeu invalide |
| `support/dependances.c` | Doubles de sessions et de verrous pour les tests unitaires |
| `support/crypto_simulation.c` et `support/openssl/` | Adaptateur de test pour les appels OpenSSL |

Les fonctions sont documentees en anglais et restent sous 200 lignes de code,
hors commentaires et lignes vides. Chaque groupe de scenarios prepare son etat ;
une erreur affiche le fichier et la ligne puis arrete la suite. Les valeurs
suivent un parcours explicite : recommandations, proprietaires, archivage, erreurs.

## Ce qui est verifie

| Regles | Cas principaux |
|---|---|
| RM-01 | Champs, UTF-8, URL/credit, caracteres interdits et limites en caracteres/octets |
| RM-02 a RM-06 | Identifiants, auteur/proprietaire, immuabilite, doublons, creations multiples et statuts |
| RM-07 et RM-09 | Comptes, mots de passe, unicite des pseudos et conservation hors journal |
| RM-10 a RM-13 | Recommandations, repudiations et valeurs des cartes/proprietaires |
| RM-14 a RM-16 | Eligibilite, votes, annulation, victoire, egalites, relances et tirage |
| RM-17 | Fusion des recommandations, archivage, retrait du badge et legitimites non transferees |
| RM-18 | Reprise avant/apres echeance et sans nouvelle cloture ni nouveau tirage |
| RM-19 | Ville/pays normalises, doublons, accents et exclusion des cartes archivees de la limite |
| RM-20 | Transfert immediat, revendications successives et conservation des recommandations/legitimites |
| RM-21 | Badge sans valeur supplementaire, sceau conserve au rejeu et badge perdu a l'archivage |

Les pannes d'enregistrement sont testees pour chaque action principale : aucune
modification ne doit etre appliquee si l'enregistrement echoue. La reprise du
stockage permet ensuite de traiter une seule fois les fins de battles en attente.

## Utiliser la simulation

```powershell
./server/tests/simulation_battles.ps1
```

Comptes initiaux : `alice`, `bruno`, `chloe`, `david`, mot de passe `motdepasse`.
`connecter alice` utilise ce mot de passe par defaut. `aide` affiche les commandes.
La commande `scenarios` execute les 171 verifications sur un etat separe sans
modifier la partie interactive.

Creation d'un compte et d'une carte :

```text
inscrire emma secret123
connecter emma secret123
creer Mon titre|Nice|France|Ma description||
detail 7
recommander 7
utilisateurs
redemarrer 0
cartes
```

Les deux derniers champs de creation sont l'URL et le credit : conserver les
separateurs meme sans image. Les champs de carte acceptent les espaces ; les
commandes du terminal demandent un mot de passe sans espaces.

Legitimation, authentification et revendication, depuis une simulation neuve :

```text
connecter bruno
legitimer 1
authentifier 1
revendiquer 1
legitimations
actions
redemarrer 0
cartes
```

Le journal conserve les trois actions, leur auteur et leur hash. `legitimations`
affiche celles de l'utilisateur courant, y compris les traces archivees qui ne
comptent plus pour la limite d'une ville. `actions` montre tout l'historique.

Battle et perte du badge de la perdante, depuis une simulation neuve :

```text
connecter bruno
legitimer 2
authentifier 2
connecter alice
lancer 1 2
connecter chloe
voter 1 1
avancer 60
cartes
redemarrer 0
cartes
```

La carte 1 gagne, recupere les recommandations sans doublon et vaut 2. La carte 2
est archivee et perd son badge. Pour provoquer une egalite, Chloe vote pour 1 et
David pour 2 ; recommencer avec le nouvel identifiant apres chaque relance.

`stockage panne` refuse les prochaines ecritures. `stockage ok` retablit le
stockage et reessaie les clotures en attente. `blocs` affiche le journal complet.
`redemarrer 120` ajoute 120 secondes d'arret, reconstruit l'etat puis traite les
battles expirees. L'horloge avance uniquement avec `avancer` ou `redemarrer`.

## Limites de ce banc de test

Les vrais controleurs metier sont utilises. Les sessions, le stockage et le hasard
sont simules ; les verrous factices detectent les acquisitions recursives, sans
prouver la concurrence. L'option `-Threads` exerce le timer avec un verrou Windows
reel, mais ne remplace pas un test complet d'acces concurrents.

Le journal de simulation est chaine par SHA-256(hash precedent + texte), sans
minage ni format de bloc de production. Le sceau correspond exactement au hash
de l'entree d'authentification. Le hachage des mots de passe utilise le vrai
SHA-256 local, mais le generateur de sels est un double de demonstration.

RM-08 reste non testee : aucun gestionnaire de sockets n'est implemente ici.
Le statut INACTIVE de la carte 5 est une fixture ; RM-22 n'est pas implementee.
PostgreSQL, le minage reel et la communication client-serveur ne sont pas testes.
Les limites de 512 actions et 64 comptes sont celles du banc de test, pas des
quotas metier. Tout est perdu quand le programme se termine.

Ne jamais inclure `tests/support` dans les chemins de compilation de production.
Les contrats des controleurs sont documentes dans `server/include/controleur/`.

## Compilation sous Linux

Depuis `server`, compiler avec GCC, les assertions actives et `-pthread`.
Exemple pour les tests unitaires de legitimations :

```sh
gcc -std=c11 -Wall -Wextra -Werror -pedantic -pthread \
  -Itests/support -Iinclude \
  tests/test_legitimations.c tests/support/dependances.c \
  src/controleur/carte.c src/controleur/recommandation.c \
  src/controleur/valeur.c src/controleur/legitimation.c \
  -o /tmp/sae301-legitimations
/tmp/sae301-legitimations
```

Pour la simulation complete :

```sh
gcc -DSIMULATION_COMPTES -std=c11 -Wall -Wextra -Werror -pedantic -pthread \
  -Itests/support -Iinclude \
  tests/simulation_battles.c tests/support/simulation.c \
  tests/scenarios.c tests/scenarios_cartes.c \
  tests/scenarios_battles.c tests/scenarios_legitimations.c \
  tests/support/dependances.c tests/support/crypto_simulation.c \
  src/sha256.c src/controleur/compte.c src/controleur/carte.c \
  src/controleur/recommandation.c src/controleur/valeur.c \
  src/controleur/battle.c src/controleur/legitimation.c \
  -o /tmp/sae301-simulation
/tmp/sae301-simulation --scenarios
```
