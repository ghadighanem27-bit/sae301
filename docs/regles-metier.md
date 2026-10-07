# Règles métier

Ce document tranche les points volontairement laissés ouverts par le cahier des charges, 
en cohérence avec le thème choisi par le groupe : des cartes représentant des villes.

## 1. Nature des objets et contenu d'une carte

* **Objet représenté :** une ville (nom, pays, description, image).
* **Champs obligatoires à la création :** titre (nom de la ville), description, pays.
* **Champs calculés par le serveur :** identifiant, propriétaire, créateur, statut, valeur.

## 2. Limite du nombre de cartes actives par utilisateur

* **Décision :** pas de limite
* **Justification :** nous nous somme mis daccord que les utilisateurs peuvent avoir autant de cartes souhaitées.

## 3. Valeur d'une carte

* **Critère de calcul :** valeur = nombre de recommandations actives (nombre de like)
* **Mise à jour :** recalculée à chaque recommandation, à chaque victoire de battle.
* **Impact d'une battle gagnée :** la carte gagnante récupère les recommandations actives de la 
  carte perdante → sa valeur est recalculée en conséquence.

## 4. Valeur d'un utilisateur

* **Critère de calcul :** somme des valeurs de ses cartes possédées + recommandations 
  reçues
* **Utilité :** affichage dans le tableau de bord, classement éventuel.

## 5. Critère de proximité entre deux cartes (pour une battle)

* **Décision :** aucune contrainte
* **Justification :** nous nous sommes mis daccord qu'il serait plus pertinent de laisser toutes le villes se battre peut importe leur pays etc..

## 6. Conditions de vote dans une battle

* **Durée du vote :** 60 secondes à partir du lancement
* **Nombre de votants requis :** aucun minimum
* **Droit de vote :** tous les utilisateurs connectés, à l'exclusion des créateurs des cartes engagées dans la battle
* **Égalité :** prolongation de 2 minutes et 30 secondes
* **Absence de votes :** la battle est annulée

## 7. Résultat d'une battle

* **Règle de victoire :** la carte ayant le plus de votes à la fin du délai gagne.
* **Effet sur la carte perdante :** archivée
* **Traitement des légitimations/revendications/authentifications de la carte perdante :** conservées, mais rattachées à la carte gagnante

## 8. Légitimation

* **Processus :** l'utilisateur déclare être le "porteur" de la ville, sans 
  vérification réelle
* **Conditions d'acceptation :** automatique
* **Effets :** l'utilisateur devient "légitimé" pour cette carte, ce qui lui ouvre l'accès à la 
  revendication et à l'authentification.

## 9. Revendication d'une carte

* **Modalités de la transaction :** aucune contrepartie
* **Conditions d'acceptation :** automatique si 
  légitimé
* **Traitement en cas de refus :** la demande est rejetée et inscrite comme refusée dans la 
  blockchain, sans changement de propriétaire

## 10. Authentification d'une carte

* **Processus :** un utilisateur légitimé sur une carte peut l'authentifier à tout moment ; l'action est automatique dès lors que la légitimité est vérifiée.
* **Effets :** badge visuel "authentifié", pas d'effet sur la valeur

## 11. Partage ciblé

* **Décision :** Abandonné

## 12. Cas d'erreur principaux traités

Les erreurs sont classées en trois catégories, cohérentes avec le mécanisme de traitement décrit dans `socket.md` (§5.4) :

### Erreurs de protocole (syntaxe)

| Cas | Code | Message |
|---|---|---|
| Séparateur `|` manquant ou mal placé | 400 | Syntaxe invalide |
| Commande inconnue | 400 | Commande inconnue |
| Nombre d'arguments incorrect | 400 | Arguments manquants |

### Erreurs métier (règles non respectées)

| Cas | Code | Message |
|---|---|---|
| Carte inexistante | 404 | Carte introuvable |
| Action non autorisée (droits insuffisants) | 403 | Action refusée |
| Recommandation déjà active | 409 | Déjà recommandée |
| Répudiation d'une recommandation inexistante | 409 | Aucune recommandation à répudier |
| Battle sur carte(s) non active(s) | 422 | Carte(s) non éligible(s) |
| Vote double dans une même battle | 409 | Vote déjà enregistré |
| Revendication refusée (modalités non acceptées) | 403 | Revendication refusée |
| Légitimation/authentification par un utilisateur non légitime | 403 | Non légitimé pour cette carte |

### Erreurs réseau et déconnexions

| Cas | Code | Message |
|---|---|---|
| Nombre max d'utilisateurs connectés atteint | 503 | Serveur complet |
| Action requérant un utilisateur déconnecté | 410 | Utilisateur indisponible |
| Timeout de connexion | 408 | Connexion expirée |

Cette liste couvre les cas les plus représentatifs prévus par le cahier des charges (§5) ; elle n'est pas exhaustive et pourra être complétée en phase 2 au fil de l'implémentation.