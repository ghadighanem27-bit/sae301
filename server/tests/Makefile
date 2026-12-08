# Standalone blockchain tests (Debian: gcc, make, libssl-dev).
# From the repository root: make -C server/tests test
CC ?= gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Werror -pedantic

.PHONY: test clean

test: test_blockchain
	./test_blockchain

test_blockchain: test_blockchain.c ../src/blockchain.c ../include/blockchain.h
	$(CC) $(CPPFLAGS) $(CFLAGS) -UNDEBUG -I../include $(LDFLAGS) test_blockchain.c ../src/blockchain.c -o $@ -lcrypto

clean:
	$(RM) test_blockchain