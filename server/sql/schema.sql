-- Seulement blockchain, utilisateur and compte sont des données essentielles et irremplaçables, les autres tables sont reconstruites en lisant les données de la table blockchain.

-- Crée un type énuméré uniquement s'il n'existe pas encore
DO $$ BEGIN
    CREATE TYPE statut_carte AS ENUM ('ACTIVE', 'INACTIVE', 'ARCHIVEE');
EXCEPTION WHEN duplicate_object THEN NULL; END $$;

DO $$ BEGIN
    CREATE TYPE statut_battle AS ENUM ('EN_COURS', 'TERMINEE');
EXCEPTION WHEN duplicate_object THEN NULL; END $$;

DO $$ BEGIN
    CREATE TYPE type_fin AS ENUM ('VICTOIRE', 'TIRAGE_AU_SORT', 'EGALITE', 'ANNULATION');
EXCEPTION WHEN duplicate_object THEN NULL; END $$;

CREATE TABLE IF NOT EXISTS blockchain (
    id_bloc     INT       PRIMARY KEY,
    horodatage  BIGINT    NOT NULL,
    data        TEXT      NOT NULL,
    prev_hash   CHAR(64)  NOT NULL,
    nonce       BIGINT    NOT NULL,
    hash        CHAR(64)  NOT NULL UNIQUE
);

CREATE TABLE IF NOT EXISTS utilisateur (
    pseudo VARCHAR(32) PRIMARY KEY
);

-- hash_mdp signifie SHA-256 du sel + mot de passe en hexadécimal
CREATE TABLE IF NOT EXISTS compte (
    pseudo   VARCHAR(32) PRIMARY KEY REFERENCES utilisateur(pseudo) ON DELETE CASCADE,
    hash_mdp CHAR(64)    NOT NULL,
    sel      CHAR(32)    NOT NULL
);

CREATE TABLE IF NOT EXISTS carte (
    id_carte           INT           PRIMARY KEY,
    createur           VARCHAR(32)   NOT NULL REFERENCES utilisateur(pseudo),
    proprietaire       VARCHAR(32)   NOT NULL REFERENCES utilisateur(pseudo),
    titre              VARCHAR(60)   NOT NULL,
    statut             statut_carte  NOT NULL DEFAULT 'ACTIVE',
    image_url          VARCHAR(200),
    credit_image       VARCHAR(100),
    ville              VARCHAR(60)   NOT NULL,
    pays               VARCHAR(60)   NOT NULL,
    description        VARCHAR(400)  NOT NULL,
    nb_recommandations INT           NOT NULL DEFAULT 0 CHECK (nb_recommandations >= 0),
    bloc_creation      INT           NOT NULL UNIQUE REFERENCES blockchain(id_bloc),
    -- L'image et le crédit sont soit tous les deux remplis, soit tous les deux vides.
    CHECK ((image_url IS NULL) = (credit_image IS NULL))
);

CREATE TABLE IF NOT EXISTS battle (
    id_battle            INT            PRIMARY KEY,
    createur_battle      VARCHAR(32)    NOT NULL REFERENCES utilisateur(pseudo),
    carte_a              INT            NOT NULL REFERENCES carte(id_carte),
    carte_b              INT            NOT NULL REFERENCES carte(id_carte),
    statut               statut_battle  NOT NULL DEFAULT 'EN_COURS',
    type_fin             type_fin,
    gagnant              INT            REFERENCES carte(id_carte),
    id_battle_precedente INT            REFERENCES battle(id_battle),
    limite_egalites      INT            NOT NULL,
    fin_prevue           BIGINT         NOT NULL,
    bloc_debut           INT            NOT NULL UNIQUE REFERENCES blockchain(id_bloc),
    bloc_resultat        INT            UNIQUE REFERENCES blockchain(id_bloc),
    CHECK (carte_a <> carte_b)
);

CREATE TABLE IF NOT EXISTS legitimation (
    pseudo   VARCHAR(32) NOT NULL REFERENCES utilisateur(pseudo),
    id_carte INT         NOT NULL REFERENCES carte(id_carte),
    bloc     INT         NOT NULL UNIQUE REFERENCES blockchain(id_bloc),
    PRIMARY KEY (pseudo, id_carte)
);

CREATE TABLE IF NOT EXISTS revendication (
    bloc     INT         PRIMARY KEY REFERENCES blockchain(id_bloc),
    pseudo   VARCHAR(32) NOT NULL REFERENCES utilisateur(pseudo),
    id_carte INT         NOT NULL REFERENCES carte(id_carte)
);

-- bloc_fin IS NULL : l'authentification est toujours valide.
CREATE TABLE IF NOT EXISTS authentification (
    id_carte INT         PRIMARY KEY REFERENCES carte(id_carte),
    pseudo   VARCHAR(32) NOT NULL REFERENCES utilisateur(pseudo),
    bloc     INT         NOT NULL UNIQUE REFERENCES blockchain(id_bloc),
    bloc_fin INT         REFERENCES blockchain(id_bloc)
);

-- bloc_fin IS NULL : la recommandation est active.
CREATE TABLE IF NOT EXISTS recommandation (
    bloc_creation INT         NOT NULL REFERENCES blockchain(id_bloc),
    pseudo        VARCHAR(32) NOT NULL REFERENCES utilisateur(pseudo),
    id_carte      INT         NOT NULL REFERENCES carte(id_carte),
    bloc_fin      INT         REFERENCES blockchain(id_bloc),
    PRIMARY KEY (bloc_creation, pseudo, id_carte)
);

-- Index unique partiel : un utilisateur ne peut avoir qu'une seule recommandation ACTIVE par carte.
CREATE UNIQUE INDEX IF NOT EXISTS ux_recommandation_active
    ON recommandation (pseudo, id_carte) WHERE bloc_fin IS NULL;

CREATE TABLE IF NOT EXISTS vote (
    id_battle INT         NOT NULL REFERENCES battle(id_battle),
    pseudo    VARCHAR(32) NOT NULL REFERENCES utilisateur(pseudo),
    id_carte  INT         NOT NULL REFERENCES carte(id_carte),
    bloc      INT         NOT NULL UNIQUE REFERENCES blockchain(id_bloc),
    PRIMARY KEY (id_battle, pseudo)
);

-- Index d'accélération (optionnels) : « mes cartes » et « recommandations actives d'une carte ».
CREATE INDEX IF NOT EXISTS ix_carte_proprietaire ON carte (proprietaire);
CREATE INDEX IF NOT EXISTS ix_recommandation_carte ON recommandation (id_carte) WHERE bloc_fin IS NULL;