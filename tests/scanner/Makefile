# "make"/"make test" to compile and run tests
# "make clean" to clean after the tests
CC = gcc
CFLAGS = -Wall -Wextra -g -I../../src -I../../src/hashtable/include

TEST_SRCS = scanner-tests.c \
            ../../src/scanner.c \
            ../../src/dstring.c \
            ../../src/hashtable/src/htab.c \
            ../../src/hashtable/src/htab_utils.c

test: $(TEST_SRCS)
	$(CC) $(CFLAGS) -o test_scanner $(TEST_SRCS)
	./test_scanner

clean:
	rm -f test_scanner test_input.tmp