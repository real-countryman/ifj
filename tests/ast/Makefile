# Unit tests (TDD) for the IFJ26 AST. Lives in <root>/tests/ast/.
#
#   make                      build and run the tests (= make test)
#   make test FILTER=binary   only groups whose name contains FILTER
#   make test SAN=1           with AddressSanitizer + UBSan (make clean first)
#   make test-red             RED phase: the same tests against an EMPTY
#                             implementation (ast_stub.c) - groups must FAIL
#   make memcheck             run under valgrind (one process, no fork)
#   make clean
#
# Every group runs in its own child process, so an empty or crashing
# implementation fails that group instead of killing the whole suite.
# AST_TEST_NOFORK=1 ./test_ast runs it all in one process (debugger).
# Uses the project's own testlib.h from ../scanner/.

CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -g -O0 -I. -I../../src

ifdef SAN
CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
endif

SRC = ../../src
AST_SRCS = $(SRC)/ast/ast.c $(SRC)/global_utils/allocator/allocator.c
TEST_HDRS = ../scanner/testlib.h
PROJ_HDRS = $(wildcard $(SRC)/ast/*.h $(SRC)/global_utils/*.h $(SRC)/global_utils/allocator/*.h) $(SRC)/error.h
BINS = test_ast test_ast_red

.DEFAULT_GOAL := test
.PHONY: test test-red memcheck clean

test: test_ast
	./test_ast $(FILTER)

test-red: test_ast_red
	-./test_ast_red $(FILTER)

test_ast: ast-tests.c $(AST_SRCS) $(TEST_HDRS) $(PROJ_HDRS)
	$(CC) $(CFLAGS) -o $@ ast-tests.c $(AST_SRCS)

test_ast_red: ast-tests.c ast_stub.c $(TEST_HDRS) $(PROJ_HDRS)
	$(CC) $(CFLAGS) -o $@ ast-tests.c ast_stub.c

memcheck: test_ast
	AST_TEST_NOFORK=1 valgrind --leak-check=full --error-exitcode=1 -q ./test_ast

clean:
	rm -f $(BINS)
