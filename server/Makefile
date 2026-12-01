# Makefile for the SAE-301 C server controllers and test suites (Linux Debian).
# Usage:
#   make test   - build and run all controller unit and scenario tests
#   make clean  - remove generated test binaries
#
# When the remaining server modules (main, network, parser, persistence) are
# integrated, add the final server target linking -lcrypto -lpq -pthread.

CC ?= gcc
CFLAGS := -std=c11 -Wall -Wextra -Werror -pedantic -Itests/support -Iinclude
PTHREAD_FLAGS := -pthread

COMMON_TEST_SRCS := \
	tests/support/dependances.c \
	src/controleur/carte.c \
	src/controleur/recommandation.c

VALEURS_BIN := tests/test_valeurs
BATTLES_BIN := tests/test_battles
LEGITIMATIONS_BIN := tests/test_legitimations
ERREURS_BIN := tests/test_erreurs
SCENARIOS_BIN := tests/scenarios

TEST_BINS := $(VALEURS_BIN) $(BATTLES_BIN) $(LEGITIMATIONS_BIN) $(ERREURS_BIN) $(SCENARIOS_BIN)

.PHONY: all test clean

all: test

$(VALEURS_BIN): $(COMMON_TEST_SRCS) tests/test_valeurs.c src/controleur/valeur.c
	$(CC) $(CFLAGS) $^ -o $@

$(BATTLES_BIN): $(COMMON_TEST_SRCS) tests/test_battles.c src/controleur/battle.c
	$(CC) $(CFLAGS) -DTEST_THREADS $(PTHREAD_FLAGS) $^ -o $@

$(LEGITIMATIONS_BIN): $(COMMON_TEST_SRCS) tests/test_legitimations.c src/controleur/valeur.c src/controleur/legitimation.c
	$(CC) $(CFLAGS) $^ -o $@

$(ERREURS_BIN): $(COMMON_TEST_SRCS) tests/test_erreurs.c src/controleur/erreur.c
	$(CC) $(CFLAGS) $^ -o $@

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

clean:
	rm -f $(TEST_BINS)
