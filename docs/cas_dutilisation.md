# Cas d'utilisations

## 1. Gestion des Cartes
- **Immuabilité :** Une fois la carte créée, aucune modification n'est possible.

---

## 2. Système de Battle

- **Affrontements :** Battle de cartes possible entre n'importe quelles cartes non archivées. Une battle ne peut se dérouler qu'entre deux cartes.
- **Acceptation :** Les battles sont acceptées automatiquement.
- **Vote :**
  - **Timer :** 5 minutes.
  - **Limite :** 1 vote par utilisateur.
- **Gestion des Égalités :**
  - Relance automatique de la battle en cas d'égalité.
  - Si 5 battles consécutives se terminent par une égalité : déclenchement d'un tirage au sort.
- **Conditions de Victoire :** La carte gagnante est celle qui récolte le plus de votes.
- **Conséquences pour la carte perdante :**
  - Perte de ses recommandations.
  - Archivage de la carte.
  - Perte du statut d'authentification.
  - Impossible à légitimer ou à revendiquer.

---

## 3. Légitimation, Revendication et Authentification

- **Légitimation :** Acceptée automatiquement.
- **Revendication :** Attribution d'un nouveau propriétaire, effectuée automatiquement.
- **Authentification :** Attribution d'un badge "Vérifié" à la carte.

---

## 4. Blockchain

- **Difficulté :** 4
- **Vérification de cohérence :**
  - Fonction de vérification appelée automatiquement au démarrage du système.
  - Possibilité d'exécuter la fonction manuellement à tout moment.