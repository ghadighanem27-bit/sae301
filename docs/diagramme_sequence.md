### Diagramme de séquence : Traitement d'une requête via Sockets

Ce diagramme illustre le parcours d'une requête réseau depuis son émission par le client JavaFX jusqu'à sa validation (ou son rejet) par la logique métier du serveur C. Il met en évidence le rôle central du Parser dans le décodage et l'isolation du code métier.

```mermaid
sequenceDiagram
    autonumber
    actor U as Utilisateur
    participant C as Client (Java/JavaFX)
    box Serveur C (VM Azure)
        participant R as Module Réseau
        participant P as Module Protocole (Parser)
        participant M as Module Contrôleur (Métier)
    end
    participant B as Blockchain (RAM) / BDD

    note over U, B: Scénario : L'utilisateur tente de revendiquer la carte 42
    U->>C: Clique sur "Revendiquer"
    C->>R: Envoi TCP : "CLAIM|42"
    R->>P: Transmission des données brutes
    P->>M: Appel fonction : revendiquer_carte(42, pseudo)
    
    M->>M: Vérification des règles (L'utilisateur est-il légitimé ?)

    alt Utilisateur légitimé (Succès)
        M->>B: Scelle l'action (Nouveau bloc CLAIM en RAM + SQL)
        M-->>P: Retour succès 
        P-->>R: Encodage de la réponse : "OK_CLAIM|42|pseudo"
        R-->>C: Envoi TCP de la réponse
        C-->>U: Mise à jour de l'interface (Nouveau propriétaire)
        
    else Utilisateur NON légitimé (Erreur)
        note over M: ❌ Échec de la vérification :<br/>Droits insuffisants
        M-->>P: Retour erreur (Code 403)
        P-->>R: Encodage de l'erreur : "ERROR|403|Non légitimé"
        R-->>C: Envoi TCP du refus
        C-->>U: Affichage d'une notification d'erreur (Non bloquant)
    end