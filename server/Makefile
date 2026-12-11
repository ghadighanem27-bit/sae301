# Makefile for the SAE-301 C server controllers and test suites (Linux Debian).
# Usage:
#   make serveur - build the server (needs libssl-dev, libpq-dev and pkg-config)
#   make test    - build and run all controller, network and scenario tests
#   make clean   - remove generated binaries

CC ?= gcc
CFLAGS := -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -pedantic -Itests/support -Iinclude
PTHREAD_FLAGS := -pthread
# Production flags: never include tests/support (OpenSSL test doubles).
SERVER_CFLAGS := -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -pedantic -Iinclude

SERVER_BIN := serveur
SERVER_SRCS := src/main.c src/reseau/serveur.c src/reseau/sessions.c \
	src/reseau/console.c src/controleur/compte.c src/controleur/erreur.c \
	src/persistance.c src/blockchain.c src/controleur/controleur.c \
	src/controleur/carte.c src/controleur/recommandation.c src/controleur/valeur.c \
	src/controleur/battle.c src/controleur/legitimation.c src/controleur/inactivation.c
LIBPQ_CFLAGS = $(shell pkg-config --cflags libpq)
LIBPQ_LIBS = $(shell pkg-config --libs libpq)
RESEAU_TEST_SRCS := tests/test_reseau.c src/reseau/serveur.c src/reseau/sessions.c \
	src/reseau/console.c src/controleur/compte.c \
	tests/support/crypto_simulation.c src/sha256.c

COMMON_TEST_SRCS := \
	tests/support/dependances.c \
	src/controleur/carte.c \
	src/controleur/recommandation.c

VALEURS_BIN := tests/test_valeurs
BATTLES_BIN := tests/test_battles
LEGITIMATIONS_BIN := tests/test_legitimations
ERREURS_BIN := tests/test_erreurs
SCENARIOS_BIN := tests/scenarios
RESEAU_BIN := tests/test_reseau
CONTROLEUR_BIN := tests/test_controleur

TEST_BINS := $(VALEURS_BIN) $(BATTLES_BIN) $(LEGITIMATIONS_BIN) $(ERREURS_BIN) $(SCENARIOS_BIN) $(RESEAU_BIN) $(CONTROLEUR_BIN)

.PHONY: all test clean

all: test

$(SERVER_BIN): $(SERVER_SRCS)
	$(CC) $(SERVER_CFLAGS) $(PTHREAD_FLAGS) $(LIBPQ_CFLAGS) $^ -o $@ -lcrypto $(LIBPQ_LIBS)

$(RESEAU_BIN): $(RESEAU_TEST_SRCS)
	$(CC) $(CFLAGS) $(PTHREAD_FLAGS) $^ -o $@

$(VALEURS_BIN): $(COMMON_TEST_SRCS) tests/test_valeurs.c src/controleur/valeur.c
	$(CC) $(CFLAGS) $^ -o $@

$(BATTLES_BIN): $(COMMON_TEST_SRCS) tests/test_battles.c src/controleur/battle.c
	$(CC) $(CFLAGS) -DTEST_THREADS $(PTHREAD_FLAGS) $^ -o $@

$(LEGITIMATIONS_BIN): $(COMMON_TEST_SRCS) tests/test_legitimations.c src/controleur/valeur.c src/controleur/legitimation.c
	$(CC) $(CFLAGS) $^ -o $@

$(ERREURS_BIN): $(COMMON_TEST_SRCS) tests/test_erreurs.c src/controleur/erreur.c
	$(CC) $(CFLAGS) $^ -o $@

$(CONTROLEUR_BIN): $(COMMON_TEST_SRCS) tests/test_controleur.c src/controleur/controleur.c \
	src/controleur/valeur.c src/controleur/battle.c src/controleur/legitimation.c src/controleur/inactivation.c
	$(CC) $(CFLAGS) -DTEST_THREADS $(PTHREAD_FLAGS) $^ -o $@

$(SCENARIOS_BIN): $(COMMON_TEST_SRCS) \
	tests/support/simulation.c \
	tests/scenarios.c tests/scenarios_cartes.c \
	tests/scenarios_battles.c tests/scenarios_legitimations.c \
	tests/scenarios_inactivation.c \
	tests/support/crypto_simulation.c src/sha256.c \
	src/controleur/compte.c src/controleur/valeur.c \
	src/controleur/battle.c src/controleur/legitimation.c \
	src/controleur/inactivation.c
	$(CC) $(CFLAGS) -DSIMULATION_COMPTES $(PTHREAD_FLAGS) $^ -o $@

test: $(TEST_BINS)
	./$(VALEURS_BIN)
	./$(BATTLES_BIN)
	./$(LEGITIMATIONS_BIN)
	./$(ERREURS_BIN)
	./$(SCENARIOS_BIN)
	./$(RESEAU_BIN)
	./$(CONTROLEUR_BIN)

clean:
	rm -f $(TEST_BINS) $(SERVER_BIN)
