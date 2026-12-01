# Tests automatiques du serveur

## Une seule commande

Sous **Linux Debian** (depuis `server/`) :

```bash
cd server
make test
```

Sous **Windows** (depuis la racine du projet, dans PowerShell) :

```powershell
./server/tests/lancer_tests.ps1
```

Ou avec le vrai thread de temporisation sous Windows :

```powershell
./server/tests/lancer_tests.ps1 -Threads
```

Le `Makefile` compile et execute successivement les six suites (le script PowerShell, les cinq premieres : `test_reseau` utilise les sockets POSIX et ne tourne que sous Linux) :
valeurs, battles (avec `-DTEST_THREADS` et `pthread` sous Linux), legitimations,
erreurs (RM-31) et scenarios RM-01 a RM-22. Il ne demande aucune saisie. Une
erreur de compilation ou de test arrete l'execution avec un code d'erreur.

Resultats attendus :

- 14 tests de valeurs reussis ;
- tous les groupes de tests battles reussis (dont timer multithread et reprise sur panne stockage) ;
- 100 verifications de legitimations reussies ;
- toutes les correspondances d'erreurs RM-31 verifiees ;
- 222 verifications de scenarios reussies ;
- 32 verifications reseau reussies (`test_reseau`, environ 7 s : sockets reelles sur 127.0.0.1).

Pour nettoyer les binaires generes sous Linux :

```bash
cd server
make clean
```

Il n'y a plus de terminal interactif ni de lanceurs separes. Les assertions
restent actives : ne pas compiler les tests avec `-DNDEBUG`.

## Organisation

