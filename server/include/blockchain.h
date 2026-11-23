#ifndef BLOCKCHAIN_H
#define BLOCKCHAIN_H

#define TAILLE_HASH 64
#define TAILLE_DATA 1024
#define TAILLE_RAISON 64

/* Un bloc de la chaine */
typedef struct Bloc {
    long id_bloc;
    long horodatage;
    char data[TAILLE_DATA];
    char prev_hash[TAILLE_HASH + 1];
    long nonce;
    char hash[TAILLE_HASH + 1];
    struct Bloc *suivant;
} Bloc;

/* La chaine : une liste chainee de blocs */
typedef struct {
    Bloc *premier;
    Bloc *dernier;
    long taille;
    int difficulte;
} Blockchain;

/* Resultat de la verification */
typedef struct {
    int valide;
    long id_invalide;
    char raison[TAILLE_RAISON];
} ResultatVerif;

/* Calcule le hash d'un bloc, retourne 0 si ok et -1 si le texte est trop long */
int calculer_hash(const Bloc *bloc, char *resultat);

/* Cree la chaine avec son bloc genesis */
int bc_initialiser(Blockchain *bc, int difficulte);

/* Cree et mine un bloc, sans l'ajouter a la chaine */
Bloc *bc_creer_bloc(const Blockchain *bc, const char *data, long horodatage);

/* Ajoute un bloc deja mine a la fin de la chaine */
void bc_ajouter_bloc(Blockchain *bc, Bloc *bloc);

/* Verifie toute la chaine et indique le premier bloc invalide */
ResultatVerif bc_verifier(const Blockchain *bc);

/* Libere tous les blocs */
void bc_liberer(Blockchain *bc);

#endif