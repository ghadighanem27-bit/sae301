# Client Java/JavaFX

Architecture : [`docs/client.md`](../docs/client.md). Charte graphique : [`docs/charte-graphique`](../docs/charte-graphique/charte-graphique-villes.pdf).

| Paquetage | Contenu |
|---|---|
| `model` | Modèle (`Carte`, `Utilisateur`, `Battle`, `Recommandation`, `ActionCarte`, énumérations) et état partagé `ClientState` |
| `reseau` | Protocole applicatif : `ProtocoleClient`, `MessageServeur`, `ResultatVote`, `ErreurReseau`, interface `NetworkListener` |
| `vue` | Intégration graphique : feuille de style `styles.css` (charte v2.0) et `AlerteUtil` |

Les tests JUnit 5 (`*Test.java`) sont placés à côté des classes testées. Ils n'ont besoin ni du toolkit JavaFX ni du serveur.

## Compilation et tests

Prérequis : JDK 21 ou plus, SDK JavaFX 21 (`javafx-base`, `javafx-graphics`, `javafx-controls`) et `junit-platform-console-standalone` 1.11.

Depuis `Client/`, avec `FX` le dossier `lib` du SDK JavaFX et `JUNIT` le jar JUnit (séparateur `;` sous Windows, `:` sous Linux) :

```bash
CP="$FX/javafx.base.jar:$FX/javafx.graphics.jar:$FX/javafx.controls.jar:$JUNIT"
javac -encoding UTF-8 -d out -cp "$CP" $(find src -name '*.java')
cp src/vue/styles.css out/vue/
java -jar "$JUNIT" execute -cp "out:$CP" --scan-classpath out
```

La police Public Sans de la charte n'est pas encore embarquée : `styles.css` se replie sur la police sans empattement du système.
