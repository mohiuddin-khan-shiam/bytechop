CC ?= gcc
CFLAGS ?= -std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -O2
CPPFLAGS ?= -Iinclude
LDFLAGS ?= -lm

BIN := bytechop
TEST_BIN := test_bytechop

.PHONY: all test clean debug

all: $(BIN)

$(BIN): src/main.c src/bytechop.c include/bytechop.h
	$(CC) $(CPPFLAGS) $(CFLAGS) src/main.c src/bytechop.c -o $(BIN) $(LDFLAGS)

$(TEST_BIN): tests/test_bytechop.c src/bytechop.c include/bytechop.h
	$(CC) $(CPPFLAGS) $(CFLAGS) tests/test_bytechop.c src/bytechop.c -o $(TEST_BIN) $(LDFLAGS)

test: $(BIN) $(TEST_BIN)
	./$(TEST_BIN)
	./$(BIN) --mode stats --json examples/sample.log
	./$(BIN) --mode hash examples/sample.log

debug:
	$(MAKE) CFLAGS="-std=c11 -Wall -Wextra -Wpedantic -Wshadow -Wconversion -g -O0 -fsanitize=address,undefined"

clean:
	rm -f $(BIN) $(BIN).exe $(TEST_BIN) $(TEST_BIN).exe *.chunk *.o