| Fichier | Responsabilite |
|---|---|
| `../Makefile` | Compilation et execution des cinq suites sous Linux Debian (`make test`, `make clean`) |
| `lancer_tests.ps1` | Compilation et execution des cinq suites sous Windows (PowerShell) |
| `test_valeurs.c` | Tests unitaires des recommandations et valeurs des proprietaires |
| `test_battles.c` | Tests unitaires des battles, du rejeu, du backoff RM-26, des enumerations et du timer |
| `test_legitimations.c` | Tests unitaires des trois actions, normalisation Unicode et rejeu invalide |
| `test_erreurs.c` | Tests unitaires des correspondances d'erreurs du protocole (RM-31) |
| `test_reseau.c` | RM-08/RM-27 et arret propre : sessions (limite de 20, delai de 60 s, LOGIN unique), serveur TCP reel (un thread par client, trames, parallelisme, 21e client refuse en 503, liberation a la deconnexion, `stop` console, `SERVER_SHUTDOWN`, 503 pendant l'arret, jointure des threads) |
| `scenarios.c` et `scenarios.h` | Programme de scenarios automatiques et bilan des verifications |
| `scenarios_cartes.c` | Cartes, comptes, recommandations et valeurs |
| `scenarios_battles.c` | Lancement, votes, resultats, restauration et pannes du stockage |
| `scenarios_legitimations.c` | Legitimations, revendications, authentifications et archivage |
| `scenarios_inactivation.c` | RM-22 : autorisations, statuts, pannes et rejeu des desactivations/reactivations |
| `support/simulation.h` et `support/simulation.c` | Etat en memoire, comptes, journal, horloge et restauration utilises par les scenarios |
| `support/dependances.c` | Doubles de sessions et de verrous pour les tests |
| `support/crypto_simulation.c` et `support/openssl/` | Adaptateur de test pour les appels OpenSSL |

Le support de simulation reste necessaire aux tests automatiques : il fournit
les donnees et services en memoire dont les vrais controleurs ont besoin.
Chaque groupe de scenarios prepare son etat. Une verification en echec affiche
le fichier et la ligne puis arrete la suite. Les fonctions sont documentees en
anglais et restent sous 200 lignes de code, hors commentaires et lignes vides.

## Couverture

| Regles | Cas principaux |
|---|---|
| RM-01 | Champs, UTF-8, URL/credit, caracteres interdits et limites en caracteres/octets |
| RM-02 a RM-06 | Identifiants, auteur/proprietaire, immuabilite, doublons, creations multiples et statuts |
| RM-07 et RM-09 | Comptes, mots de passe, unicite des pseudos et conservation hors journal |
| RM-10 a RM-13 | Recommandations, repudiations et valeurs des cartes/proprietaires |
| RM-14 a RM-16 | Eligibilite, votes, annulation, victoire, egalites, relances et tirage |
| RM-17 | Fusion des recommandations, archivage, retrait du badge et legitimites non transferees |
| RM-18 | Reprise avant/apres echeance et sans nouvelle cloture ni nouveau tirage |
| RM-19 | Ville/pays normalises, doublons, accents et cartes archivees exclues de la limite |
| RM-20 | Transfert immediat, revendications successives et conservation des recommandations/legitimites |
| RM-21 | Badge sans valeur supplementaire, sceau conserve au rejeu et badge perdu a l'archivage |
| RM-22 | Proprietaire legitime, refus pendant une battle, reactivation sans legitimation, conservation des valeurs/badges, repudiation sur INACTIVE, archivage definitif et rejeu |
| RM-26, RM-28, RM-31 | Delai de reprise BDD 5 s, separation `verrou_chaine`/`verrou_etat` (lectures non bloquees pendant persistance) et codes/libelles d'erreurs du protocole |

## Integration RM-22

Compiler `src/controleur/inactivation.c` avec les autres controleurs. Creer une
instance `Inactivations` avec les sessions, les deux verrous distincts
(`verrou_chaine` et `verrou_etat`) et les legitimations. Les fonctions publiques
prennent `verrou_chaine` puis `verrou_etat` ; ne pas les appeler en les detenant
deja. Detruire cette instance avant les legitimations et les sessions.

Le parser appelle `inactivations_desactiver` pour `DEACTIVATE` et
`inactivations_reactiver` pour `ACTIVATE`. Le callback de persistance doit ajouter
un seul bloc au format documente : `DESACTIVER_CARTE|auteur|id_carte` ou
`REACTIVER_CARTE|auteur|id_carte`. Il retourne 1 seulement apres sauvegarde durable.
Les refus et les echecs de persistance ne modifient pas la carte.

La restauration appelle `inactivations_rejouer` dans l'ordre global de la chaine
verifiee, en entrelacant les autres actions, avant de demarrer le timer et les
clients. La meme fonction de projection applique le statut apres un commit et
pendant le rejeu. Aucune recommandation ni valeur ni badge n'est efface.

Les resultats internes sont a traduire par le parser : connexion requise (401),
carte absente (404), non-proprietaire/non-legitime (403), carte inactive/archivee
(422), deja active/battle en cours (409), persistance indisponible (500).
Le controleur n'ajoute pas de traitement de sockets ou de SQL.

Les scenarios completent les tests unitaires en faisant fonctionner plusieurs
controleurs ensemble. Par exemple, une battle archive une carte et libere ainsi
la possibilite de devenir legitime pour une autre ville. Les pannes de stockage
sont testees pour verifier l'absence de modification partielle et la reprise.

## Limites

Les vrais controleurs metier sont utilises. Les sessions, le stockage et le
hasard sont simules ; l'horloge est avancee par le code de test. Les verrous par
defaut detectent les acquisitions recursives sans prouver les acces concurrents.
L'option `-Threads` (Windows) ou `make test` (Linux Debian) exerce le timer avec
un vrai verrou systeme (`CRITICAL_SECTION` ou `pthread_mutex_t`).

Le journal est chaine par SHA-256(hash precedent + texte), sans minage ni format
de bloc de production. Le sceau correspond au hash de l'entree d'authentification.
Les comptes et le journal restent en memoire pendant le redemarrage simule ;
ils sont perdus a la fin du programme. Le hachage des mots de passe utilise le
vrai SHA-256 local, avec un generateur de sels de demonstration.

RM-08 reseau, PostgreSQL, le minage reel et la communication client-serveur ne
sont pas testes ici. Les limites de 512 actions et 64 comptes sont celles du banc
de test, pas des quotas metier.

Ne jamais inclure `tests/support` dans les chemins de compilation de production.
Les contrats metier sont dans `server/include/controleur/`.
