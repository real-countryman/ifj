# Unit tests (TDD) for the IFJ26 compiler. Lives in <root>/tests/scanner/.
#
#   make                      run all suites (= make test)
#   make test-scanner         one suite: scanner | dstring
#   make test-scanner FILTER=multiline   only groups whose name contains FILTER
#   make test-todo            RED tests for lexer features not implemented yet
#                             (not part of "make test"; see token_names.h)
#   make test-examples        tests built from the official IFJ26 examples
#                             (partly RED; not part of "make test")
#   make test-all             "test" + "test-todo" + "test-examples"
#   make test SAN=1          build with AddressSanitizer + UBSan (make clean first)
#   make memcheck             run all suites under valgrind
#   make clean
#
# Every suite is its own binary; "make test" runs all of them even if one
# fails or does not compile, prints the failed ones and exits non-zero.

CC = gcc
CFLAGS = -Wall -Wextra -g -O0 -I. -I../../src -I../../src/hashtable/include

ifdef SAN
CFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
endif

SRC = ../../src
HT = ../../src/hashtable

SUITES = scanner dstring

SCANNER_SRCS = $(SRC)/scanner.c $(SRC)/dstring.c \
	           $(HT)/src/htab.c $(HT)/src/htab_utils.c
DSTRING_SRCS = $(SRC)/dstring.c

TEST_HDRS = testlib.h lextest.h token_names.h
PROJ_HDRS = $(wildcard $(SRC)/*.h $(HT)/include/*.h)
BINS = test_scanner test_scanner_todo test_scanner_examples test_dstring

.DEFAULT_GOAL := test
.PHONY: test test-all test-todo test-examples $(addprefix test-,$(SUITES)) memcheck clean
.NOTPARALLEL:

test:
	@failed=""; \
	for s in $(SUITES); do \
	    $(MAKE) --no-print-directory test-$$s || failed="$$failed $$s"; \
	done; \
	echo ""; \
	if [ -n "$$failed" ]; then echo "FAILED suites:$$failed"; exit 1; fi; \
	echo "All suites passed."

test-all: test
	@$(MAKE) --no-print-directory test-todo
	@$(MAKE) --no-print-directory test-examples

test-scanner: test_scanner
	./test_scanner $(FILTER)

test-dstring: test_dstring
	./test_dstring $(FILTER)

test-todo: test_scanner_todo
	./test_scanner_todo $(FILTER)

test-examples: test_scanner_examples
	./test_scanner_examples $(FILTER)

test_scanner: scanner-tests.c $(SCANNER_SRCS) $(TEST_HDRS) $(PROJ_HDRS)
	$(CC) $(CFLAGS) -o $@ scanner-tests.c $(SCANNER_SRCS)

test_scanner_todo: scanner-todo-tests.c $(SCANNER_SRCS) $(TEST_HDRS) $(PROJ_HDRS)
	$(CC) $(CFLAGS) -o $@ scanner-todo-tests.c $(SCANNER_SRCS)

test_scanner_examples: scanner-ifj26-examples.c $(SCANNER_SRCS) $(TEST_HDRS) $(PROJ_HDRS)
	$(CC) $(CFLAGS) -o $@ scanner-ifj26-examples.c $(SCANNER_SRCS)

test_dstring: dstring-tests.c $(DSTRING_SRCS) testlib.h $(PROJ_HDRS)
	$(CC) $(CFLAGS) -o $@ dstring-tests.c $(DSTRING_SRCS)

memcheck: $(addprefix test_,$(SUITES))
	@for s in $(SUITES); do \
	    valgrind --leak-check=full --error-exitcode=1 -q ./test_$$s || exit 1; \
	done

clean:
	rm -f $(BINS) test_input.tmp
